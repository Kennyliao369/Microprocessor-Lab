#!/bin/bash
# 一鍵啟動：載入 driver -> 背景啟動伺服器 -> 啟動 Qt 中控台
# 在 TX2 上、Code/ 資料夾內執行：bash tools/start.sh [初始密碼]
set -e
cd "$(dirname "$0")/.."
PASSWORD="${1:-1234}"

# 1. 載入 driver（已載入就先卸載，確保用的是最新編譯的版本）
if lsmod | grep -q '^alpha_home'; then
    sudo rmmod alpha_home
fi
sudo insmod driver/alpha_home.ko password="$PASSWORD"
dmesg | grep alpha_home | tail -n 1

# 2. 伺服器（已在跑就不重開）
if ! pgrep -x alpha-server > /dev/null; then
    nohup ./server/alpha-server > server/alpha-server.log 2>&1 &
    sleep 1
fi

# 3. 手機網址：優先用 Wi-Fi 的 IP，沒有就列出其他介面
WIFI_IP=$(ip -4 -brief addr show wlan0 2>/dev/null | awk '{print $3}' | cut -d/ -f1)
if [ -n "$WIFI_IP" ]; then
    echo "手機開：http://$WIFI_IP:8080"
else
    echo "wlan0 沒有 IP（尚未連上 Wi-Fi），手機無法連線。連熱點："
    echo "  sudo nmcli device wifi connect \"熱點名稱\" password \"熱點密碼\""
    echo "其他介面的網址："
    ip -4 -brief addr | awk '$1 != "lo" && $1 != "docker0" && $3 != "" {split($3, a, "/"); print "  " $1 ": http://" a[1] ":8080"}'
fi

# 4. Qt 中控台（需要 X11 畫面）
if [ -z "$DISPLAY" ]; then
    echo "DISPLAY 是空的，無法顯示 Qt 畫面。請用 ssh -X 連線，"
    echo "並確認筆電有安裝 xauth、筆電的 \$DISPLAY 有值。"
    echo "driver 與伺服器已啟動；修正後執行：./app/build/alpha_home app/alpha_home.ini"
    exit 1
fi
./app/build/alpha_home app/alpha_home.ini
