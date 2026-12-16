// HTTP API
//
// Qt 端：
//   POST /api/requests                 建立授權請求 {action, source} -> {id}
//   PUT  /api/requests/{id}/snapshot   上傳請求者照片（image/jpeg）
//   GET  /api/requests/{id}            輪詢狀態
//   POST /api/alerts                   推送警報 {kind, message} -> {id}
//   PUT  /api/alerts/{id}/snapshot     警報照片
//   PUT  /api/home                     上傳家中狀態（任意 JSON）
// 手機端：
//   GET  /                             手機頁面
//   GET  /api/requests?status=pending  待處理的請求
//   POST /api/requests/{id}/decision   {decision: "authorize" | "deny"}
//   GET  /api/requests/{id}/snapshot   請求者照片
//   GET  /api/alerts?after=<id>        新警報
//   GET  /api/alerts/{id}/snapshot     警報照片
//   GET  /api/home                     家中狀態

use axum::{
    Json, Router,
    body::Bytes,
    extract::{Path, Query, State},
    http::{StatusCode, header},
    response::{Html, IntoResponse, Response},
    routing::{get, post, put},
};
use serde::Deserialize;
use serde_json::json;

use crate::state::{Alert, AuthRequest, RequestStatus, SharedState, unix_ms};

const INDEX_HTML: &str = include_str!("../web/index.html");

pub fn router(state: SharedState) -> Router {
    Router::new()
        .route("/", get(index))
        .route("/api/requests", post(create_request).get(list_requests))
        .route("/api/requests/{id}", get(get_request))
        .route("/api/requests/{id}/decision", post(decide_request))
        .route(
            "/api/requests/{id}/snapshot",
            put(put_request_snapshot).get(get_request_snapshot),
        )
        .route("/api/alerts", post(create_alert).get(list_alerts))
        .route(
            "/api/alerts/{id}/snapshot",
            put(put_alert_snapshot).get(get_alert_snapshot),
        )
        .route("/api/home", put(put_home).get(get_home))
        .with_state(state)
}

async fn index() -> Html<&'static str> {
    Html(INDEX_HTML)
}

// ---------------------------------------------------------------
// 共用回應：找不到、JPEG 圖片
// ---------------------------------------------------------------
fn not_found() -> Response {
    (StatusCode::NOT_FOUND, Json(json!({ "error": "not found" }))).into_response()
}

fn jpeg(bytes: Bytes) -> Response {
    ([(header::CONTENT_TYPE, "image/jpeg")], bytes).into_response()
}

// ---------------------------------------------------------------
// 授權請求
// ---------------------------------------------------------------
#[derive(Deserialize)]
struct NewRequest {
    action: String,
    #[serde(default)]
    source: String,
}

async fn create_request(State(st): State<SharedState>, Json(body): Json<NewRequest>) -> Response {
    let mut store = st.lock().unwrap();
    store.prune();
    let id = store.alloc_id();
    store.requests.insert(
        id,
        AuthRequest {
            id,
            action: body.action,
            source: body.source,
            created: std::time::Instant::now(),
            created_unix_ms: unix_ms(),
            status: RequestStatus::Pending,
            snapshot: None,
        },
    );
    println!("[request] #{id} created");
    (StatusCode::CREATED, Json(json!({ "id": id }))).into_response()
}

async fn get_request(State(st): State<SharedState>, Path(id): Path<u64>) -> Response {
    let mut store = st.lock().unwrap();
    match store.requests.get_mut(&id) {
        Some(r) => {
            r.refresh();
            Json(r.view()).into_response()
        }
        None => not_found(),
    }
}

#[derive(Deserialize)]
struct ListQuery {
    status: Option<String>,
}

async fn list_requests(State(st): State<SharedState>, Query(q): Query<ListQuery>) -> Response {
    let mut store = st.lock().unwrap();
    let only_pending = q.status.as_deref() == Some("pending");
    let mut list: Vec<_> = store
        .requests
        .values_mut()
        .map(|r| {
            r.refresh();
            r
        })
        .filter(|r| !only_pending || r.status == RequestStatus::Pending)
        .map(|r| r.view())
        .collect();
    list.sort_by_key(|v| std::cmp::Reverse(v.id));
    Json(list).into_response()
}

#[derive(Deserialize)]
struct Decision {
    decision: String,
}

async fn decide_request(
    State(st): State<SharedState>,
    Path(id): Path<u64>,
    Json(body): Json<Decision>,
) -> Response {
    let new_status = match body.decision.as_str() {
        "authorize" => RequestStatus::Authorized,
        "deny" => RequestStatus::Denied,
        _ => return (StatusCode::BAD_REQUEST, Json(json!({ "error": "bad decision" })))
            .into_response(),
    };

    let mut store = st.lock().unwrap();
    let Some(r) = store.requests.get_mut(&id) else {
        return not_found();
    };
    r.refresh();
    if r.status != RequestStatus::Pending {
        // 已經處理過或過期，不能再改
        return (StatusCode::CONFLICT, Json(r.view())).into_response();
    }
    r.status = new_status;
    println!("[request] #{id} -> {}", body.decision);
    Json(r.view()).into_response()
}

async fn put_request_snapshot(
    State(st): State<SharedState>,
    Path(id): Path<u64>,
    body: Bytes,
) -> Response {
    let mut store = st.lock().unwrap();
    match store.requests.get_mut(&id) {
        Some(r) => {
            r.snapshot = Some(body);
            StatusCode::NO_CONTENT.into_response()
        }
        None => not_found(),
    }
}

async fn get_request_snapshot(State(st): State<SharedState>, Path(id): Path<u64>) -> Response {
    let store = st.lock().unwrap();
    match store.requests.get(&id).and_then(|r| r.snapshot.clone()) {
        Some(b) => jpeg(b),
        None => not_found(),
    }
}

// ---------------------------------------------------------------
// 警報
// ---------------------------------------------------------------
#[derive(Deserialize)]
struct NewAlert {
    kind: String,
    message: String,
}

async fn create_alert(State(st): State<SharedState>, Json(body): Json<NewAlert>) -> Response {
    let mut store = st.lock().unwrap();
    let id = store.alloc_id();
    println!("[alert] #{id} {}: {}", body.kind, body.message);
    store.push_alert(Alert {
        id,
        kind: body.kind,
        message: body.message,
        created_unix_ms: unix_ms(),
        snapshot: None,
    });
    (StatusCode::CREATED, Json(json!({ "id": id }))).into_response()
}

#[derive(Deserialize)]
struct AlertQuery {
    #[serde(default)]
    after: u64,
}

async fn list_alerts(State(st): State<SharedState>, Query(q): Query<AlertQuery>) -> Response {
    let store = st.lock().unwrap();
    let list: Vec<_> = store
        .alerts
        .iter()
        .filter(|a| a.id > q.after)
        .map(|a| a.view())
        .collect();
    Json(list).into_response()
}

async fn put_alert_snapshot(
    State(st): State<SharedState>,
    Path(id): Path<u64>,
    body: Bytes,
) -> Response {
    let mut store = st.lock().unwrap();
    match store.alerts.iter_mut().find(|a| a.id == id) {
        Some(a) => {
            a.snapshot = Some(body);
            StatusCode::NO_CONTENT.into_response()
        }
        None => not_found(),
    }
}

async fn get_alert_snapshot(State(st): State<SharedState>, Path(id): Path<u64>) -> Response {
    let store = st.lock().unwrap();
    match store.alerts.iter().find(|a| a.id == id).and_then(|a| a.snapshot.clone()) {
        Some(b) => jpeg(b),
        None => not_found(),
    }
}

// ---------------------------------------------------------------
// 家中狀態
// ---------------------------------------------------------------
async fn put_home(State(st): State<SharedState>, Json(body): Json<serde_json::Value>) -> Response {
    let mut store = st.lock().unwrap();
    store.home = Some(body);
    store.home_updated_unix_ms = unix_ms();
    StatusCode::NO_CONTENT.into_response()
}

async fn get_home(State(st): State<SharedState>) -> Response {
    let store = st.lock().unwrap();
    Json(json!({
        "home": store.home,
        "updated_unix_ms": store.home_updated_unix_ms,
    }))
    .into_response()
}
