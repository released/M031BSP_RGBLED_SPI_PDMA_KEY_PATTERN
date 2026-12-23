# M032 RGB LED UART KEY Pattern

[繁體中文](README.md) | [English](README.en.md)

M032TD2AE 透過 UART0 接收 ASCII 按鍵，並由 SPI0 與 PDMA 驅動 1～32 顆串接式 RGB LED。韌體上電後以 8 顆、GRB 順序和 Rainbow 模式開始。

## 接線與啟動

| 訊號 | M032TD2AE（QFN33） | 用途 |
| --- | --- | --- |
| LED DIN | `PA.0 / SPI0_MOSI`，第 14 腳 | LED 資料輸出 |
| UART RX | `PB.12 / UART0_RXD`，第 31 腳 | 接 USB-to-TTL 轉接器 TX |
| UART TX | `PB.13 / UART0_TXD`，第 30 腳 | 接 USB-to-TTL 轉接器 RX |
| GND | 共地 | MCU、UART 轉接器與 LED 電源共地 |

1. 在 Keil µVision 開啟 [`SampleCode/Template/Keil/Template.uvprojx`](SampleCode/Template/Keil/Template.uvprojx)，選擇 `Project` 目標，以 Arm Compiler 6.22 建置。`obj` 目錄輸出 `template.hex` 和 `template.bin`。
2. 使用 3.3 V TTL UART 終端，設定 `115200 8-N-1`、無流量控制、逐鍵送出。啟動時 UART 會印出快捷鍵。
3. 需要變更串接顆數時，輸入 `N` 加上 `1`～`32`，再按 Enter。例如 `N32` 加 Enter 選擇 32 顆。`Esc` 取消輸入，超出範圍會保留原值。
4. 按 `1`～`9` 切換燈效。縮短顆數時，韌體會先清黑原範圍中的多餘 LED，再用新顆數持續播放。

LED 資料輸入的高電位門檻依燈珠型號而定。使用 5 V LED 時，依實際規格確認是否需要邏輯電位轉換。`rgb_effect.c` 的 `RGB_EFFECT_LED_ORDER` 可在建置前選擇 `RGB_ORDER_GRB`（預設）或 `RGB_ORDER_RGB`。

## 燈效與按鍵

| 鍵 | 燈效 | 單列 LED 表現 |
| --- | --- | --- |
| `1` | Rainbow 波浪 | 多色沿燈條流動 |
| `2` | Reactive 觸發 | 全條亮起後淡出 |
| `3` | Sinewave 正弦波 | 單色亮暗波沿燈條移動 |
| `4` | Breathing 呼吸 | 全條同步漸亮、漸暗 |
| `5` | Color Cycle 變幻 | 全條同步平滑換色 |
| `6` | Raining 下雨 | 帶有漸暗尾巴的亮點沿燈條落下 |
| `7` | Ripple 漣漪 | 光波從中央向兩端擴散後熄滅 |
| `8` | Twinkle 繁星 | 不同位置的亮點交替閃爍、淡出 |
| `9` | Snake 蛇行 | 三段亮度的蛇形亮帶首尾循環 |

| 鍵 | 操作 |
| --- | --- |
| `+` / `-` | 調亮／調暗，六段含熄滅，預設 128／255 |
| `F` / `S` | 加快／減慢，五段，預設第三段 |
| `C` | 循環切換紅、橙、黃、綠、青、藍、紫、粉紅。Rainbow 與 Color Cycle 調整色輪起點。 |
| `Space` | 重新觸發目前的 Reactive 或 Ripple。按 `2` 或 `7` 選取時也會直接觸發。 |
| `Z` / `z` | 重啟 MCU。若正在輸入 LED 顆數，先按 `Esc` 離開輸入模式。 |

字母鍵接受大小寫。亮度、速度和顏色由各燈效分別保存於 RAM，切換燈效後可沿用，重啟後恢復預設值。LED 顆數由所有燈效共用。參考 [COUGAR Ultimus Pro 手冊第 2 頁](https://cougargaming.com/fileadmin/downloads/USERS_MANUAL/COUGAR%20Ultimus%20Pro_usermanual.pdf)。

UART 終端會回報按鍵結果。切換燈效時顯示名稱及目前設定，調整時顯示實際套用的值。例如按下 `7`、`+`、`F`、`C`、`Space` 時會依序顯示下列訊息。

```text
Pattern 7 Ripple | Brightness 128/255 | Speed 3/5 | Color Red | LEDs 8
Brightness: 192/255
Speed: 4/5
Color: Orange
Triggered: Ripple
```

輸入 LED 顆數時會顯示輸入提示、套用值、取消或範圍錯誤。若接收資料遺失，終端會提示待處理按鍵已清除。`Z/z` 會在重啟前顯示 `Reset requested.`。

下圖示範從 Rainbow 切換到 `8`（Twinkle），接著調整亮度、速度和顏色。終端會逐次顯示套用的值，亮度與速度達到上下限時仍會回報目前值。

![UART 終端顯示切換到 Twinkle、亮度與速度調整及色盤切換](log.jpg)

## 韌體架構

```mermaid
flowchart LR
    RX[UART0 接收中斷] --> Queue[按鍵佇列]
    Queue --> Keys[UARTx_Process]
    Keys --> Effect[RGB_EffectProcess]
    Timer[TIMER0 的 1 ms 時基] --> Effect
    Effect --> Driver[RGB_LED_Show]
    Driver --> LEDs[SPI0 與 PDMA 輸出至 LED]
```

| 模組 | 職責 |
| --- | --- |
| `main.c` | 系統初始化、1 ms 計時、UART RX 佇列與 `UARTx_Process()` 按鍵派送 |
| `rgb_effect.*` | 各燈效參數、非阻塞動畫、色輪與顆數變更時的尾端清黑 |
| `rgb_led.*` | RGB／GRB 順序及亮度縮放、SPI0 波形編碼與 PDMA 傳送 |
| `Library/` | 範本的 Nuvoton M031 BSP、CMSIS 與啟動檔 |

SPI0 以 48 MHz 的 PCLK1 除以 7，實際速度約 6.857 MHz。每個 LED 位元由一個 SPI 位元組表示，`0xC0` 表示 0，`0xFC` 表示 1。每幀尾端有 256 個零值位元組，低電位約 299 µs。32 顆時，編碼緩衝區為 1,024 bytes。

`Library/` 中的 BSP 與 CMSIS 檔案保留各自的授權及著作權聲明。標示 `Apache-2.0` 的檔案適用 [Apache License 2.0](Library/LICENSE-APACHE-2.0)。
