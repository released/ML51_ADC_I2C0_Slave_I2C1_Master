# ML51 ADC DMA / I2C0 Slave / I2C1 Master

[繁體中文](README.md) | [English](README.en.md)

ML51EC0AE example using two I2C controllers and ADC DMA.

- I2C0 is a Slave that receives writes from an external Master and returns the data as an echo.
- I2C1 is a Master with asynchronous read/write APIs and four UART key examples.
- ADC scans the inputs, calculates VDD from factory band-gap calibration, then converts the readings to millivolts.

[Guide](docs/PROJECT_GUIDE.md) · [HTML](docs/PROJECT_GUIDE.html) · [PDF](docs/PROJECT_GUIDE.pdf) (Traditional Chinese)

## Development environment

| Item | Setting |
| --- | --- |
| MCU | ML51EC0AE, TSSOP28 |
| Test board | ML51PC EVB |
| IDE/compiler | Keil uVision/C51, LARGE memory model |
| System clock | 24 MHz HIRC |
| UART0 | 115200, 8N1 |

## Wiring

**Connect VREF to MCU VDD when using ADC on the ML51PC EVB.**

Pin numbers below are for the ML51EC0AE TSSOP28 package. The [pin assignment](SampleCode/Template/Project/ML51EC0AE_pin_assignment.jpg) is included with the project.

| Function | Port | Pin | Setting |
| --- | --- | --- | --- |
| I2C0 SCL/SDA | P4.1/P4.0 | 27/28 | Slave, 7-bit address `0x50` |
| I2C1 SCL/SDA | P1.4/P1.5 | 1/2 | Master, 100 kHz |
| UART0 TXD/RXD | P3.1/P3.0 | 9/10 | LOG and key commands |
| ADC CH0 | P2.5 | 12 | Analog input |
| ADC CH1 | P2.4 | 13 | Analog input |
| ADC CH2 | P2.3 | 14 | Analog input |
| ADC CH3 | P2.2 | 15 | Analog input |
| ADC CH4 | P2.1 | 16 | Analog input |
| ADC CH5 | P2.0 | 17 | Analog input |
| ADC CH6 | P3.1 | 9 | Shared with UART TX; enabled in eight-channel mode |
| ADC CH7 | P3.2 | 8 | Analog input |
| VREF | VREF | 11 | Connected to MCU VDD; internal VREF output disabled |

- Test I2C0 and I2C1 separately. Connect SCL to SCL, SDA to SDA and share ground. SCL/SDA require external pull-ups.
- Pico uses 3.3 V logic. Direct connections use compatible 3.3 V power and pull-ups; a 5 V bus needs bidirectional level translation.
- Intended ADC inputs are 0..1.8 V. The ADC supply/reference operating range is 2.5..5.5 V.

## Keil project setup

1. Open `SampleCode/Template/Project/KEIL/Project_temp.uvproj`.
2. Select `ML51_ADC_I2C_Demo`, then **Project → Rebuild all target files**.
3. Outputs are `ML51_ADC_I2C_Demo.hex` and `ML51_ADC_I2C_Demo.bin` under `SampleCode/Template/Project/KEIL/Output/`.

The project's After Build setting runs `NULink/Hex2Bin.exe` to create the BIN.

Select the ADC mode with `DEMO_ADC8_ENABLE` in [i2c_demo_config.h](SampleCode/Template/Project/i2c_demo_config.h):

| DEFINE | Channels | UART/printf |
| --- | --- | --- |
| `0` (default, EVB) | CH0..5 and CH7, mask `BF` | Enabled; P3.1 reserved for UART TX |
| `1` (Custom) | CH0..7, mask `FF` | Compiled out |

Rebuild after changing the DEFINE. Both settings share one target and output filenames. Eight-channel mode retains the I2C APIs and has no UART key commands.

## UART commands

| Key | Function |
| --- | --- |
| `1`..`4` | Run the I2C1 Master examples below |
| `dHH` | Set the I2C1 7-bit device address, for example `d42`; range `08..77`, accepted while idle |
| `a`/`A` | Toggle ADC LOG; OFF at boot |
| `r` | I2C1 Master bus recovery; rejected during a transaction |
| `s` | Release I2C0 Slave, discard the unfinished transaction and wait for idle |
| `z`/`Z` | Software reset to APROM |
| `?` | Show the menu |

Each I2C1 key press runs one transaction. Busy input returns `IN_USE`, with no command queue or periodic resend. Reset is accepted while busy or entering an address. After restart, ADC LOG is OFF and the I2C1 address is `0x42`.

I2C TX/RX logs use HEX, eight bytes per row. Master TX is captured at submission; RX is printed after all bytes arrive. The transaction result appears separately. Example output:

```text
I2C1 TX submit addr7=0x42 bytes=13
5A 50 08 08 09 0A 0B 0C
0D 0E 00 A5 A5
```

## I2C0 Slave test

Connection: Pico Master → ML51 I2C0 Slave.

Set Pico to Master, 100 kHz, target 7-bit address `0x50`. Send raw bytes without a register or EEPROM address.

| Step | Pico operation | Data/length | ML51 response |
| --- | --- | --- | --- |
| 1 | Write | `11 22`, 2 bytes | Save received data |
| 2 | Read | 2 bytes | `11 22` |
| 3 | Write | `30 31 32 33 34 35 36 37 38 39 3A 3B 3C 3D 3E 3F`, 16 bytes | Replace echo data |
| 4 | Read | 16 bytes | `30..3F` |

- Before the first write, the default response is `A0..AF`.
- Each read starts at byte 0. Bytes beyond the saved response return `FF`.
- Writes support up to 32 bytes and commit at STOP or repeated START. Empty, overflowing or aborted writes keep the previous response.

### I2C0 test records

The following MCU UART records were captured on 2026-12-09, with Pico as Master and target address `0x50`.

| Pico operation | Write data | MCU UART result |
| --- | --- | --- |
| Write 2 bytes | `11 22` | RX 2 bytes, same data |
| Write 4 bytes | `55 66 77 88` | RX 4 bytes, same data |
| Write 9/read 9 bytes | `AA BB CC DD 11 22 33 44 55` | MCU RX and TX data match |
| Write 8/read 9 bytes | `11 22 33 44 55 66 77 88` | First 8 bytes match; byte 9 is `FF` |
| Write 16/read 16 bytes | `30..3F` | Both MCU RX and TX contain `30..3F` |

16-byte transfer excerpt, eight bytes per row:

```text
I2C0 RX complete addr7=0x50 bytes=16
30 31 32 33 34 35 36 37
38 39 3A 3B 3C 3D 3E 3F
I2C0 TX complete addr7=0x50 bytes=16
30 31 32 33 34 35 36 37
38 39 3A 3B 3C 3D 3E 3F
```

Sources: `20261209_164305.log`, `20261209_164334.log`.

## I2C1 Master test

Connection: ML51 I2C1 Master → Pico Slave.

Set Pico to Slave, 7-bit address `0x42`. Before a read test, load the complete response with Pico Slave Set TX. Prepare it again before the next read.

This test uses Pico I2C1 Slave, firmware `1.0.31`, with the following connections:

| Signal | ML51 | Pico |
| --- | --- | --- |
| SCL | P1.4, pin 1 | GP19 |
| SDA | P1.5, pin 2 | GP18 |
| UART RX | P3.0, pin 10 | GP16 TX |
| UART TX | P3.1, pin 9 | GP17 RX |

| Key | Operation | Payload |
| --- | --- | --- |
| `1` | Write reg `30` | 4 bytes: `11 22 33 counter` |
| `2` | Query reg `40`, read reg `41` | 4-byte payload; 8-byte complete frame |
| `3` | Write reg `50` | 8 bytes: `08 09 0A 0B 0C 0D 0E counter` |
| `4` | Query reg `60`, read reg `61` | 16-byte payload; 20-byte complete frame |

The two write commands have separate counters, starting at `00` and incrementing after each submission attempt. Reads use query write → STOP → one nominal 1 ms tick → START/read.

### Packet format

```text
Write TX: 5A reg|W len data... cs A5
Read TX : 5A reg|W 00 cs A5
Read RX : reg|R len data... cs A5
cs = sum(reg + len + data...) & FF
```

| Key | First TX | Pico Slave Set TX |
| --- | --- | --- |
| `1` | `5A 30 04 11 22 33 00 9A A5` | None |
| `2` | `5A 40 00 40 A5` | `41 04 00 01 02 03 4B A5` |
| `3` | `5A 50 08 08 09 0A 0B 0C 0D 0E 00 A5 A5` | None |
| `4` | `5A 60 00 60 A5` | `61 10 00 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D 0E 0F E9 A5` |

RX checks the register, length and tail. `I2C_MASTER_RX_CHECKSUM_ENABLE` defaults to `0`; set it to `1` to check RX checksum. TX always includes a checksum.

### I2C1 test records

All four commands have successful records below. The 41 successful MCU TX frames match the 41 Pico Monitor RX frames in order.

| Key | OK records | tx_ack | rx | status |
| --- | --- | --- | --- | --- |
| `1` | 7 | 9 | 0 | `0x28` |
| `2` | 10 | 5 | 8 | `0x58` |
| `3` | 9 | 13 | 0 | `0x28` |
| `4` | 15 | 5 | 20 | `0x58` |

`tx_ack` and `rx` count complete frame bytes, excluding the I2C address. The following MCU TX data also appears in Pico Monitor:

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

One actual MCU output from each read command:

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

- This capture uses `RX checksum verify=0`. The actual responses retain `4B` and `E9`; their payloads require `8C` and `44`. Update Pico's checksum too when enabling RX checksum verification.
- The first command `1` reported `TIMEOUT`, `tx_ack=0`. Later manual submissions succeeded, so the successful example starts with counter `01`.

Sources: MCU `20261209_164334.log`; Pico `pico_hid_log.log`, `pico_hid_log2.log`.

### I2C1 retest with another Pico Tool build

In a further MCU Master → Pico Slave capture on 2026-12-09, all 17 Pico Monitor RX frames match the corresponding MCU TX frames in content and order. All corresponding MCU results are `OK`.

| Key | Matched frames | Content |
| --- | --- | --- |
| `1` | 4 | 4-byte write, counter `00..03` |
| `3` | 9 | 8-byte write, counter `09..11` |
| `4` | 4 | Query write followed by a 20-byte response |

- This Pico capture contains no command `2`. Earlier transactions in the MCU file are excluded from these counts.
- RX checksum checking remains disabled. The first long response below contains checksum `E9`; its payload requires `5F`. All four long responses need their checksum updated with the payload.

```text
61 10 00 01 02 79 04 05
06 07 08 09 0A 0B 0C 0D
0E 0F E9 A5
```

Sources: MCU `mcu.log`; Pico `pico_hid_log3.log`, Pico firmware `1.0.31`.

### API

- [i2c1_master.h](SampleCode/Template/Project/i2c1_master.h): `I2C1_Master_Write()`, `I2C1_Master_Read()` and `I2C1_Master_WriteRead()`, 1..37 bytes per direction. WriteRead uses repeated START.
- [I2C_master_driver.h](SampleCode/Template/Project/I2C_master_driver.h): `I2C_Master_Transfer()` and packet write/read entry points, with 0..32-byte write payloads and 4..36-byte RX frames.
- Addresses are unshifted 7-bit values; packet write registers are even. Acceptance returns `BUSY`; poll `I2C_Master_Status()` for packet completion. Keep the RX XDATA buffer valid until completion.
- Call `I2C_Master_Service()` in the foreground and `I2C_Master_Tick1ms()` from Timer0 every nominal 1 ms. They include the raw driver's service/tick.

## I2C bus recovery

- Both buses can remain unattached. Boot and idle operation do not probe devices or start recovery from idle-low levels.
- I2C1 transfer timeout is 250 ticks; STOP timeout is 20 ticks. Timeout, bus/protocol error or `r` starts bounded recovery. Single-master mode generates at most nine clear clocks.
- If SCL stays low or clear fails, release the local controller and wait for the lines to recover. Arbitration loss suppresses GPIO clear.
- I2C0 Slave generates no clear clocks. Timeout or bus error discards the unfinished transaction, keeps the committed echo and re-enables after idle.
- Recovery does not resend data. After timeout/reset, a device may already have received part of a write; check its state before another operation.

Recovery states, timing settings and permanently held lines are described in the [guide](docs/PROJECT_GUIDE.md#bus-hang-recovery).

## ADC

ADC uses its own continuous-conversion DMA and interrupt 11. Each scan reads band-gap first, then the enabled input channels. General PDMA channels are not used for ADC.

Each channel takes six samples: discard the first two, remove the maximum and minimum of the remaining four, then average the middle two. `DEMO_ADC_IIR_SHIFT=0` is the default, with no IIR; `2` selects a 1/4 IIR.

```text
VDD_mV = round(factory_bandgap_code × 3072 / measured_bandgap_code)
input_mV = round(channel_code × VDD_mV / 4095)
```

BSP `READ_BANDGAP()` reads the factory calibration code. ADC scans continuously by default; `a` toggles its LOG. Polling UART output delays foreground scan processing.

UART excerpt (illustrative values, in mV):

```text
ADC seq=42 status=1 valid=BF BGcal=1536 BG=1536 VDD=3072mV sat=00 over=00
CH0.raw=1200,CH0.mV=900,CH0.filtered_mV=900
CH1.raw=2400,CH1.mV=1800,CH1.filtered_mV=1800
```

| Field | Meaning |
| --- | --- |
| `raw` | 12-bit ADC code after trimmed averaging |
| `mV` | Input voltage calculated with the current scan's VDD |
| `filtered_mV` | Voltage after IIR; equals mV by default |
| `status=1`, `valid=BF` | Valid EVB scan |
| `sat`/`over` | Channel bit masks for full scale/above 1800 mV |

Floating inputs produce changing readings. For `status=3, valid=00, BG=4095`, check VREF/VDD wiring first; displayed VDD may be the previous valid estimate. Register diagnostic fields are described in the [guide](docs/PROJECT_GUIDE.md#band-gap-無效時的診斷).

### Conversion time and LOG interval

From [TRM Rev 2.02 §6.13.4, p.552](https://www.nuvoton.com/export/resource-files/TRM_ML51_ML54_ML56_Series_EN_Rev2.02.pdf#page=552), with the current `ADCAQT=0`:

```text
Fsample = 24 MHz / 32 = 750 kHz
Tconvert = (4 × ADCAQT + 10) / Fsample + 2 µs = 15.333 µs
```

| Scope | Conversions | ADC hardware time |
| --- | --- | --- |
| One conversion | 1 | 15.333 µs |
| One channel/band-gap batch | 6 | 92 µs |
| EVB, seven channels + band-gap | 48 | 736 µs |
| Custom, eight channels + band-gap | 54 | 828 µs |

Initial enable or error recovery adds two nominal ms. Channel switching, DMA/ISR, calculations and foreground processing are outside these figures.

The maximum LOG is a 78-character header plus seven 47-character channel lines: 407 characters including CRLF. At 115200, 8N1:

```text
T_UART = 407 × 10 / 115200 = 35.330 ms
T_ADC + T_UART + CPU allowance = 0.736 + 35.330 + 10 = 46.066 ms
```

- `DEMO_ADC_LOG_INTERVAL_MS` defaults to 100 ms, with a compile-time minimum of 50 ms. It measures start-to-start intervals; delayed reports are not caught up.
- The 10 ms CPU allowance is an estimate. The current UART reload gives approximately 115384.6 baud. Character gaps, other logs and interrupts add load; measure the minimum usable interval on the board.
- ADC acquisition clock is 750 kHz, with a configuration limit of 1 MHz. Recalculate scan time after increasing sample count or acquisition time.

## ML51PC EVB ADC VDD

On the ML51PC EVB, VREF is connected to VDD, and P2.0..P2.5 and P3.2 are connected to VDD in turn. The excerpts below come from `20261209_153406.log`; each row is a valid frame from a different time (`status=1, valid=BF`).

| Input pin | ADC channel | raw | mV | filtered_mV |
| --- | --- | --- | --- | --- |
| P2.0 | CH5 | 4095 | 3075 | 3075 |
| P2.1 | CH4 | 4095 | 3075 | 3075 |
| P2.2 | CH3 | 4095 | 3075 | 3075 |
| P2.3 | CH2 | 4095 | 3075 | 3075 |
| P2.4 | CH1 | 4095 | 3075 | 3075 |
| P2.5 | CH0 | 4095 | 3075 | 3075 |
| P3.2 | CH7 | 4095 | 3075 | 3075 |

- With the input and VREF both connected to VDD, ADC reaches full scale at `4095`; calculated mV equals the band-gap-derived VDD. This is a full-scale test. Accuracy requires comparison against GND and known voltages.
- The CH5 excerpt has `sat=3E, over=3F`, with other channels elevated too. This capture does not establish CH5 channel isolation. Invalid-reference sections are excluded from the table.

## Source files

Application files are under `SampleCode/Template/Project/`.

| File | Purpose |
| --- | --- |
| `main.c` | Initialization, Timer0, UART commands and LOG |
| `i2c0_slave.c/.h` | I2C0 Slave, echo buffer and watchdog |
| `i2c1_master.c/.h` | I2C1 Master transfers and bus recovery |
| `I2C_master_driver.c/.h`, `i2c_master_demo.c/.h` | Packet API and four key examples |
| `i2c_log.c/.h` | TX/RX HEX formatting and LOG queues |
| `adc_monitor.c/.h`, `adc_math.c/.h` | ADC DMA, channel scheduling, conversion and filtering |
| `i2c_demo_config.h` | Pin notes, modes, speed and timeouts |

BSP and startup files remain under `Library/`.
