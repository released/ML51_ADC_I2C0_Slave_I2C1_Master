# ML51 ADC DMA / I2C0 Slave / I2C1 Master

[繁體中文](README.md) | [English](README.en.md)

ML51EC0AE 雙 I2C 與 ADC DMA 範例。

- I2C0 作為 Slave，接收前端 Master 寫入的資料，並提供 echo 回讀。
- I2C1 作為 Master，提供非阻塞 read／write API，以及四組 UART 按鍵測試。
- ADC 連續讀取各路輸入，利用 band-gap 校正碼計算 VDD，再換算輸入電壓。

[操作指南](docs/PROJECT_GUIDE.md) · [HTML](docs/PROJECT_GUIDE.html) · [PDF](docs/PROJECT_GUIDE.pdf)（繁體中文）

## 開發環境

| 項目 | 設定 |
| --- | --- |
| MCU | ML51EC0AE，TSSOP28 |
| 測試板 | ML51PC EVB |
| IDE／編譯器 | Keil uVision／C51，LARGE memory model |
| 系統時脈 | 24 MHz HIRC |
| UART0 | 115200，8N1 |

## 接線

**ML51PC EVB 使用 ADC 時，必須將 VREF 接到 MCU VDD。**

下表為 ML51EC0AE TSSOP28 的腳位；[腳位圖](SampleCode/Template/Project/ML51EC0AE_pin_assignment.jpg) 位於工程目錄。

| 功能 | Port | Pin | 設定 |
| --- | --- | --- | --- |
| I2C0 SCL／SDA | P4.1／P4.0 | 27／28 | Slave，7-bit address `0x50` |
| I2C1 SCL／SDA | P1.4／P1.5 | 1／2 | Master，100 kHz |
| UART0 TXD／RXD | P3.1／P3.0 | 9／10 | LOG 與按鍵指令 |
| ADC CH0 | P2.5 | 12 | 類比輸入 |
| ADC CH1 | P2.4 | 13 | 類比輸入 |
| ADC CH2 | P2.3 | 14 | 類比輸入 |
| ADC CH3 | P2.2 | 15 | 類比輸入 |
| ADC CH4 | P2.1 | 16 | 類比輸入 |
| ADC CH5 | P2.0 | 17 | 類比輸入 |
| ADC CH6 | P3.1 | 9 | 與 UART TX 共用，僅 8 路模式啟用 |
| ADC CH7 | P3.2 | 8 | 類比輸入 |
| VREF | VREF | 11 | 接 MCU VDD，內部 VREF 輸出關閉 |

- I2C0、I2C1 分開接線測試，SCL 對 SCL、SDA 對 SDA，兩端共地。SCL／SDA 需有外部上拉。
- Pico 使用 3.3 V 邏輯，直連時採相容的 3.3 V 供電與上拉；5 V 匯流排需加雙向電位轉換。
- ADC 預期輸入為 0～1.8 V；ADC 供電與參考電壓範圍為 2.5～5.5 V。

## Keil 工程設定

1. 開啟 `SampleCode/Template/Project/KEIL/Project_temp.uvproj`。
2. 選擇 `ML51_ADC_I2C_Demo`，執行 **Project → Rebuild all target files**。
3. 輸出位於 `SampleCode/Template/Project/KEIL/Output/`，檔名為 `ML51_ADC_I2C_Demo.hex` 與 `ML51_ADC_I2C_Demo.bin`。

BIN 由工程的 After Build 設定呼叫 `NULink/Hex2Bin.exe` 產生。

ADC 路數由 [i2c_demo_config.h](SampleCode/Template/Project/i2c_demo_config.h) 的 `DEMO_ADC8_ENABLE` 選擇：

| DEFINE | 使用通道 | UART／printf |
| --- | --- | --- |
| `0`（預設，EVB） | CH0～5、CH7，mask `BF` | 啟用，P3.1 保留給 UART TX |
| `1`（Custom） | CH0～7，mask `FF` | 編譯排除 |

修改 DEFINE 後重新建置。兩種設定共用同一個 target 與輸出檔名；8 路模式保留 I2C API，沒有 UART 按鍵指令。

## UART 指令

| 按鍵 | 功能 |
| --- | --- |
| `1`～`4` | 執行下方 I2C1 Master 範例 |
| `dHH` | 設定 I2C1 的 7-bit device address，例如 `d42`；範圍 `08..77`，閒置時接受 |
| `a`／`A` | 開啟／關閉 ADC LOG，開機預設 OFF |
| `r` | I2C1 Master bus recovery，交易進行中會拒絕 |
| `s` | 釋放 I2C0 Slave，丟棄未完成交易並等待空閒 |
| `z`／`Z` | MCU 軟體 reset，從 APROM 重新啟動 |
| `?` | 顯示選單 |

I2C1 每按一次執行一筆交易；忙碌時回報 `IN_USE`，不排隊或定期重送。Reset 指令在忙碌或輸入半個位址時也接受；重開後 ADC LOG 為 OFF，I2C1 位址回到 `0x42`。

I2C TX／RX 以 HEX 顯示，每行 8 bytes。Master TX 在提交時保存內容，RX 收齊後才列印；交易結果另列於摘要。輸出格式例如：

```text
I2C1 TX submit addr7=0x42 bytes=13
5A 50 08 08 09 0A 0B 0C
0D 0E 00 A5 A5
```

## I2C0 Slave 測試

接線方向：Pico Master → ML51 I2C0 Slave。

Pico 設為 Master、100 kHz，目標 7-bit address 為 `0x50`。傳送原始 bytes，不加 register 或 EEPROM address。

| 次序 | Pico 操作 | 資料／長度 | ML51 回應 |
| --- | --- | --- | --- |
| 1 | Write | `11 22`，2 bytes | 保存收到的資料 |
| 2 | Read | 2 bytes | `11 22` |
| 3 | Write | `30 31 32 33 34 35 36 37 38 39 3A 3B 3C 3D 3E 3F`，16 bytes | 更新回讀資料 |
| 4 | Read | 16 bytes | `30..3F` |

- 尚未 write 時，預設回讀資料為 `A0..AF`。
- 每次 read 從 byte 0 開始，超過已保存長度的部分回傳 `FF`。
- Write 上限為 32 bytes，在 STOP 或 repeated START 邊界提交；空 write、溢位或中止的 write 保留原回讀資料。

### I2C0 測試紀錄

以下為 2026-12-09 的 MCU UART 紀錄，Pico 作為 Master，目標位址為 `0x50`。

| Pico 操作 | 寫入資料 | MCU UART 結果 |
| --- | --- | --- |
| Write 2 bytes | `11 22` | RX 2 bytes，內容相同 |
| Write 4 bytes | `55 66 77 88` | RX 4 bytes，內容相同 |
| Write 9／Read 9 bytes | `AA BB CC DD 11 22 33 44 55` | MCU RX 與 TX 內容相同 |
| Write 8／Read 9 bytes | `11 22 33 44 55 66 77 88` | 前 8 bytes 相同，第 9 byte 為 `FF` |
| Write 16／Read 16 bytes | `30..3F` | MCU RX 與 TX 均為 `30..3F` |

16-byte 收發節錄，每行 8 bytes：

```text
I2C0 RX complete addr7=0x50 bytes=16
30 31 32 33 34 35 36 37
38 39 3A 3B 3C 3D 3E 3F
I2C0 TX complete addr7=0x50 bytes=16
30 31 32 33 34 35 36 37
38 39 3A 3B 3C 3D 3E 3F
```

資料來源：`20261209_164305.log`、`20261209_164334.log`。

## I2C1 Master 測試

接線方向：ML51 I2C1 Master → Pico Slave。

Pico 設為 Slave，7-bit address 為 `0x42`。Read 測試前，先用 Pico 的 Slave Set TX 放入完整回應；下一次 read 前需重新準備。

本次使用 Pico I2C1 Slave，韌體版本 `1.0.31`，接線如下：

| 訊號 | ML51 | Pico |
| --- | --- | --- |
| SCL | P1.4，pin 1 | GP19 |
| SDA | P1.5，pin 2 | GP18 |
| UART RX | P3.0，pin 10 | GP16 TX |
| UART TX | P3.1，pin 9 | GP17 RX |

| 按鍵 | 操作 | Payload |
| --- | --- | --- |
| `1` | Write reg `30` | 4 bytes：`11 22 33 counter` |
| `2` | Query reg `40`，read reg `41` | 讀取 4-byte payload，完整 frame 為 8 bytes |
| `3` | Write reg `50` | 8 bytes：`08 09 0A 0B 0C 0D 0E counter` |
| `4` | Query reg `60`，read reg `61` | 讀取 16-byte payload，完整 frame 為 20 bytes |

兩個 write 命令的 counter 各自從 `00` 開始，每次嘗試提交後遞增。Read 流程為 query write → STOP → 等待 nominal 1 ms tick → START/read。

### 封包格式

```text
Write TX: 5A reg|W len data... cs A5
Read TX : 5A reg|W 00 cs A5
Read RX : reg|R len data... cs A5
cs = sum(reg + len + data...) & FF
```

| 按鍵 | 第一次送出的 TX | Pico Slave Set TX |
| --- | --- | --- |
| `1` | `5A 30 04 11 22 33 00 9A A5` | 無 |
| `2` | `5A 40 00 40 A5` | `41 04 00 01 02 03 4B A5` |
| `3` | `5A 50 08 08 09 0A 0B 0C 0D 0E 00 A5 A5` | 無 |
| `4` | `5A 60 00 60 A5` | `61 10 00 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D 0E 0F E9 A5` |

RX 檢查 register、長度與尾碼。`I2C_MASTER_RX_CHECKSUM_ENABLE` 預設為 `0`，改為 `1` 才檢查 RX checksum；TX 一律產生 checksum。

### I2C1 測試紀錄

四個指令的成功紀錄如下。共 41 筆成功交易，MCU TX 內容與 Pico Monitor 的 41 筆 RX 逐筆相同。

| 按鍵 | OK 筆數 | tx_ack | rx | status |
| --- | --- | --- | --- | --- |
| `1` | 7 | 9 | 0 | `0x28` |
| `2` | 10 | 5 | 8 | `0x58` |
| `3` | 9 | 13 | 0 | `0x28` |
| `4` | 15 | 5 | 20 | `0x58` |

`tx_ack`、`rx` 為完整 frame 的 byte 數，不含 I2C address。以下 MCU TX 內容也記錄於 Pico Monitor：

```text
I2C1 TX submit addr7=0x42 bytes=9
5A 30 04 11 22 33 01 9B
A5
I2C1 packet cmd=1 addr7=0x42 OK status=0x28 tx_ack=9 rx=0

I2C1 TX submit addr7=0x42 bytes=13
5A 50 08 08 09 0A 0B 0C
0D 0E 00 A5 A5
I2C1 packet cmd=3 addr7=0x42 OK status=0x28 tx_ack=13 rx=0
```

Read 各取一筆 MCU 實際輸出：

```text
I2C1 RX complete addr7=0x42 bytes=8
41 04 00 01 02 44 4B A5
I2C1 packet cmd=2 addr7=0x42 OK status=0x58 tx_ack=5 rx=8

I2C1 RX complete addr7=0x42 bytes=20
61 10 00 01 02 5E 04 05
06 07 08 09 0A 0B 0C 0D
0E 0F E9 A5
I2C1 packet cmd=4 addr7=0x42 OK status=0x58 tx_ack=5 rx=20
```

- 這次使用 `RX checksum verify=0`。上述實際回覆的 checksum 分別保留為 `4B`、`E9`；依 payload 計算應為 `8C`、`44`。若開啟 RX checksum 檢查，Pico 的 checksum 也需同步更新。
- 指令 `1` 的首筆曾回報 `TIMEOUT`、`tx_ack=0`；後續手動提交成功，成功範例的 counter 因此從 `01` 開始。

資料來源：MCU `20261209_164334.log`；Pico `pico_hid_log.log`、`pico_hid_log2.log`。

### I2C1 另一版 Pico Tool 複驗

2026-12-09 另一次 MCU Master → Pico Slave 擷取中，Pico Monitor 的 17 筆 RX 與 MCU 對應的 TX 內容、順序相同，MCU 結果皆為 `OK`。

| 按鍵 | 對應筆數 | 內容 |
| --- | --- | --- |
| `1` | 4 | 4-byte write，counter `00..03` |
| `3` | 9 | 8-byte write，counter `09..11` |
| `4` | 4 | query write，接著收到 20-byte response |

- 這份 Pico 擷取沒有指令 `2`；MCU 檔案前段的舊交易未重複計入。
- RX checksum 仍關閉。第一筆長回覆如下，實收 checksum 為 `E9`，依內容應為 `5F`；四筆長回覆均需隨 payload 更新 checksum。

```text
61 10 00 01 02 79 04 05
06 07 08 09 0A 0B 0C 0D
0E 0F E9 A5
```

資料來源：MCU `mcu.log`；Pico `pico_hid_log3.log`，Pico firmware `1.0.31`。

### API

- [i2c1_master.h](SampleCode/Template/Project/i2c1_master.h)：`I2C1_Master_Write()`、`I2C1_Master_Read()`、`I2C1_Master_WriteRead()`，每方向 1～37 bytes；WriteRead 使用 repeated START。
- [I2C_master_driver.h](SampleCode/Template/Project/I2C_master_driver.h)：`I2C_Master_Transfer()` 與封包 write／read 入口，write payload 為 0～32 bytes，RX frame 為 4～36 bytes。
- 位址使用未左移的 7-bit 值，封包的 write register 為偶數。API 接受後回傳 `BUSY`，以 `I2C_Master_Status()` 查詢封包結果；RX 使用 XDATA buffer，保留至完成。
- 前景呼叫 `I2C_Master_Service()`，Timer0 每 nominal 1 ms 呼叫 `I2C_Master_Tick1ms()`；兩者已包含 raw driver 的 service／tick。

## I2C Bus Recovery

- I2C 未接線時可保持運行，開機與閒置不探測 device，也不因 idle low 啟動 recovery。
- I2C1 交易逾時為 250 ticks，STOP 等待為 20 ticks。逾時、bus／protocol error 或 `r` 指令會啟動 recovery；單 Master 模式最多送出 9 個 clear clocks。
- SCL 持續被拉低或 clear 失敗時，釋放本機並等待線路恢復。Arbitration lost 後不使用 GPIO clear。
- I2C0 Slave 不產生 clear clocks；逾時或 bus error 時丟棄半筆交易，保留已提交的 echo，待空閒後重新啟用。
- Recovery 不重送資料。Timeout／reset 後，外部 device 可能已收到部分 write，需先確認其狀態。

恢復狀態碼、時間設定與永久拉低的處理，見[操作指南](docs/PROJECT_GUIDE.md#bus-hang-recovery)。

## ADC

ADC 使用自帶的 continuous-conversion DMA 與 interrupt 11。每輪先讀 band-gap，再依序讀取啟用的通道；一般 PDMA channel 未參與 ADC 傳輸。

每通道取 6 筆：捨棄前 2 筆，剩下 4 筆再去掉最大與最小值，平均中間 2 筆。預設 `DEMO_ADC_IIR_SHIFT=0`，不加 IIR；設為 `2` 時使用 1/4 IIR。

```text
VDD_mV = round(factory_bandgap_code × 3072 / measured_bandgap_code)
input_mV = round(channel_code × VDD_mV / 4095)
```

出廠 band-gap 校正碼由 BSP `READ_BANDGAP()` 讀取。ADC 預設連續掃描；`a` 鍵只切換 LOG。Polling UART 列印期間，前景掃描會受輸出時間影響。

UART 輸出節錄（示意值，單位 mV）：

```text
ADC seq=42 status=1 valid=BF BGcal=1536 BG=1536 VDD=3072mV sat=00 over=00
CH0.raw=1200,CH0.mV=900,CH0.filtered_mV=900
CH1.raw=2400,CH1.mV=1800,CH1.filtered_mV=1800
```

| 欄位 | 說明 |
| --- | --- |
| `raw` | 去極值平均後的 12-bit ADC 碼 |
| `mV` | 由本輪 VDD 換算的輸入電壓 |
| `filtered_mV` | IIR 後的電壓；預設與 mV 相同 |
| `status=1`、`valid=BF` | EVB 本輪資料有效 |
| `sat`／`over` | 滿刻度／超過 1800 mV 的通道 bit mask |

浮接輸入的數值會漂動。若出現 `status=3、valid=00、BG=4095`，先確認 VREF／VDD 接線；此時顯示的 VDD 可能是上一次有效值。暫存器診斷欄位見[操作指南](docs/PROJECT_GUIDE.md#band-gap-無效時的診斷)。

### 轉換時間與 LOG 間隔

依 [TRM Rev 2.02 §6.13.4，p.552](https://www.nuvoton.com/export/resource-files/TRM_ML51_ML54_ML56_Series_EN_Rev2.02.pdf#page=552)，目前 `ADCAQT=0`：

```text
Fsample = 24 MHz / 32 = 750 kHz
Tconvert = (4 × ADCAQT + 10) / Fsample + 2 µs = 15.333 µs
```

| 範圍 | 轉換次數 | 純 ADC 時間 |
| --- | --- | --- |
| 單次 conversion | 1 | 15.333 µs |
| 一路 channel／一批 band-gap | 6 | 92 µs |
| EVB，7 路＋band-gap | 48 | 736 µs |
| Custom，8 路＋band-gap | 54 | 828 µs |

初次啟用或錯誤恢復另等 2 個 nominal ms。表中未含通道切換、DMA／ISR、換算及主迴圈時間。

LOG 最長為摘要 78 字元＋7 路各 47 字元＝407 字元，包含 CRLF。以 115200、8N1 計算：

```text
T_UART = 407 × 10 / 115200 = 35.330 ms
T_ADC + T_UART + CPU 預留 = 0.736 + 35.330 + 10 = 46.066 ms
```

- `DEMO_ADC_LOG_INTERVAL_MS` 預設 100 ms，編譯設定下限為 50 ms；以每筆開始時間計算，延遲後不補印。
- 10 ms CPU 預留為估算。實際 UART reload 約 115384.6 baud，字元空隙、其他 LOG 與中斷負載另計，最小可用間隔需依實板負載量測。
- ADC acquisition clock 為 750 kHz，設定上限為 1 MHz；增加取樣筆數或 acquisition time 後，需重新計算整輪耗時。

## ML51PC EVB ADC VDD

ML51PC EVB 將 VREF 接 VDD，再分別將 P2.0～P2.5、P3.2 接 VDD。以下節錄自 `20261209_153406.log`，各列為不同時間的有效 frame（`status=1、valid=BF`）。

| 輸入腳位 | ADC 通道 | raw | mV | filtered_mV |
| --- | --- | --- | --- | --- |
| P2.0 | CH5 | 4095 | 3075 | 3075 |
| P2.1 | CH4 | 4095 | 3075 | 3075 |
| P2.2 | CH3 | 4095 | 3075 | 3075 |
| P2.3 | CH2 | 4095 | 3075 | 3075 |
| P2.4 | CH1 | 4095 | 3075 | 3075 |
| P2.5 | CH0 | 4095 | 3075 | 3075 |
| P3.2 | CH7 | 4095 | 3075 | 3075 |

- 輸入與 VREF 同接 VDD 時，ADC 達到 `4095` 滿刻度，換算 mV 等於 band-gap 推算的 VDD。這是滿刻度測試，電壓精度需另以 GND 與已知電壓比對。
- CH5 節錄的 `sat=3E、over=3F`，其他通道也有升高；這份擷取未能單獨確認 CH5 的通道隔離。無效參考電壓區段未列入表內。

## 程式檔案

應用程式位於 `SampleCode/Template/Project/`。

| 檔案 | 用途 |
| --- | --- |
| `main.c` | 初始化、Timer0、UART 指令與 LOG |
| `i2c0_slave.c/.h` | I2C0 Slave、echo buffer、watchdog |
| `i2c1_master.c/.h` | I2C1 Master 傳輸與 bus recovery |
| `I2C_master_driver.c/.h`、`i2c_master_demo.c/.h` | 封包 API 與四組按鍵範例 |
| `i2c_log.c/.h` | TX／RX HEX 格式與 LOG 佇列 |
| `adc_monitor.c/.h`、`adc_math.c/.h` | ADC DMA、通道排程、換算與濾波 |
| `i2c_demo_config.h` | 腳位說明、模式、速率與 timeout |

BSP 與 startup 保留於 `Library/`。
