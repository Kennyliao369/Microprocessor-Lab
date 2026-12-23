// 共用資料型別
//
// 各執行緒之間傳遞的資料都定義在這裡：
//   SensorData    感測器執行緒讀到的一筆資料
//   VisionResult  視覺執行緒的一次辨識結果
//   HomeData      整個系統的共用狀態（由 HomeState 以 mutex 保護）
#pragma once

#include <QMetaType>
#include <QRect>
#include <QSize>
#include <QString>
#include <QVector>

enum class Mode { Home, Theater, Away };
enum class VaultPhase { Idle, WaitRemote, Verifying, Open, Lockout };
enum class JoyDir { Up, Down, Left, Right, Press };

QString modeKey(Mode m);          // "home" / "theater" / "away"（給伺服器）
QString modeText(Mode m);         // 中文名稱（給 GUI）
QString modeShort(Mode m);        // 英文短名（給 LCD）
QString vaultKey(VaultPhase p);
QString vaultText(VaultPhase p);

// ---------------------------------------------------------------
// 感測器資料（SensorWorker 每 50ms 產生一筆）
// ---------------------------------------------------------------
struct SensorData {
    bool adcOk = false;       // MCP3008 是否可用
    bool alphaOk = false;     // /dev/alpha 是否可用
    int lightRaw = 0;         // 光敏電阻 ADC 原始值 0~1023
    int darkness = 0;         // 統一成「越大越暗」0~1023
    int joyX = 512;
    int joyY = 512;
    bool joyPressed = false;
    int distanceMm = -1;      // -1 = 沒有回波
    bool dhtOk = false;       // DHT11 讀數是否有效
    double temperature = 0.0; // ℃
    double humidity = 0.0;    // %RH
    bool locked = true;       // 門鎖狀態（driver 回報）
    bool armed = false;       // 是否持有開鎖資格
    quint8 leds = 0;          // LED 實際輸出
    bool buzzer = false;
};

// ---------------------------------------------------------------
// 視覺辨識結果（VisionWorker 每處理一張影像產生一筆）
// ---------------------------------------------------------------
struct VisionResult {
    qint64 frameSeq = 0;
    QSize frameSize;
    bool detectorReady = false;   // YOLO 模型是否載入成功
    QVector<QRect> persons;       // 偵測到的人
    QVector<QRect> badgeRegions;  // 有偵測到識別證顏色的區域
    int personCount = -1;         // -1 = 沒有模型，無法判斷
    double badgeRatio = 0.0;      // 識別證顏色佔檢查區域的比例
    bool badge = false;
    double motionRatio = 0.0;     // 與上一張影像差異像素比例
    bool motion = false;
    double inferMs = 0.0;
    double fps = 0.0;
};

// ---------------------------------------------------------------
// 系統共用狀態
// ---------------------------------------------------------------
struct HomeData {
    Mode mode = Mode::Home;
    bool night = false;
    int sceneLights = 0;          // 情境燈要亮幾顆（0~2）
    VaultPhase vault = VaultPhase::Idle;
    QString vaultMessage;
    bool alarm = false;           // 入侵警報中（紅燈閃爍、蜂鳴器持續響）
    bool warning = false;         // 短暫警告（紅燈閃爍，例如密碼錯誤）
    bool humid = false;           // 保險室濕度過高（紅燈閃爍直到恢復）
    bool cameraActive = false;    // 是否需要開啟攝影機
    bool cameraOk = false;        // 攝影機是否正在擷取
    bool serverOnline = false;
    SensorData sensors;
    VisionResult vision;
    QString lcd[2];               // LCD 目前內容（鏡像給 GUI）
};

Q_DECLARE_METATYPE(SensorData)
Q_DECLARE_METATYPE(VisionResult)
Q_DECLARE_METATYPE(JoyDir)
