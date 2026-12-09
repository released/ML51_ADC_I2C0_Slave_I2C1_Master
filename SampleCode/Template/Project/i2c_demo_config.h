#ifndef APP_I2C_DEMO_CONFIG_H
#define APP_I2C_DEMO_CONFIG_H

/*_____ I N C L U D E S ____________________________________________________*/

/*_____ D E C L A R A T I O N S ____________________________________________*/

/*_____ D E F I N I T I O N S ______________________________________________*/
/* ML51EC0AE TSSOP28 board pin map (port / signal / package pin):
 * I2C0 slave: P4.1 / I2C0_SCL / 27; P4.0 / I2C0_SDA / 28.
 * I2C1 master: P1.4 / I2C1_SCL / 1; P1.5 / I2C1_SDA / 2.
 * UART0 log/console: P3.1 / UART0_TXD / 9; P3.0 / UART0_RXD / 10.
 * ADC: P2.5 / ADC_CH0 / 12; P2.4 / ADC_CH1 / 13;
 *      P2.3 / ADC_CH2 / 14; P2.2 / ADC_CH3 / 15;
 *      P2.1 / ADC_CH4 / 16; P2.0 / ADC_CH5 / 17;
 *      P3.1 / ADC_CH6 / 9 (Custom only); P3.2 / ADC_CH7 / 8.
 * VREF / 11 is wired directly to MCU VDD. CH6 shares UART0 TXD.
 */
/* 0: EVB, CH6 remains UART0 TX. 1: all eight ADC inputs, no UART or logs. */
#ifndef DEMO_ADC8_ENABLE
#define DEMO_ADC8_ENABLE                 (0)
#endif
#if (DEMO_ADC8_ENABLE != 0) && (DEMO_ADC8_ENABLE != 1)
#error DEMO_ADC8_ENABLE must be 0 or 1
#endif
#if DEMO_ADC8_ENABLE
#define DEMO_UART_ENABLE                 (0)
#define DEMO_ADC_CHANNEL_MASK            (0xFFU)
#else
#define DEMO_UART_ENABLE                 (1)
#define DEMO_ADC_CHANNEL_MASK            (0xBFU)
#endif

/* 0 schedules the next complete scan as soon as foreground processing permits. */
#define DEMO_ADC_FRAME_MS                (0U)
#define DEMO_ADC_POWERUP_MS              (2U)
#define DEMO_ADC_TIMEOUT_MS              (20U)
#define DEMO_ADC_SAMPLE_DIVIDER          (5U)
#define DEMO_ADC_ACQUISITION             (0U)
#define DEMO_ADC_DISCARD_SAMPLES         (2U)
#define DEMO_ADC_AVERAGE_SAMPLES         (4U)
/* TRM Rev2.02 section6.13.4, ADC Conversion Timing (p552):
 * Fsample=24MHz/2^5=750kHz; Tconvert=(4*AQT+10)/Fsample+1/500kHz.
 * AQT=0 gives15.333us/conversion. Each channel takes6 conversions:
 * discard2, retain4, remove min/max, average2 =>92us/channel in ADC hardware.
 * Each scan includes one band-gap batch: EVB (7+1)*92=736us;
 * Custom (8+1)*92=828us. Initial power-up/recovery adds2 nominal ms once.
 * Estimates exclude channel switching, DMA/ISR, decoding, math/filtering,
 * foreground/interrupt delays and UART. They are not measured frame periods.
 */
#define DEMO_ADC_BURST_SAMPLES           (DEMO_ADC_DISCARD_SAMPLES + DEMO_ADC_AVERAGE_SAMPLES)
#define DEMO_ADC_DMA_BYTES               (DEMO_ADC_BURST_SAMPLES + DEMO_ADC_BURST_SAMPLES / 2U)
#define DEMO_ADC_EXPECTED_MAX_MV         (1800U)
#define DEMO_ADC_CAL_REFERENCE_MV        (3072UL)
#define DEMO_ADC_FULL_SCALE              (4095U)
#define DEMO_ADC_MIN_VDD_MV              (2500UL)
#define DEMO_ADC_MAX_VDD_MV              (5500UL)
#define DEMO_ADC_MAX_SAMPLE_CLOCK_HZ     (1000000UL)
/* EVB full valid log: <=407 characters including CRLF, 8N1 at115200.
 * Comma-separated CHn.raw,CHn.mV,CHn.filtered_mV: <=47 chars including CRLF.
 * Wire time=407*10/115200=35.330ms; ADC-only frame estimate=0.736ms.
 * With an assumed10ms CPU/loop allowance, total=46.066ms; rounded floor50ms.
 * This allowance is not a measured C51 WCET. Default100ms leaves more margin.
 * Interval is start-to-start; overruns skip catch-up. ADC acquisition stays on.
 */
#ifndef DEMO_ADC_LOG_INTERVAL_MS
#define DEMO_ADC_LOG_INTERVAL_MS         (100U)
#endif
#define DEMO_ADC_LOG_MIN_INTERVAL_MS     (50U)
#if (DEMO_ADC_LOG_INTERVAL_MS < DEMO_ADC_LOG_MIN_INTERVAL_MS) || (DEMO_ADC_LOG_INTERVAL_MS > 65535UL)
#error ADC log interval must be in 50..65535 nominal ms; validate actual board load
#endif
#ifndef DEMO_ADC_IIR_SHIFT
#define DEMO_ADC_IIR_SHIFT               (0)
#endif
#if (DEMO_ADC_IIR_SHIFT < 0) || (DEMO_ADC_IIR_SHIFT > 4)
#error DEMO_ADC_IIR_SHIFT must be in 0..4; 0 bypasses the IIR
#endif
#if (DEMO_ADC_FRAME_MS < 0) || (DEMO_ADC_FRAME_MS > 255)
#error DEMO_ADC_FRAME_MS must be in 0..255; 0 enables continuous scanning
#endif
#if (DEMO_ADC_BURST_SAMPLES % 2) != 0
#error ADC DMA bursts must contain an even number of samples
#endif
#if (DEMO_ADC_AVERAGE_SAMPLES < 3) || (DEMO_ADC_AVERAGE_SAMPLES > 16)
#error ADC trimmed mean requires 3..16 retained samples for a 16-bit sum
#endif
#if (DEMO_ADC_SAMPLE_DIVIDER > 7) || (DEMO_ADC_ACQUISITION > 7)
#error ADC divider and acquisition fields are three bits
#endif
#if (DEMO_ADC_POWERUP_MS < 2) || (DEMO_ADC_POWERUP_MS > 255) || (DEMO_ADC_TIMEOUT_MS < 1) || (DEMO_ADC_TIMEOUT_MS > 255)
#error ADC power-up requires at least two ticks; timeout must fit a nonzero byte
#endif

#define DEMO_SYSCLK_HZ                  (24000000UL)
#if (DEMO_SYSCLK_HZ / (1UL << DEMO_ADC_SAMPLE_DIVIDER)) > DEMO_ADC_MAX_SAMPLE_CLOCK_HZ
#error ADC acquisition clock exceeds the conservative 1 MHz limit
#endif
#define DEMO_I2C1_CLOCK_HZ               (100000UL)
#define DEMO_I2C0_ADDRESS_7BIT           (0x50U)
#define DEMO_PICO_ADDRESS_7BIT           (0x42U)
#define DEMO_I2C_MAX_LENGTH              (32U)
/* I2C1 accommodates a 32-byte payload plus five framing bytes. */
#define DEMO_I2C1_MAX_LENGTH             (37U)
#define DEMO_I2C_LOG_DEPTH               (4U)
#if (DEMO_I2C_LOG_DEPTH < 1) || (DEMO_I2C_LOG_DEPTH > 8) || ((DEMO_I2C_LOG_DEPTH & (DEMO_I2C_LOG_DEPTH - 1)) != 0)
#error I2C log depth must be a power of two in 1..8
#endif
#ifndef DEMO_I2C1_SINGLE_MASTER
#define DEMO_I2C1_SINGLE_MASTER           (1)
#endif
#define DEMO_I2C0_PROGRESS_TIMEOUT_MS     (250U)
/* No idle presence probe or idle-low recovery: buses may be unattached.
 * Recover only an initiated transfer fault or an explicit recovery request.
 */
#define DEMO_I2C_RECOVERY_LIMIT_MS        (100U)
#define DEMO_I2C_RECOVERY_EDGE_MS         (2U)
#define DEMO_I2C_RECOVERY_IDLE_MS         (2U)
#if (DEMO_I2C1_SINGLE_MASTER != 0) && (DEMO_I2C1_SINGLE_MASTER != 1)
#error DEMO_I2C1_SINGLE_MASTER must be 0 or 1
#endif
#if (DEMO_I2C0_PROGRESS_TIMEOUT_MS < 1) || (DEMO_I2C0_PROGRESS_TIMEOUT_MS > 255)
#error I2C0 watchdog interval must fit a nonzero byte
#endif
#if (DEMO_I2C_RECOVERY_LIMIT_MS < 1) || (DEMO_I2C_RECOVERY_LIMIT_MS > 255) || (DEMO_I2C_RECOVERY_EDGE_MS < 2) || (DEMO_I2C_RECOVERY_EDGE_MS > 255) || (DEMO_I2C_RECOVERY_IDLE_MS < 2) || (DEMO_I2C_RECOVERY_IDLE_MS > 255)
#error I2C recovery intervals must fit a byte; edge and idle waits need two ticks
#endif
#define DEMO_SHORT_LENGTH                (2U)
#define DEMO_LONG_LENGTH                 (16U)
#define DEMO_TRANSFER_TIMEOUT_MS         (250U)
#define DEMO_STOP_TIMEOUT_MS             (20U)

/*_____ M A C R O S ________________________________________________________*/

/*_____ F U N C T I O N S __________________________________________________*/

#endif
