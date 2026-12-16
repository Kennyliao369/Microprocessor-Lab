// 阿爾法智慧宅 遠端授權伺服器
//
// 用法：alpha-server [監聽位址]
//   預設 0.0.0.0:8080，手機開 http://<TX2 IP>:8080

mod routes;
mod state;

use std::sync::{Arc, Mutex};

use state::Store;

#[tokio::main]
async fn main() {
    let addr = std::env::args()
        .nth(1)
        .unwrap_or_else(|| "0.0.0.0:8080".to_string());

    let shared = Arc::new(Mutex::new(Store::default()));
    let app = routes::router(shared);

    let listener = tokio::net::TcpListener::bind(&addr)
        .await
        .unwrap_or_else(|e| panic!("bind {addr} failed: {e}"));
    println!("alpha-server listening on http://{addr}");

    axum::serve(listener, app).await.expect("server error");
}
