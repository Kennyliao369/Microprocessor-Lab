// AppConfig：從 alpha_home.ini 讀入的全部設定
//
// 每個區段對應 ini 的一個 [section]，預設值寫在這裡，
// ini 沒寫的項目就用預設值。相對路徑以 ini 所在目錄為準。
#pragma once

#include <QString>

struct DeviceConfig {
    QString vault = "/dev/vault";
    QString alpha = "/dev/alpha";
    QString spi = "/dev/spidev3.0";
    int spiSpeedHz = 500000;
    QString i2c = "/dev/i2c-1";
    int lcdAddr = 0;              // 0 = 自動嘗試 0x27、0x3F
};

struct AdcConfig {
    int lightCh = 0;
    int joyXCh = 1;
    int joyYCh = 2;
    int joySwCh = 3;
};

struct LightConfig {
    bool darkHigh = true;         // true：越暗 ADC 越大
    int nightOn = 600;            // 暗度 >= 此值進入夜間
    int nightOff = 500;           // 暗度 <= 此值離開夜間（遲滯）
    int veryDark = 800;           // 暗度 >= 此值情境燈亮 2 顆
};

struct JoystickConfig {
    bool swapXY = false;
    bool invertX = false;
    bool invertY = false;
    int low = 250;                // 低於此值算推到底
    int high = 770;               // 高於此值算推到底
    int pressedBelow = 100;       // SW 的 ADC 低於此值算按下
    int repeatMs = 400;           // 推住不放的重複間隔
};

struct CameraConfig {
    QString pipeline;
    int uiFps = 15;               // 送到 GUI 的最高幀率
};

struct VisionConfig {
    QString cfg;
    QString weights;
    int inputSize = 416;
    float confThreshold = 0.4f;
    float nmsThreshold = 0.4f;
    int workers = 4;              // 資料平行的執行緒數
    int badgeHLow = 100;          // 識別證顏色（HSV，預設藍色）
    int badgeHHigh = 130;
    int badgeSLow = 120;
    int badgeVLow = 70;
    double badgeRatio = 0.02;     // 顏色像素比例超過此值算有識別證
    double motionRatio = 0.02;    // 差異像素比例超過此值算有動態
};

struct VaultConfig {
    int approachMm = 500;         // 要站到多近才開始 AI 驗證
    int holdMs = 1500;            // 條件需持續成立多久
    int verifyTimeoutS = 30;
    int openSecs = 10;            // 開鎖後幾秒自動上鎖
    int failLimit = 3;            // 與 driver 的 fail_limit 一致
    int lockoutS = 60;            // 與 driver 的 lockout_sec 一致
    bool requirePerson = true;    // 需要 YOLO 偵測到正好 1 人
    int pinLength = 4;            // 門口面板輸入的 PIN 位數
};

struct ServerConfig {
    QString url = "http://127.0.0.1:8080";
    int pollMs = 500;
};

struct HumidityConfig {
    double highPct = 80.0;        // 濕度 >= 此值發出警告
    double okPct = 75.0;          // 濕度 <= 此值解除（遲滯）
};

struct AlarmConfig {
    int durationS = 10;
    int cooldownS = 15;           // 同類警報推送到手機的最短間隔
};

struct AppConfig {
    DeviceConfig device;
    AdcConfig adc;
    LightConfig light;
    JoystickConfig joystick;
    CameraConfig camera;
    VisionConfig vision;
    VaultConfig vault;
    ServerConfig server;
    HumidityConfig humidity;
    AlarmConfig alarm;

    static AppConfig load(const QString &path);
};
