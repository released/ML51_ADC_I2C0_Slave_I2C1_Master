# ML51 ADC DMA 與雙 I2C 操作指南

[繁體中文 README](../README.md) | [English README](../README.en.md)

## 功能與資料流

ML51EC0AE TSSOP28 使用兩組獨立的 I2C 與 ADC 電壓監測。I2C0 是 raw echo slave；EVB 的 I2C1 範例透過 UART 指令啟動。ADC 使用內建 DMA 連續掃描，再依 band-gap 校正碼估算 MCU VDD。I2C0 的要求不會自動轉送到 I2C1。

```mermaid
flowchart LR
    PicoMaster["Pico Master"] --> Slave["ML51 I2C0 Slave / 0x50"]
    Slave --> Echo["RX commit / echo response"]
    UART["UART0 one key / one packet"] --> Master["ML51 I2C1 / packet + ISR"]
    Master --> PicoSlave["Pico Slave / 0x42"]
    Schedule["Continuous foreground scan"] --> ADC["Band-gap + channels / ADC DMA"]
    ADC --> Voltage["mV / filter / snapshot"]
```

三條資料路徑分別為 I2C0 raw echo、EVB 的 I2C1 UART 範例，以及 ADC 取樣與電壓快照。兩條 I2C 可以分開接線與測試；ADC 不變更 I2C0 的 raw protocol。

## 接線與啟動

**ML51PC EVB 必須將 VREF 實際接到 MCU VDD。** 本範例停用內部 VREF 輸出，使用外部參考。下表 pin 編號為 ML51EC0AE TSSOP28 的封裝腳位。

| 訊號 | ML51 port | TSSOP28 pin |
| --- | --- | --- |
| I2C0 SCL / SDA | P4.1 / P4.0 | 27 / 28 |
| I2C1 SCL / SDA | P1.4 / P1.5 | 1 / 2 |
| EVB UART0 LOG／console TXD / RXD | P3.1 / P3.0 | 9 / 10 |
| ADC_CH0 | P2.5 | 12 |
| ADC_CH1 | P2.4 | 13 |
| ADC_CH2 | P2.3 | 14 |
| ADC_CH3 | P2.2 | 15 |
| ADC_CH4 | P2.1 | 16 |
| ADC_CH5 | P2.0 | 17 |
| Custom ADC_CH6 | P3.1 | 9 |
| ADC_CH7 | P3.2 | 8 |
| VREF，直接接 MCU VDD | VREF | 11 |

1. 使用相容的 3.3 V 邏輯與上拉，兩端共地。5 V 匯流排使用適當的雙向電位轉換。
2. SCL 對 SCL、SDA 對 SDA；Pico 端依工具的合法 controller／pin 配對設定。
3. 使用 Keil C51／uVision 開啟 `SampleCode/Template/Project/KEIL/Project_temp.uvproj`，選擇 `ML51_ADC_I2C_Demo`，執行 **Project → Rebuild all target files**。
4. 建置結果為 `SampleCode/Template/Project/KEIL/Output/ML51_ADC_I2C_Demo.hex`／`.bin`。燒錄依實際 Nu-Link／板子設定執行。
5. EVB 的 UART0 設為 115200 8N1，開機顯示角色、腳位與指令。P3.2 僅作 ADC CH7，不輸出 heartbeat。

程式使用 24 MHz HIRC、32 KB Flash 與 2 KB XRAM 配置。建置入口不會自動燒錄或連線到板子。

既有 After Build hook 透過 Keil C51 的 `NULink/Hex2Bin.exe`，由 HEX 產生 BIN。

## EVB 與 Custom 編譯模式

| 共用 Keil target | Header Define | 行為 |
| --- | --- | --- |
| `ML51_ADC_I2C_Demo` | `DEMO_ADC8_ENABLE=0` | 7 路 ADC（CH0～5、7）與 UART／printf |
| `ML51_ADC_I2C_Demo` | `DEMO_ADC8_ENABLE=1` | 8 路 ADC（CH0～7），UART／printf 編譯排除 |

專案只有一個 target。直接修改 `i2c_demo_config.h` 的 `DEMO_ADC8_ENABLE` 後重新建置；Keil 不另外覆寫此設定，兩種模式都產生相同路徑的 `ML51_ADC_I2C_Demo.hex`／`.bin`。

Custom 模式保留 I2C API 與 I2C0 raw echo，沒有 UART 觸發的 I2C1 指令。ADC 結果可在暫停的 debugger 中查看 `g_AdcMonitor`，或由同一前景迴圈呼叫 `ADC_Monitor_GetSnapshot()`。

## I2C0：由 Pico 發起四個範例

Pico 設為 Master、100 kHz、7-bit address `0x50`，不加 register／count／PEC。

| 次序 | 操作 | TX／讀取長度 | 預期結果 |
| --- | --- | --- | --- |
| 1 | Master Write | `11 22` | 提交短回應 |
| 2 | Master Read | 2 bytes | `11 22` |
| 3 | Master Write | `30 31 32 33 34 35 36 37 38 39 3A 3B 3C 3D 3E 3F` | 提交長回應 |
| 4 | Master Read | 16 bytes | `30..3F` |

- 開機的預設回應是 `A0..AF`，因此尚未 write 時也能獨立 read 2／16 bytes。
- 每次 read 從 byte 0 重新開始，超過回應長度的部分是 `FF`。
- ISR 在 STOP／接收 repeated START 時切換 buffer，下一次 read 不需等待 UART 或主迴圈。
- 接收上限為 32 bytes；第 33 byte NACK，溢位／中斷的 write 保留原回應。
- 空 write 不改變回應。UART 診斷事件可以合併，不能當成逐筆交易 trace。

2026-12-09 的 MCU UART 已記錄 2／4-byte write、9／16-byte echo，以及 write 8／read 9 時最後補 `FF`。資料節錄見 [README：I2C0 測試紀錄](../README.md#i2c0-測試紀錄)。

## I2C1：由 ML51 發起四個範例

此節適用 EVB 設定。Pico 設為 Slave、7-bit address `0x42`。每按一次 UART ASCII `1`～`4`，只提交一筆交易，等待結果後再按下一次。

實測使用 Pico I2C1 Slave（FW `1.0.31`），SDA=GP18 接 ML51 P1.5，SCL=GP19 接 ML51 P1.4；VCOM GP16 TX／GP17 RX 分別接 ML51 P3.0 RX／P3.1 TX。

| UART | ML51 操作 | Pico 準備／查看 | 資料 |
| --- | --- | --- | --- |
| `1` | Write reg `30`，4-byte payload | Slave Get RX | `11 22 33 counter` |
| `2` | Query reg `40`，read reg `41` | 先 Slave Set TX 完整 frame | 4-byte payload，8-byte frame |
| `3` | Write reg `50`，8-byte payload | Slave Get RX | `08 09 0A 0B 0C 0D 0E counter` |
| `4` | Query reg `60`，read reg `61` | 先 Slave Set TX 完整 frame | 16-byte payload，20-byte frame |

封包行為參考 [RH850 master 範例](https://github.com/released/Sample_Project_RH850_S1_RIIC_I2C_Master)，由 ML51 的非阻塞 I2C1 中斷傳輸執行。兩個 write 命令各有獨立 counter，從 `00` 開始，每次嘗試提交後遞增。

- 交易進行中再按命令鍵回報 `IN_USE`，不排隊、不取消當前交易，也不定時執行。
- 成功或失敗後都需再次按鍵／API 提交；開機與 recovery 都不自動重送資料交易。
- `d42` 在無進行中交易時設定另一個 7-bit device address，範圍 `08..77`。
- `?` 顯示選單。開機不會自動對外發起交易。
- `OK` 表示傳輸與已啟用的封包檢查通過；payload 不另做固定圖樣比對。
- Pico VCOM bridge 可用 GP16 TX／GP17 RX，分別接 ML51 P3.0 RX／P3.1 TX。
- `r` 要求 master recovery，封包進行中會拒絕；`s` 釋放 slave、丟棄未完成交易並等待空閒。

### 封包與 Pico 回應準備

```text
Write TX: 5A reg|W len data... cs A5
Read TX : 5A reg|W 00 cs A5
Read RX : reg|R len data... cs A5
cs = sum(reg + len + data...) & FF
```

| UART | 首次 Master TX | Pico Slave Set TX 範例 |
| --- | --- | --- |
| `1` | `5A 30 04 11 22 33 00 9A A5` | 無 |
| `2` | `5A 40 00 40 A5` | `41 04 00 01 02 03 4B A5` |
| `3` | `5A 50 08 08 09 0A 0B 0C 0D 0E 00 A5 A5` | 無 |
| `4` | `5A 60 00 60 A5` | `61 10 00 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D 0E 0F E9 A5` |

- Read 順序為 query write、STOP 完成、nominal 1 tick 延遲、新 START/read。Raw `WriteRead` 才使用 repeated START。
- 每次 read 都須有完整回應；一次性 TX FIFO 在下一次 read 前需重新 Slave Set TX。
- RX 驗證預期的 `reg|1`、長度與尾碼。`I2C_MASTER_RX_CHECKSUM_ENABLE` 在 `I2C_master_driver.h`，預設 `0`，設 `1` 才檢查 RX checksum；TX 一律產生 checksum。
- I2C0 保持原有 raw echo；兩組 port 的範例各自獨立，I2C0 不會解析或轉送這些封包。

### 實測紀錄

- 四個指令共有 41 筆成功交易，MCU TX 與 Pico Monitor RX 的 41 筆內容依序相同；實際 bytes 與各指令結果見 [README：I2C1 測試紀錄](../README.md#i2c1-測試紀錄)。
- 本次 RX checksum 檢查關閉。兩筆節錄的回覆 checksum 為 `4B`／`E9`，依實際 payload 應為 `8C`／`44`；啟用檢查時須更新 Pico 回覆。
- 首筆指令 `1` 曾逾時，後續手動提交成功。

另一版 Pico Tool 的複驗另比對 17 筆 MCU TX／Pico RX：指令 1／3／4 分別 4／9／4 筆，MCU 均為 OK；沒有指令 2。長回覆 checksum 仍未隨 payload 更新，詳見 [README 複驗表](../README.md#i2c1-另一版-pico-tool-複驗)。

### 封包 API

`I2C_Master_Transfer()` 接受 `I2C_MASTER_PACKET_TRANSFER_T`，內容包含 7-bit device、偶數 write register、TX pointer／payload length、讀取旗標、nominal 延遲與 RX pointer／frame length。

- `I2C_Master_SendWriteOnlyPacket(address, reg, payload, length)`：payload 0～32 bytes。
- `I2C_Master_WriteThenReadPacket(address, reg, frame, frame_length)`：空 payload 查詢加 nominal 1 tick 延遲，RX frame 4～36 bytes。
- 返回 `BUSY` 表示接受，等待 `I2C_Master_Status()` 離開 `BUSY` 才能使用成功結果。RX 需持續有效的 XDATA buffer；descriptor 與 TX 資料在返回後可重用。
- 前景呼叫 `I2C_Master_Service()`；Timer0 每 tick 呼叫一次 `I2C_Master_Tick1ms()`。兩者已包含 raw driver 的 service／tick，不可重複計時。
- 封包進行中，包括讀取延遲期間，不另行提交 raw 交易。封包 TxCount 保留 write phase 已 ACK 的 frame bytes，RxCount 為實收 frame bytes，不含 I2C address byte。

## Raw 中斷、API 與完成條件

```mermaid
flowchart TD
    Submit["API submit / copy TX"] --> Active["I2C1 ISR / transfer bytes"]
    Active --> Stop["Request STOP"]
    Stop --> Check["Foreground / check STOP"]
    Check --> Done["STOP clear / result ready"]
    Active --> Fault["NACK or bus error / STOP"]
    Fault --> Check
    Active --> Timeout["250 ticks / local release / unknown"]
    Check --> Stuck["20 STOP ticks / local release / unknown"]
    Active --> Lost["Arbitration lost / no STOP / unknown"]
```

API 返回 `BUSY` 表示已接受；另一筆要求回傳 `IN_USE`。I2C1 ISR 移動資料，在 read 最後一個 byte 發出 NACK。前景檢查 STOP 清除後才公布結果。

上圖為 raw transport。封包 API 在 query write 完成後，另須完成延遲、read 與封包驗證，才公布整筆結果。

- `I2C1_Master_Write(address, tx, length)`：單次 write。
- `I2C1_Master_Read(address, rx, length)`：單次 read。
- `I2C1_Master_WriteRead(address, tx, tx_length, rx, rx_length)`：write 後 repeated START 再 read。
- 位址使用未左移的 7-bit 值，每方向長度為 1～37 bytes；I2C0 接收上限仍為 32 bytes。
- TX 會在提交時複製；RX 是呼叫者持有的 XDATA buffer，交易結束前必須保持有效。
- Raw-only 應用可直接使用 `I2C1_Master_Service()`／`Tick1ms()` 與 `I2C1_Master_Status()`；目前範例由封包層統一轉呼叫。
- 軟體交易限 250 個 nominal 1 ms ticks，STOP 等待另限 20 ticks；實際時間受 ISR／前景延遲影響。
- I2C0 interrupt 6 與 I2C1 interrupt 24 不做 printf，也不在中斷內等待 STOP。

## TX／RX HEX LOG

EVB 透過 UART 顯示 TX／RX 資料，每行 8 bytes，最後一行只保留剩餘 bytes。完整 8 路 ADC 設定排除 UART／printf 與 LOG 快照儲存。

| 標頭 | 完整資料的保存時機 |
| --- | --- |
| `I2C1 TX submit` | Master 接受提交後保存 TX frame；實際 ACK 數另見交易結果 |
| `I2C1 RX complete` | 收齊預期長度；STOP／checksum 是否成功另看交易結果 |
| `I2C0 RX complete` | Slave 在 STOP／repeated START 邊界接受完整 write |
| `I2C0 TX complete` | Master 結束 read，保存實際送出的 bytes，包含超過 echo 長度時的 `FF` |

```text
I2C1 TX submit addr7=0x42 bytes=13
5A 50 08 08 09 0A 0B 0C
0D 0E 00 A5 A5
I2C1 RX complete addr7=0x42 bytes=20
61 10 00 01 02 03 04 05
06 07 08 09 0A 0B 0C 0D
0E 0F E9 A5
```

- 上例為兩筆獨立命令的格式，資料以 HEX 顯示，標頭列出 port、方向、7-bit 位址與 byte count。
- ISR 只保存有界快照；前景列印 HEX，不在 ISR printf，也不逐 byte 印出尚未收完的 RX。
- 部分／中止的 RX 只回報狀態及計數。完整 raw RX 即使後續 STOP／checksum 失敗，仍可顯示資料，不能以 `RX complete` 取代最終結果判斷。
- 每 port 可保存 4 筆快照，與會合併的狀態事件分開；後續 write 不改寫先前 TX／RX 紀錄。
- 佇列滿時顯示 `I2Cn LOG dropped=N records`；計數飽和標示 `>=255`。不為印齊 LOG 阻塞 I2C 或重送交易。
- 每筆最多保存 37 bytes，涵蓋全部 master API 與 2／16-byte slave 範例。超長 slave read 結束後會標示 `captured=37 TRUNCATED`；總長超過 byte 計數範圍時標示 `bytes>=255`。
- 命令仍不排隊；LOG 佇列只保存診斷快照。持續流量可能超過 UART 輸出速率，列印也會增加前景及 ADC 的延遲。
- `I2C1_Master_GetLog()`／`I2C0_Slave_GetLog()` 為前景取出入口；`GetLogDropped()` 取出並清除丟失計數。共用格式器位於 `i2c_log.c/.h`。

## ADC：連續取樣、VDD 與電壓

- ML51PC EVB 的七路逐路接 VDD 節錄見 [README 的 ADC VDD 測試表](../README.md#ml51pc-evb-adc-vdd)。各列來自不同 frame，接 VDD 時為滿刻度測試，不能取代 GND／已知電壓精度比對。
- 該擷取也包含無效參考電壓區段；只有 `status=1、valid=BF` 的完整 frame 納入表格。P2.0／CH5 節錄伴隨其他通道升高，通道隔離仍需控制其餘輸入後比對。

- 預期類比輸入為 0～1.8 V；ADC 供電與參考電壓規範為 2.5～5.5 V，不能以數位核心最低供電 1.8 V 代替 ADC 規範。
- Pin 11 VREF 直接接 MCU VDD，band-gap 結果推算為 `vdd_mv`。程式停用內部 VREF 輸出。

一般 PDMA channel 沒有 ADC request source。本範例使用 ADC 自帶的 continuous-conversion DMA，由 ADC interrupt 11 通知一批完成；前景程式再切換通道。

1. 開機使用 BSP `READ_BANDGAP()` 讀取 UID `0C/0D` 的出廠校正碼，校正條件為 3072 mV。碼值為 0／4095 時停止掃描，不套用固定典型值。
2. 只在 ADC 上電或錯誤恢復後等 2 個 nominal 1 ms ticks，超過原廠至少 20 µs 的 enable-to-ready 時間。
3. 保持 ADC 啟用，先量 band-gap，再量啟用的外部通道。`DEMO_ADC_FRAME_MS=0` 讓下一輪立即開始，無固定 frame 間隔或逐路 tick 等待。
4. 每批取 6 筆、捨棄前 2 筆；其餘 4 筆去掉一個最大值與一個最小值，對中間 2 筆取平均。
5. 以同輪 band-gap 換算 VDD 與各路 mV。預設 `DEMO_ADC_IIR_SHIFT=0`，`filtered_mv[]` 等於當輪 `millivolts[]`。

```text
VDD_mV = round(factory_bandgap_code × 3072 / measured_bandgap_code)
input_mV = round(channel_code × VDD_mV / 4095)
```

DMA 使用 9-byte XRAM buffer，包含 6 個高 8-bit bytes 與 3 個 low-nibble pairs。批次完成後 ADC 保持上電，ADCF 旗標維持為 1，阻止下一次轉換；前景處理完 buffer 才清旗標並重新觸發。中斷內不做 printf 或除法運算。

| 設定／結果 | 意義 |
| --- | --- |
| `DEMO_ADC_SAMPLE_DIVIDER=5` | Acquisition clock 為 24 MHz／32＝750 kHz，低於 TRM 的 1 MHz 上限；超限會編譯失敗 |
| `DEMO_ADC_ACQUISITION=0` | 最短 acquisition time，須確認輸入阻抗、板上 RC 與切換穩定時間 |
| `DEMO_ADC_FRAME_MS=0` | 前景連續掃描；可設 1～255 ms 排程間隔 |
| `DEMO_ADC_IIR_SHIFT=0` | 無 IIR 延遲；設為 2 可啟用 1/4 IIR |
| `vdd_mv` | 由 band-gap 與出廠校正碼推算的 MCU VDD |
| `raw[]` | 去極值平均後的 ADC 碼 |
| `millivolts[]` | 尚未加入 IIR 的本輪電壓 |
| `filtered_mv[]` | 在電壓域套用 IIR 的結果 |
| `sequence` | 完整成功 frame 的流水號 |
| `valid_mask` | 本輪可使用的通道；EVB 為 BF，Custom 為 FF |

- EVB 的 ADC LOG 開機關閉，按 a 切換，預設間隔 100 ms。Polling UART 列印期間會暫停前景掃描；8 路模式沒有此開銷。
- ADC 批次逾時為 20 ticks；VDD 估算值超出 2500～5500 mV 時拒絕該輪。錯誤清除 `valid_mask`，保留上一筆數值供診斷，直到完整新 frame 成功。
- 讀值需同時檢查 `status=ADC_MONITOR_OK` 與對應的 `valid_mask` 位元。

- `saturated_mask`：保留樣本中曾出現 full-scale，該路不能當作準確電壓估計。
- `over_range_mask`：本輪電壓超過預期 1800 mV；數值不裁切，也不是硬體過壓保護。
- 各路與 band-gap 不是同時取樣，VDD 應在一輪內足夠穩定。
- 單次轉換、每通道批次與整輪耗時，見下節「ADC LOG、轉換時間與輸出週期」。

## ADC LOG、轉換時間與輸出週期

- UART0 LOG／console：TXD=P3.1／pin 9，RXD=P3.0／pin 10，終端機設為 115200、8N1。
- 開機 ADC LOG 為 OFF；按一次 `a`／`A` 開啟，再按一次關閉。只控制 ADC 顯示，取樣及 I2C LOG 持續運作。
- `DEMO_ADC_LOG_INTERVAL_MS=100` 設定 nominal 100 ms 的開始到開始間隔；第一筆可立即輸出，成功資料須有新 sequence。錯誤印摘要與可用 BG 診斷，同樣限速。
- ADC 顯示讓位給進行中的 I2C1 範例；延遲／超時不補印積欠紀錄，狀態變化不繞過限速。
- 位址命令改為 `d42`（兩位 HEX，08～77，閒置時設定），避免與 ADC 開關衝突。
- `z`／`Z`：讀到按鍵後直接軟體 reset MCU，從 APROM 重新啟動；忙碌中或輸入半個位址時也接受。不等 UART／I2C 完成，不補送原交易。重新出現開機選單後，ADC LOG 為 OFF、I2C1 位址回預設 `0x42`。外部 device 不會跟著 reset，原 write 結果可能未知。
- `DEMO_ADC8_ENABLE=1` 排除全部 UART／printf／LOG，沒有終端機切換命令。

每個逗號分隔的 token 都包含通道前綴，逗號旁不加空白。EVB 7 路共 21 個獨立 key，例如 CH0.raw、CH0.mV、CH1.mV；接收端不需另做 CH 分組，也不會共用同一個 mV key。

格式示例（示意值，電壓單位 mV）：

```text
ADC seq=42 status=1 valid=BF BGcal=1536 BG=1536 VDD=3072mV sat=00 over=00
CH0.raw=1200,CH0.mV=900,CH0.filtered_mV=900
CH1.raw=2400,CH1.mV=1800,CH1.filtered_mV=1800
CH2.raw=0,CH2.mV=0,CH2.filtered_mV=0
CH3.raw=0,CH3.mV=0,CH3.filtered_mV=0
CH4.raw=0,CH4.mV=0,CH4.filtered_mV=0
CH5.raw=0,CH5.mV=0,CH5.filtered_mV=0
CH7.raw=0,CH7.mV=0,CH7.filtered_mV=0
```

- 摘要包含流水號、狀態、有效通道 mask、出廠／量測 band-gap、VDD、飽和與超範圍 mask；mask 為 HEX。
- status 0～5 依序為 STARTING、OK、CAL_INVALID、REFERENCE_INVALID、TIMEOUT、DMA_ERROR；錯誤時不輸出舊通道值作為本輪結果。
- `CHn.raw` 為去極值平均後的 ADC 碼；`CHn.mV` 為本輪電壓；`CHn.filtered_mV` 為 IIR 後電壓。預設 IIR bypass，兩個電壓相同；CH6 留給 UART TX。

- status OK 與 valid_mask 只表示本輪通過韌體檢查，不偵測輸入是否浮接，也不證明電壓精度；通道驗證須使用 GND 與已知電壓。

### Band-gap 無效時的診斷

`status=3` 是 REFERENCE_INVALID，`valid=00` 表示沒有本輪有效電壓；`BG=4095` 為 band-gap 讀值滿刻度。此時 `VDD=0` 表示尚未取得有效估值；若先前成功過，VDD 可能保留上一次值，不能當作目前實測供電。

故障時會額外列出該輪 band-gap 批次的暫存器快照，例如：

```text
ADC BG diag reg=4095 dma_last=4095 agree=1 base=2CB C0=88 C1=11 C2=00 SR=53 VRF=00
```

- `reg`：最後一次 BG conversion 的 ADCRH／ADCRL 原始值；`dma_last`：同一筆在 DMA buffer 的解碼值。它們不是去極值後的 `BG` 平均值。
- `agree=1`：最後一筆相同；若兩者都是 4095，優先核對板上 VREF／VDD 及類比供電。相同不代表整個 buffer 或電壓量測已驗證。
- `agree=0`：最後一筆不一致，應核對 DMA base、XRAM、資料排列及實際韌體版本。
- `base` 是 ADCBAH／ADCBAL 的實際設定值，須對照該版本 map 的 `dma_buffer`；範例的 2CB 不是固定配置。
- `C0/C1/C2/SR` 對應 ADCCON0／ADCCON1／ADCCON2／ADCSR；`VRF` 為 VRFCON。BG 的 mux 應為 C0 低四位 8，CONT＋ADCEN 為 C1=11；SR bit0 為 FDONE。
- `VRF=00` 只表示停用內部 VREF 輸出，使用外部 pin 11；它不能證明 pin 11 已有正確電壓。EVB 也需確認 VREF 實際接至 MCU VDD。
- 出現滿刻度時，先量 pin 11 VREF 對 GND 與 MCU VDD 的實際電壓。若 VREF 正確且原始 ADC 仍滿刻度，保留上述暫存器及量測資料繼續核對。
- 沒有完成本輪 BG 批次時不列舊診斷。快照由前景保存／輸出，維持同一 LOG 限速；不啟用內部 VREF，也不放寬 2.5～5.5 V 或滿刻度檢查。
- 故障摘要加診斷最長 162 字元，115200／8N1 約 14.063 ms；低於正常 7 路 LOG 的 407 字元預算。

### ADC 硬體轉換時間

依 [TRM Rev 2.02 §6.13.4，ADC Conversion Timing，p.552](https://www.nuvoton.com/export/resource-files/TRM_ML51_ML54_ML56_Series_EN_Rev2.02.pdf#page=552) 取樣加編碼公式，以現行設定計算：

```text
Fsample = 24 MHz / 2^5 = 750 kHz
Tsample = (4 × ADCAQT + 10) / Fsample
Tencode = 1 / 500 kHz = 2 µs
Tconvert = 10 / 750 kHz + 2 µs = 15.333 µs  (ADCAQT=0)
```

| 範圍 | 現行流程／轉換次數 | 純 ADC 時間估算 |
| --- | --- | --- |
| 單次 conversion | 1 次原始 12-bit 轉換 | 15.333 µs |
| 一路 channel／一次 band-gap 批次 | 6 次；丟前 2 次，保留 4 次再去最大／最小、平均 2 次 | 92 µs |
| EVB 全部外部通道 | 7 路 × 6＝42 次 | 644 µs |
| EVB 完整一輪，含 band-gap | (7＋1) × 6＝48 次 | 736 µs＝0.736 ms |
| Custom 全部外部通道 | 8 路 × 6＝48 次 | 736 µs |
| Custom 完整一輪，含 band-gap | (8＋1) × 6＝54 次 | 828 µs＝0.828 ms |

- band-gap 每輪取一批，採相同 6 次流程；不是每一路外部通道都再取 band-gap。
- 初次啟用／錯誤恢復另等 2 個 nominal ms；穩態不逐通道加此延遲。
- 以上只含 ADC 轉換；通道設定、DMA／ISR、解碼、除法、濾波、主迴圈與 UART 均另計，並非實測 frame period。
- 前景負責處理與重新觸發下一批，不能以 0.736／0.828 ms 宣稱實際更新率；變更 divider、acquisition 或取樣筆數須重算。

### UART 負載與最小間隔

| 項目 | 現行格式／條件 | 時間 |
| --- | --- | --- |
| 摘要 | 最長 78 字元，含 CRLF | 約 6.771 ms |
| 每一路通道列 | 最長 47 字元，含 CRLF | 約 4.080 ms |
| EVB 完整 LOG | 78＋7 × 47＝407 字元；8N1 每字元 10 bits | 約 35.330 ms |
| ADC＋LOG 已知部分 | 0.736＋35.330 | 約 36.066 ms |
| CPU／loop／ISR 規劃預留 | 假設 10 ms，非量測值 | 合計約 46.066 ms |
| 設定下限／預設 | 下限 50 ms；預設 100 ms | 50 ms 待實板核對；100 ms 約 10 筆／秒 |

```text
T_UART = 字元數 × (1 start + 8 data + 1 stop) / baud
T_period >= T_ADC + T_UART + T_CPU/loop/ISR + T_other_UART + margin
407 × 10 / 115200 = 35.329861 ms
```

- 計算採 nominal 115200；目前設定值為 24 MHz／(16 × 13) ≈115384.6 baud，對應 35.273 ms。HIRC 誤差與字元間軟體空隙另計，35.330 ms 不是整段 printf 實測時間。
- `putchar` 不額外插入 CR；每個 `\r\n` 已計為 2 字元。格式化與傳送可能重疊或形成空隙；C51 CPU／loop WCET 尚未量測。
- 編譯期拒絕低於 50 ms 或高於 65535 ms 的設定。50 ms 是依目前字串與假設 CPU 預算訂出的工程下限，並非已驗證最短安全週期；100 ms 也不是滿載 deadline 保證。
- 100 ms 時，ADC LOG 約占 35.3% UART 容量；I2C HEX、交易結果與選單等字串另加。例如另有 80 字元，純傳輸再增約 6.944 ms。
- 確認實際最小週期須在板上量測完整 ADC frame、ADC printf 與其餘 loop／ISR 的最差耗時，再加餘裕。LOG 關閉時持續掃描。

## ADC 濾波選擇與實板比對

預設使用短批次去極值平均，不加入 IIR 延遲。若實測雜訊偏大，可增加保留樣本數（最多 16 筆）或啟用 1/4 IIR；後者約需 8 個成功 frame 到達階躍的 90%。尖峰密集時可比較 median-of-5 的效果與取樣／排序成本。

平均可以降低隨機雜訊，但不保證增加有效位元，也不能取代類比抗混疊濾波。短時間批次平均不保證消除 50／60 Hz 干擾。

1. 先以電表量 VREF／VDD，比對 `vdd_mv`，確認接線與校正碼有效。
2. 逐路輸入已知的 0、900、1800 mV，分別比較 `millivolts[]` 與 `filtered_mv[]`。
3. 相鄰通道施加不同電壓，觀察通道切換串擾與高阻抗訊號的穩定時間。
4. 施加電壓階躍，確認濾波延遲符合用途；濾波前後讀值均保留以供比較。
5. 同時進行 I2C 操作，確認 ADC frame 有持續更新，並核對實際時序與雜訊。

## 錯誤與恢復

| 結果 | 意義與處理 |
| --- | --- |
| ADDRESS_NACK | 位址沒有獲得 ACK；核對 7-bit 位址、角色、接線與供電 |
| DATA_NACK | 部分資料可能已生效；先核對對端狀態 |
| BUS_NOT_IDLE | 該階段未啟動；封包的 query write 可能已完成，核對 SCL／SDA 與 TX ACK 計數 |
| TIMEOUT / STOP_TIMEOUT | 本機停止等待並重新啟用自己的 controller，遠端結果不明 |
| BUS_ERROR / ARBITRATION_LOST | 不假定 write 未生效；仲裁失敗不對其他 master 發 STOP |
| FRAME_ERROR | 回應 register、長度或尾碼不符；query write 可能已生效 |
| CHECKSUM_ERROR | 已啟用 RX checksum 檢查且驗證失敗；不自動重送 |

回覆遺失、timeout 或 controller 重新啟用不能證明遠端 write 沒有執行。Recovery 與原交易結果分開回報，恢復 READY 後仍需確認對端狀態，再決定下一筆交易。

## Bus hang recovery

- I2C 連線時機由外部測試決定，程式不以閒置電位判定 device 是否接上，也不做開機／定期探測。未接線可保持運行；開始交易前先完成接線、共地與上拉。READY 只表示本機可用，不代表遠端存在。
- Raw 提交時線路不空閒會回傳 BUS_NOT_IDLE，不發 START 或因此啟動 recovery；封包 query write 已完成的部分仍可能生效。


恢復使用前景狀態機，Timer0 提供 nominal 1 ms ticks；ISR 不等待線路、不列印 LOG。ADC 與另一個 I2C port 的 service 照常執行。

| Port／觸發 | 行為與退出條件 |
| --- | --- |
| I2C1 transfer 250 ticks 或 STOP 20 ticks 逾時、bus／protocol error | 結束原交易、釋放並重啟本機；失敗結果及 ACK／RX 計數保留 |
| I2C1 開機／閒置／尚未接線 | 不探測、不發起交易，也不因 idle low 自動 recovery |
| I2C1 SDA 低，SCL 能上升 | 最多 9 個 open-drain clear clocks；SDA 釋放後另外產生 STOP，還原 mux／clock 設定 |
| I2C1 SCL 持續低，或 9 clocks 後 SDA 未釋放 | 有界退出、回報 held-line，保持本機釋放；不反覆 clear |
| I2C0 addressed 後 250 ticks 無 byte／結束事件 | 停用本機、丟棄未完成 RX／TX，保留已提交 echo；空閒後恢復 `0x50` 位址與 ACK |
| I2C0 bus error／異常狀態 | ISR 清旗標並釋放本機，前景等待 idle 後重新啟用；不產生 clocks |

- Slave watchdog 追蹤 byte／結束事件的進展；每個有效事件會重新計時，不是以整筆交易長度判定。尚未 addressed 的外部 bus hold 不會阻塞 MCU；前端 master 負責 clear。
- I2C1 預設 `DEMO_I2C1_SINGLE_MASTER=1`，對應目前 ML51 對多個 device 的拓樸。設為 `0` 時，交易故障／手動 recovery 不產生 GPIO clocks，只重置本機並被動等待。兩種設定皆無 idle-low 自動恢復。
- 發生 arbitration lost 後，同次初始化期間禁止 GPIO clear；不對另一個 master 送 STOP，原結果維持 `ARBITRATION_LOST`。
- Master clear 最多 100 ticks，SCL 高／低各等 2 ticks並確認實際線路；`clear_clocks` 不含 STOP 準備的 edge。Timer／IRQ 在交易中失效會結束等待，不繼續保留 BUSY；恢復中失去 tick 會釋放 GPIO。
- Slave 釋放後最多等待 100 ticks才回報 held-line，後續只被動監看；兩條線連續 high 2 ticks 後自動重新啟用本機。
- Master 恢復失敗後也只被動等待 idle，或由新的 `r`／recovery API 明確要求另一個有界嘗試。沒有自動資料重送。

### API、狀態與診斷

- `I2C_Master_RequestRecovery()`：封包未完成時回傳 `IN_USE`；其餘轉交 raw recovery。Raw-only 可用 `I2C1_Master_RequestRecovery()`。
- Recovery request 返回 `BUSY` 表示已接受、`OK` 表示本機立即恢復。恢復完成以 `I2C1_Master_RecoveryStatus()` 判斷，不能以舊交易的 Status 判斷。
- `I2C1_Master_RecoveryCount()`／`RecoveryPulses()` 保留恢復次數與當次 clear clock 數；原交易結果、TX ACK 與 RX count 不因恢復成功而改寫。
- Slave 使用 `I2C0_Slave_RequestRecovery()`、`RecoveryStatus()`；事件快照包含 recovery／timeout count。手動釋放可中止半筆交易，已提交的 echo 不變。
- 前景持續呼叫 `I2C_Master_Service()` 與 `I2C0_Slave_Service()`；Timer0 每 tick 呼叫對應 `Tick1ms()`。ADC8 模式也會執行，沒有 UART 依賴。

| Bus status | 意義 |
| --- | --- |
| `0 READY` | 本機已啟用；master 提交仍檢查實際線路 |
| `1 RECOVERING` | Master 正在有界 clear |
| `2 WAIT_IDLE` | 本機已釋放，等待空閒 |
| `3 SCL_HELD` | SCL 持續被拉低 |
| `4 SDA_HELD` | SDA 未能釋放 |
| `5 RECOVERY_TIMEOUT` | Master 恢復期限／tick 條件不成立，已退出並釋放 |

Timeout 是本範例的應用政策，實際時間受中斷／前景延遲影響，並非 I²C 規範的通用時限。外部永久拉低 SCL／SDA 時，軟體無法保證恢復；device RESET／power cycle 需依實際電路處理。[NXP UM10204 §3.1.16](https://www.nxp.com/docs/en/user-guide/UM10204.pdf)

### 實板故障測試

1. 以可控 open-drain 治具模擬 SDA hold，觀察 clear clocks、STOP 與釋放；持續不釋放時核對 held-line 與停止嘗試。
2. 模擬 SCL hold 超過恢復期限，確認本機不強推 high、狀態可讀且 ADC sequence 持續更新。
3. 用可控制 STOP／時鐘的 master 中止 slave 半筆 RX／TX；確認 watchdog、舊 echo 保留、idle 後新 START 可工作。
4. 核對復原後的 mux、100 kHz 時序、clock stretching 與所有 ADC／I2C 並行行為；復原不是原 write 未生效的證據。

## 程式結構

應用程式位於 `SampleCode/Template/Project/`，模組用途見 [README 程式檔案](../README.md#程式檔案)。

BSP 與 startup 保留於 `Library/`。
