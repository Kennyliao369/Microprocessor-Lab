# Microprocesser System Lab

NTUT 2026 Y3S1 Microprocessor System Lab Class Project

Cross compilation from x86-archlinux to Jetson-TX2

> Not include class PDF and Report

## Environment

- Host: x86-archlinux
- Target: Jetson-TX2
- C++ cross compilation: gcc-linaro-7.3.1-2018.05-x86_64_aarch64-linux-gnu
- Qt: qtcreator
- Rust target: aarch64-unknown-linux-gnu

## 目錄結構

```
.
├── Lab1
│   ├── Lab01_第03組
│   └── docs.txt
├── Lab2
│   ├── Lab02_第03組
│   ├── lab02
│   └── docs.txt
├── Lab3
│   ├── Lab03_第03組
│   └── docs.txt
├── Lab4
│   └── lab04
├── Lab5
│   ├── lab05
│   └── docs.txt
├── Lab6
│   ├── Lab06_第03組
│   └── docs.txt
├── Lab7
│   ├── Lab07_第03組
│   └── docs.txt
├── Lab8
│   ├── lab08-1
│   ├── lab08-2
│   └── docs.txt
├── Lab9
│   ├
│   └
└── Final
    ├
    └
```

> `LabXX_第XX組` 目錄放置課程標準作業
> 
> `labXX` 目錄放置進階功能的 Rust 課外專案
>
> `docs.txt` 為專案筆記

---

## Lab1: 嵌入式系統編譯

- 使用 ssh 與 Jetson Tx2 平臺連線，並撰寫 Makefile
- 跨平臺編譯程式，傳輸到 Tx2 嵌入式系統上執行

### 實作內容

簡單寫了一個 Makefile ，並跨平臺編譯

### 建制及執行

TODO

## Lab2: 基礎 GPIO 控制

- 瞭解 Liunx 檔案系統的讀取、寫入，以及 physical pin 對應的 system file
- 學習 C 語言，透過指令傳入參數、撰寫 Makefile、跨平臺編譯環境
- 最後使用 C/C++ 控制 Tx2 GPIO 上面的 LED 燈珠

### C++ 實作內容

Makefile 簡單修改延用 Lab1

gpio.cpp 當成 gpio 控制的方便接口。main.cpp 做參數解析、流程控制

### Rust 實作內容

環境建制沒有遇到什麼重大問題，跨平臺便宜甚至比 C++ 方便

lib.rs 做 gpio 底層控制。main.rs 做參數解析、流程控制

多虧於 Rust 的錯誤處理方式，達成較少的代碼、更安全的錯誤處理

結構簡單明瞭

### 建制及執行

TODO

## Lab3: 嵌入式 QT 視窗程式開發

- QT 應用程式設計，瞭解「事件驅動」、「訊號與槽」機制
- 利用 QT 操作 Tx2 上面的 GPIO
- 完成簡易的 GUI LED 控制系統

### 實作內容

本實驗只能使用 C++ ，因為是 QT

界面拖拽了好久，為了讓 GUI 能自適應

主程式使用 u8 模擬 u4 當作 led 的座標，通過 左移/右移/翻轉 達成 Switch 、Running

還製作了簡單的打地鼠遊戲

自認為程式寫的工整、好讀、高效

Gpio 檔案操作的部分是 Claude 生成的，因為寫太多次，要吐了

感想是，QT 太多專用類型，要是入坑的話，會出不來，更何況我不想碰 C++ 呀

### 建制及執行

TODO

## Lab4: 構建 web sever

- 利用 Node.js 在 TX2 上面假設網頁伺服器
- 在網頁上操作，並控制 TX2 上面的 LED 燈珠
- 包含 LED 點亮、閃爍、流水燈、反向流水

### 實作內容

我才不會去寫 Node.js 呢

題外話：題目的子行程腳本控制 LED ，在多請求時會衝突

這種底層控制要達到最佳效率還得是 Rust 呀

這東西寫了好久。寫太底層了，用到一堆複雜概念。處理了幾乎所有可能的錯誤，受益良多

包含的內容：

- http 請求的接受請求、解析參數、回應請求，從底層實作了一次
- Leds 類型統一控制 gpio ，shine, switch, running, stop
- 製作線程池，同時接受多個請求
- 原子引用計數，共享信道到多個線程
- 信道收發，線程中共享信道
- 使用簡易併發，async 、await，防止 switch 、running 阻塞線程
- 使用 `Arc<AtomicBool>` ，原子引用 + 原子布林，在線程中共享可變數值
- 寫 html 。當按下按鈕，主動向服務器發起請求。接受結果，送回界面上

運作原理：

1. main 先開一個 handle_leds 的線程，此線程等待控制 led 的請求
2. main 持續等待 tcp 連接，收到後交給線程池執行 handle_connection 
3. handle_connection 解析 uri 並向 handle_connection 線程發送控制消息，並等待回信
4. handle_leds 線程收到 shine ，開始執行任務，並回覆結果
5. handle_leds 線程收到 switch 或是 running 會異步執行，這時還是可以繼續接受其他訊息，並返回 gpio 忙碌中
6. handle_leds 線程如果收到 stop 會主動打斷目前執行的 switch 或是 running ，並等待下次請求
7. handle_leds 線程如果收到 reverse ，會將 `Arc<AtomicBool>` 反向，而 running 會讀取 AtomicBool 及時判斷方向
8. handle_connection 收到 Leds 線程回信後，整理並向客戶返回訊息

行為模式：

- client 同時發送多個 shine 指令不衝突，會順序執行完
- client 發送 switch 馬上又發送 shine ，回報 gpio 忙碌中
- client 連續發送 running ，回報 gpio 忙碌中
- 亂送請求，回報錯誤

### 建制及執行

TODO

## Lab5: SPI 控制實習

- 使用 Python GPIO 讀取 Tx2 上 MCP3008 ADC 模組連接的光敏電阻，並顯示在終端
- 依照讀取出的數值控制兩個 LED

### 實作內容

雖然 Python 感覺也不錯，但是目前要是想寫 rust，並且 rust 有硬體 spi 的庫，方便又快速

按照 spidev 官方範例以及 mcp3008 datasheet ，就能輕鬆的寫好 mcp3008 抽象。可以簡單的設定頻道並讀取數值

結合之前 Lab 做過的 gpio 控制，完成這次 Lab 不算太難

### 建制及執行

TODO

## Lab6: Basic Embedded Linux Driver Design

編寫字元驅動程序，能夠掛載顯示裝置狀態，儲存、顯示計數

### 實作內容

一個禮拜從零開始寫出 Linux 驅動程序，會不會太困難，而且還是段考週

所以呢，本次內容完全由 Claude Opus 產出，下了一次 Prompt 就寫完了

離被 AI 取代的路有更進一步了

### 建制及執行

見 docs.txt

## Lab7: Caracter Device Driver and GPIO Interrupt

1. 編寫 LED 字元驅動程序，使用驅動程序控制 LED 狀態
2. 編寫按鍵中斷驅動程序，按下按鈕 dmesg 印出訊息以及次數
3. 編寫驅動程序，讀取 ADC 、光敏電阻的亮度
4. 使用 Python 結合 1 與 3 驅動程序，LED 跟隨環境去變化狀態

### 實作內容

已經沒有人類了，代碼要看自己看吧

### 建制及執行

見 docs.txt

## Lab8: 多執行緒平行運算與硬體終端快照

1. 1 + 2 + ... + 50,000,000 ，建立兩個線程，各執行一半，並用 led 顯示計算狀態
2. 兩個執行緒 + Mutex 安全的共享數值，一個執行緒讀取 adc，一個執行緒根據數值做相應動作
3. 按下按鈕觸發按鍵中斷，然後使用 GStreamer 拍照，最後輸出資源

### 實作內容

本次實驗只做了 1 與 2 ，3 交給組員的 AI

如果看到代碼裡面不明所以的冗餘功能，不用懷疑，題目就是這麼出的

lab08-1: 雖然都是手寫的不過有根據 Claude 的意見進行優化。
我覺得比較麻煩的地方是我把線程數量寫成可以變動的，所以每個線程需要計算的區間，會不太好計算。
led 的抽象，為了找回手感，我也重寫了一次，變成只專注於 led 的操作

lab08-2: 這個直接拿了 lab08-1 的 led 模組、lab05 的 mcp3008 模組來使用。不過題目的奇怪需求太多了，代碼幾乎很難寫的結構分明。寫了好久，最後順手加了個進度條上去。

老實說 2 的狀況並不適合用互斥鎖，而是使用 channel

### 建制及執行

TODO

## Lab9:

### 實作內容

### 建制以及執行

## Final:

### 實作內容

### 建制以及執行

---

待補：環境建制的方式、跨平臺編譯方式
