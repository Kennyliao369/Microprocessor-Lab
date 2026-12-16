// 伺服器共用狀態
//
// 所有 handler 透過 SharedState（Arc<Mutex<Store>>）存取同一份資料。
// 鎖只在讀寫 Store 的瞬間持有，不跨越 .await。

use std::collections::{HashMap, VecDeque};
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant, SystemTime, UNIX_EPOCH};

use axum::body::Bytes;
use serde::Serialize;

pub type SharedState = Arc<Mutex<Store>>;

/// 授權請求超過這個時間沒處理就視為過期
pub const REQUEST_TTL: Duration = Duration::from_secs(60);

/// 最多保留幾筆警報
const MAX_ALERTS: usize = 50;

// ---------------------------------------------------------------
// 授權請求：Qt 建立，手機按 Authorize / Deny，Qt 輪詢結果
// ---------------------------------------------------------------
#[derive(Clone, Copy, PartialEq, Eq, Serialize)]
#[serde(rename_all = "snake_case")]
pub enum RequestStatus {
    Pending,
    Authorized,
    Denied,
    Expired,
}

pub struct AuthRequest {
    pub id: u64,
    pub action: String,
    pub source: String,
    pub created: Instant,
    pub created_unix_ms: u64,
    pub status: RequestStatus,
    pub snapshot: Option<Bytes>,
}

impl AuthRequest {
    /// 讀取狀態時順便判斷是否過期
    pub fn refresh(&mut self) {
        if self.status == RequestStatus::Pending && self.created.elapsed() > REQUEST_TTL {
            self.status = RequestStatus::Expired;
        }
    }

    pub fn view(&self) -> RequestView {
        let age = self.created.elapsed();
        RequestView {
            id: self.id,
            action: self.action.clone(),
            source: self.source.clone(),
            status: self.status,
            created_unix_ms: self.created_unix_ms,
            remaining_secs: REQUEST_TTL.saturating_sub(age).as_secs(),
            has_snapshot: self.snapshot.is_some(),
        }
    }
}

#[derive(Serialize)]
pub struct RequestView {
    pub id: u64,
    pub action: String,
    pub source: String,
    pub status: RequestStatus,
    pub created_unix_ms: u64,
    pub remaining_secs: u64,
    pub has_snapshot: bool,
}

// ---------------------------------------------------------------
// 警報：Qt 偵測到入侵、密碼鎖定等事件時推送給手機
// ---------------------------------------------------------------
pub struct Alert {
    pub id: u64,
    pub kind: String,
    pub message: String,
    pub created_unix_ms: u64,
    pub snapshot: Option<Bytes>,
}

#[derive(Serialize)]
pub struct AlertView {
    pub id: u64,
    pub kind: String,
    pub message: String,
    pub created_unix_ms: u64,
    pub has_snapshot: bool,
}

impl Alert {
    pub fn view(&self) -> AlertView {
        AlertView {
            id: self.id,
            kind: self.kind.clone(),
            message: self.message.clone(),
            created_unix_ms: self.created_unix_ms,
            has_snapshot: self.snapshot.is_some(),
        }
    }
}

// ---------------------------------------------------------------
// Store：全部資料
// home 是 Qt 定期上傳的家中狀態（JSON 原樣保存，給手機顯示）
// ---------------------------------------------------------------
#[derive(Default)]
pub struct Store {
    next_id: u64,
    pub requests: HashMap<u64, AuthRequest>,
    pub alerts: VecDeque<Alert>,
    pub home: Option<serde_json::Value>,
    pub home_updated_unix_ms: u64,
}

impl Store {
    pub fn alloc_id(&mut self) -> u64 {
        self.next_id += 1;
        self.next_id
    }

    pub fn push_alert(&mut self, alert: Alert) {
        if self.alerts.len() >= MAX_ALERTS {
            self.alerts.pop_front();
        }
        self.alerts.push_back(alert);
    }

    /// 清掉過期超過 10 分鐘的請求，避免記憶體一直長大
    pub fn prune(&mut self) {
        self.requests
            .retain(|_, r| r.created.elapsed() < REQUEST_TTL + Duration::from_secs(600));
    }
}

pub fn unix_ms() -> u64 {
    SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .map(|d| d.as_millis() as u64)
        .unwrap_or(0)
}
