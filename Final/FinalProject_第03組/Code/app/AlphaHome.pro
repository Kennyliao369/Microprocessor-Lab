QT += core gui widgets network
CONFIG += c++14 link_pkgconfig
PKGCONFIG += opencv4
TARGET = alpha_home
TEMPLATE = app

# 共用的 ioctl 定義在 driver 資料夾
INCLUDEPATH += src ../driver

# 編譯產物與執行檔放在 build/
DESTDIR = build
OBJECTS_DIR = build/obj
MOC_DIR = build/moc

SOURCES += \
    src/App.cpp \
    src/core/Config.cpp \
    src/core/FrameBuffer.cpp \
    src/core/ThreadStats.cpp \
    src/core/Types.cpp \
    src/hw/AlphaDevice.cpp \
    src/hw/Lcd1602.cpp \
    src/hw/Mcp3008.cpp \
    src/hw/VaultDevice.cpp \
    src/logic/DoorPanel.cpp \
    src/logic/HomeController.cpp \
    src/logic/VaultController.cpp \
    src/main.cpp \
    src/ui/AuditPage.cpp \
    src/ui/CameraView.cpp \
    src/ui/ControlPage.cpp \
    src/ui/MainWindow.cpp \
    src/ui/MonitorPage.cpp \
    src/ui/SettingsPage.cpp \
    src/vision/ParallelScan.cpp \
    src/vision/PersonDetector.cpp \
    src/workers/CameraWorker.cpp \
    src/workers/LcdWorker.cpp \
    src/workers/NetWorker.cpp \
    src/workers/OutputWorker.cpp \
    src/workers/SensorWorker.cpp \
    src/workers/VisionWorker.cpp

HEADERS += \
    src/App.h \
    src/core/Config.h \
    src/core/FrameBuffer.h \
    src/core/HomeState.h \
    src/core/ThreadStats.h \
    src/core/Types.h \
    src/hw/AlphaDevice.h \
    src/hw/Lcd1602.h \
    src/hw/Mcp3008.h \
    src/hw/VaultDevice.h \
    src/logic/DoorPanel.h \
    src/logic/HomeController.h \
    src/logic/VaultController.h \
    src/ui/AuditPage.h \
    src/ui/CameraView.h \
    src/ui/ControlPage.h \
    src/ui/MainWindow.h \
    src/ui/MonitorPage.h \
    src/ui/SettingsPage.h \
    src/vision/ParallelScan.h \
    src/vision/PersonDetector.h \
    src/workers/CameraWorker.h \
    src/workers/LcdWorker.h \
    src/workers/NetWorker.h \
    src/workers/OutputWorker.h \
    src/workers/SensorWorker.h \
    src/workers/VisionWorker.h

