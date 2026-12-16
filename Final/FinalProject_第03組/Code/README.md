# Lab10 第03組 期末專案：阿爾法智慧宅「夜幕守護計畫」

## 目錄

```
Code/
├── driver/           Kernel Driver（/dev/vault、/dev/alpha）
│   ├── alpha_home.c          驅動本體：黑盒子、伺服馬達 hrtimer PWM、超音波 IRQ、DHT11、LED/蜂鳴器
│   ├── alpha_home_ioctl.h    與 Qt 共用的 ioctl 定義
│   ├── vault_test.c          不經過 Qt 直接測 ioctl 的小工具
│   └── Makefile
├── app/              Qt5 中控台（C++14、qmake）
│   ├── AlphaHome.pro
│   ├── alpha_home.ini        所有可調參數（腳位以外）
│   └── src/
│       ├── core/     共用狀態 HomeState（mutex）、FrameBuffer、設定、執行緒統計
│       ├── hw/       硬體封裝：/dev/alpha、/dev/vault、MCP3008(spidev)、LCD1602(I2C)
│       ├── workers/  各執行緒：感測器、輸出、網路、LCD、攝影機、視覺
│       ├── vision/   YOLOv3-tiny 人物偵測、資料平行的顏色/動態統計
│       ├── logic/    居家情境、保險室流程（狀態機）、門口搖桿面板
│       └── ui/       主視窗與四個分頁
├── server/           Rust（axum）遠端授權伺服器＋手機頁面
├── tools/            啟動腳本、模型下載、udev 規則
└── docs/             接線圖（wiring.png、wiring.svg）
```

## 專案項目對照

| 項目 | 實作位置 | 說明 |
|---|---|---|
| 一 GUI | `ui/ControlPage` | 6 個快捷鍵（回家／劇院／離家警戒／保險室解鎖／安全稽核／解除警報）、密碼輸入框、數位訊號輸出面板（6 顆 LED、蜂鳴器、門鎖、LCD 鏡像） |
| 二 遠端協同 | `logic/VaultController`、`workers/NetWorker`、`server/` | Qt 輸入密碼後建立請求並附上抓拍照片，每 500ms 輪詢伺服器，手機按 Authorize 之後才送 ioctl |
| 三 GPIO＋多執行緒 | `workers/OutputWorker`、`App.h` | 4 顆狀態燈：綠燈恆亮、黃燈閃爍、藍燈恆亮、紅燈閃爍。6 個執行緒做任務平行，VisionWorker 內部切條做資料平行；共用狀態用 mutex 保護 |
| 四 光敏＋MCP3008 | `workers/SensorWorker`、`logic/HomeController` | 依暗度切換日夜（有遲滯），情境燈依暗度亮 0～2 顆 |
| 五 視覺 AI | `workers/CameraWorker`、`workers/VisionWorker` | 天黑時自動開啟 CSI 攝影機並嵌入 Qt；用 YOLOv3-tiny 偵測人，加上藍色識別證偵測與動態偵測 |
| 六 Driver | `driver/alpha_home.c`、`ui/AuditPage` | 感測器包成 driver；每次 ioctl 都把時間戳記、密碼、結果寫進 kernel ring buffer，再透過 `read()` 顯示在 Qt 上 |

### 加分（情境延伸）

| # | 元件 | 情境延伸 |
|---|---|---|
| B1 | DHT11 溫濕度 | 保險室防潮監控：濕度達 80% 時紅燈閃爍、蜂鳴器提示、LCD 與手機顯示警告，降到 75% 以下自動解除。driver 直接解碼 DHT11 單線協定 |
| B2 | HC-SR04P 超音波 | 保險室門前距離偵測：站到 50cm 內才開始 AI 驗證；離家警戒時有人靠近保險室即觸發警報。距離用 driver 的 GPIO 中斷量測 |
| B3 | 搖桿＋LCD1602 | 門口實體面板：LCD 選單可以看狀態、溫濕度、切換模式，也能用搖桿輸入 PIN 解鎖（一樣要手機授權） |
| （附加） | MG90S 伺服馬達＋有源蜂鳴器 | 實體門鎖：driver 用 hrtimer 產生 PWM，開鎖 10 秒後自動上鎖；蜂鳴器負責警報與操作提示音 |

離家警戒：按下後有 5 秒出門延遲，之後攝影機偵測到異常動態，或超音波連續偵測到有人靠近保險室，就會觸發警報（紅燈閃爍、蜂鳴器響），並把抓拍照片推送到手機。

### 其他設計

- 手機授權前可以先看到請求者的照片
- 防尾隨：鏡頭內有 2 人以上時拒絕開鎖，並推送警報到手機
- 密碼連錯 3 次鎖定 60 秒。driver 和 Qt 兩邊都有檢查
- 開鎖資格只能用一次：driver 只接受 UNLOCK 成功後 60 秒內的一次 OPEN
- 伺服馬達只能經由 `/dev/vault` 控制，沒辦法繞過授權直接開門
- 修改密碼也要經過手機授權

---

## 接線

![接線圖](docs/wiring.png)

GPIO 編號可以在 `insmod` 時用參數覆寫（見「insmod 參數」）。圖的原始檔是 `docs/wiring.svg`。

### 注意事項

1. 搖桿的 +5V 腳接 3.3V：MCP3008 用 3.3V 供電，輸入電壓不可以超過 VDD。
2. 搖桿 SW 放開時如果 ADC 讀值不穩，表示模組沒有內建上拉電阻，請依圖加一顆 10kΩ 上拉到 3.3V。
3. HC-SR04P 與 DHT11 接 3.3V 供電，這樣 Echo 與 DATA 的輸出才會是 3.3V。DHT11 的 DATA 需要上拉電阻，3 腳模組通常已經內建；如果是 4 腳裸元件，請在 DATA 與 3.3V 之間加一顆 10kΩ。
4. 伺服馬達、LCD1602 由 TX2 的 5V 供電。伺服馬達負載大時，可以改用外部 5V 電源，並和 TX2 共地。
5. LCD1602 的 I2C 背板如果把上拉電阻接到 5V，SDA/SCL 的閒置電壓會超過 3.3V。接線後請量測 SDA 對 GND 的電壓，超過 3.6V 時請移除背板上的上拉電阻。
6. 蜂鳴器由 GPIO 直接驅動。如果需要更大的音量，可以改用電晶體驅動。
7. 伺服馬達、超音波 Echo、DHT11 對時序要求高，必須接 SoC 的 GPIO，不能接 GPIO 擴充晶片的腳位（254、255）；接錯時 driver 會拒絕載入。LED 沒有時序要求，所以 LED1、LED4 接在擴充晶片的腳位上。
8. DHT11 是雙向單線訊號，不能接 J21 上標示「1.8/3.3V」的腳位（例如 pin 7、pin 29），這些腳位經過雙向電位轉換器，會和模組的上拉電阻衝突而讀不到資料；請接標示「3.3V」的腳位（pin 31）。

---

## TX2 環境準備（只需做一次）

```bash
# Qt5 開發套件（qmake 就在 qt5-default 裡）
sudo apt update
sudo apt install qt5-default qtbase5-dev i2c-tools

# 確認 OpenCV 有 pkg-config 檔（JetPack 內建 4.1.1）
pkg-config --modversion opencv4      # 沒有輸出的話：sudo apt install libopencv-dev

# 啟用 SPI（沒做會全部讀到 0），做完要重開機
sudo /opt/nvidia/jetson-io/config-by-function.py -o dtb spi4
sudo reboot

# 讓 nvidia 使用者可以存取 spidev 與 I2C
sudo cp tools/99-alpha-home.rules /etc/udev/rules.d/
sudo udevadm control --reload-rules && sudo udevadm trigger

# 連手機熱點（手機要跟 TX2 在同一個網路）
sudo nmcli device wifi connect "熱點名稱" password "熱點密碼"
ip -4 -brief addr show wlan0           # -4：只看 IPv4；-brief：精簡顯示

# 下載 YOLOv3-tiny 模型（約 34 MB）
bash tools/get_model.sh
```

LCD 位址確認（接好之後）：

```bash
sudo i2cdetect -y -r 1    # -y：不詢問確認；-r：用 read byte 探測；1：bus 編號
```

出現 `27` 或 `3f` 就對了；ini 的 `lcd_addr=0` 會自動嘗試這兩個位址。

---

## 編譯

### 1. Rust 伺服器（在 Arch 上交叉編譯）

```bash
cd Code/server
cargo build --release --target aarch64-unknown-linux-gnu    # linker 設定在 .cargo/config.toml
scp target/aarch64-unknown-linux-gnu/release/alpha-server nvidia@192.168.55.1:~/Lab10/Code/server/
```

### 2. 上傳原始碼到 TX2

```bash
scp -r Code nvidia@192.168.55.1:~/Lab10/
ssh -X nvidia@192.168.55.1     # -X：開啟 X11 轉送，Qt 畫面會顯示在筆電上
```

### 3. Driver（在 TX2 上）

```bash
cd ~/Lab10/Code/driver
make
gcc -Wall -Wextra -O2 -o vault_test vault_test.c
```

### 4. Qt 中控台（在 TX2 上）

```bash
cd ~/Lab10/Code/app
qmake AlphaHome.pro
make -j6                     # 執行檔在 build/alpha_home
```

---

## 執行

```bash
cd ~/Lab10/Code
bash tools/start.sh 1234     # 參數是初始密碼，預設 1234
```

這個腳本依序執行：`insmod` driver → 背景啟動伺服器 → 印出手機要開的網址 → 啟動 Qt。

手動執行的做法：

```bash
sudo insmod driver/alpha_home.ko password=1234
./server/alpha-server &                  # 預設 0.0.0.0:8080
./app/build/alpha_home app/alpha_home.ini
```

### insmod 參數（都有預設值）

| 參數 | 預設 | 說明 |
|---|---|---|
| `password` | 1234 | 初始密碼（之後可以在 Qt 設定頁修改） |
| `led_gpios` | 396,255,296,398,254,297 | 6 顆 LED，例：`led_gpios=396,255,296,398,254,297` |
| `buzzer_gpio` / `servo_gpio` | 389 / 388 | |
| `trig_gpio` / `echo_gpio` | 397 / 481 | 超音波 |
| `dht_gpio` | 298 | DHT11 資料腳 |
| `lock_angle` / `open_angle` | 0 / 90 | 伺服馬達上鎖、開鎖的角度 |
| `servo_min_us` / `servo_max_us` | 500 / 2400 | 0° 與 180° 對應的脈衝寬度 |
| `servo_hold_ms` | 800 | 轉到定位後送脈衝多久，0 = 一直送 |
| `fail_limit` / `lockout_sec` | 3 / 60 | 要和 ini 的 `[vault]` 一致 |

---

## 不用 Qt 測 driver

```bash
cat /dev/alpha                     # 一行：距離、溫度、濕度、dht（1 = 讀數有效）、門鎖、LED、蜂鳴器
echo "leds 0x3f" > /dev/alpha      # 6 顆 LED 全亮（bit0~5）
echo "led 3 1" > /dev/alpha        # 只亮紅燈
echo "buzzer 1" > /dev/alpha       # 蜂鳴器響；buzzer 0 關
watch -n 0.2 cat /dev/alpha        # 手在超音波前移動看 dist_mm；對 DHT11 哈氣看 hum 上升

./driver/vault_test unlock 0000    # 錯誤密碼 → failed (Permission denied)
./driver/vault_test unlock 1234    # 正確 → OK
./driver/vault_test open           # 伺服馬達轉到開鎖角度
./driver/vault_test close          # 回到上鎖角度
cat /dev/vault                     # 黑盒子："<秒>.<微秒> 指令 密碼 結果"
dmesg | grep alpha_home            # driver 訊息（卸載時會印出 DHT11 讀取失敗次數）
```

---

## 展示流程（約 8 分鐘）

| # | 操作 | 現場看到的 | 證明 |
|---|---|---|---|
| 0 | `tools/start.sh`；手機開網址 | 綠燈恆亮；LCD 顯示 `1 Status / Home Day`；手機顯示家中狀態 | — |
| 1 | 依序按 回家／劇院 模式 | 按鈕狀態切換，數位輸出面板與 LCD 同步；蜂鳴器短響 | 項目一 |
| 2 | 用手遮住光敏電阻 | 暗度條上升 → 夜間守護啟動，情境燈亮 1 → 2 顆，**攝影機自動開啟並嵌在 Qt 裡** | 項目四、五 |
| 3 | 按「離家警戒」，5 秒後在鏡頭前移動，或走到保險室門前 50cm 內 | 紅燈閃、蜂鳴器響，手機跳出警報和照片；畫面上有動態比例 | B2、項目五 |
| 4 | 按「解除警報」、切回回家；按「保險室解鎖」，**故意輸入錯誤密碼** | 黃燈閃、LCD 顯示 `Wait phone auth`；手機看到照片後按 Authorize → ioctl 回傳 FAIL → 紅燈閃、嗶三聲 | 項目二、六 |
| 5 | 再按一次，輸入正確密碼，手機按 Authorize | 進入 AI 驗證：LCD 顯示 `Come closer Dist 87cm` | 項目二 |
| 6 | 2 個人入鏡 | 顯示「疑似尾隨」，手機收到警報 | 項目五 |
| 7 | 1 人站進 50cm 內，出示藍色物品 | 綠框框住人、藍框框住識別證 → 1.5 秒後藍燈恆亮，**伺服馬達開鎖**，10 秒後自動上鎖 | 項目五、B2、伺服馬達 |
| 8 | 在門口用搖桿：往下切到 `5 Unlock vault`，按下，上下改數字、左右移動，按下送出 | 走同一套手機授權流程 | B3 |
| 9 | 對著 DHT11 哈氣 | 濕度上升超過 80% → 紅燈閃、嗶兩聲；LCD 切到 `2 Climate` 顯示 `HIGH!`；手機收到防潮警告；濕度降到 75% 以下自動解除 | B1 |
| 10 | 按「安全稽核」 | 列出每次 ioctl 的時間、密碼、結果（含錯誤那次）；再到終端機 `cat /dev/vault` 證明資料來自 kernel | 項目六 |
| 11 | 切到「系統監看」 | 7 個執行緒的頻率、耗時、thread id；mutex 存取次數；資料平行執行緒數 | 項目三 |

搖桿操作：**上下**切換頁面或改數字；**左右**移動 PIN 游標，在最左邊再按左會返回選單；**按下**執行。

---

## 調整參數（`app/alpha_home.ini`）

| 狀況 | 要調整的參數 |
|---|---|
| 天黑判斷相反 | `[light] dark_high=false` |
| 夜間門檻不對 | `[light] night_on`／`night_off`，也可以在「設定」分頁即時調整 |
| 環境濕度本來就偏高 | `[humidity] high_pct`／`ok_pct`，也可以在「設定」分頁即時調整 |
| 搖桿方向相反或 X/Y 對調 | `[joystick] invert_x`／`invert_y`／`swap_xy` |
| 畫面上下顛倒 | `[camera]` pipeline 裡的 `flip-method=2` |
| YOLO 太慢 | `[vision] input_size=320` |
| 識別證換顏色 | `[vision] badge_h_low`／`badge_h_high`（OpenCV 的 H 範圍是 0～180） |
| 伺服馬達角度不對 | `insmod ... lock_angle=0 open_angle=90` |
