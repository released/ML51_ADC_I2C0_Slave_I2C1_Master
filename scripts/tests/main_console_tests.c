/* Actual main.c console/ADC formatter model; no UART or board timing emulation. */
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include "ML51.h"

volatile unsigned char EA, TR0, ET0, SFRS;
volatile unsigned char TA, CHPCON;
static unsigned char RI, SBUF, TF0, TH0, TL0, TMOD, CKCON, SCON, PCON;
static unsigned char T3CON, RH3, RL3, ES, TI, CKDIV;
#define MFP_P31_UART0_TXD ((void)0)
#define MFP_P30_UART0_RXD ((void)0)
#define MFP_P30_GPIO ((void)0)
#define P31_QUASI_MODE ((void)0)
#define P30_QUASI_MODE ((void)0)
#define P30_INPUT_MODE ((void)0)
#define FSYS_HIRC (0)
#define FsysSelect(value) ((void)(value))

static unsigned int checks;
static char captured[8192];
static unsigned int captured_size;
static unsigned char simulate_overrun;
static unsigned int master_ticks, slave_ticks, adc_ticks, snapshot_calls;
static unsigned char demo_busy, demo_address = 0x42;
static unsigned int demo_starts, address_changes;
static int Capture_Printf(const char *format, ...);
#define printf Capture_Printf
#define main Firmware_Main
#include "main.c"
#undef main
#undef printf

volatile ADC_MONITOR_SNAPSHOT_T g_AdcMonitor;

#define CHECK(condition) do { checks++; if (!(condition)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #condition); exit(1); } } while (0)

static int Capture_Printf(const char *format, ...)
{
    va_list args;
    int length;
    va_start(args, format);
    length = vsnprintf(captured + captured_size, sizeof(captured) - captured_size, format, args);
    va_end(args);
    CHECK(length >= 0 && (unsigned int)length < sizeof(captured) - captured_size);
    captured_size += (unsigned int)length;
    if (simulate_overrun != 0U && strncmp(format, "ADC seq=", 8) == 0)
    {
        unsigned int count;
        simulate_overrun = 0;
        for (count = 0; count <= DEMO_ADC_LOG_INTERVAL_MS; count++)
        {
            Timer0_ISR();
        }
    }
    return length;
}

void I2C_Master_Init(void) { }
void I2C_Master_Service(void) { }
void I2C_Master_Tick1ms(void) { master_ticks++; }
unsigned char I2C_Master_RequestRecovery(void) { return I2C1_RESULT_BUSY; }
void I2C0_Slave_Init(void) { }
void I2C0_Slave_Service(void) { }
void I2C0_Slave_Tick1ms(void) { slave_ticks++; }
void I2C0_Slave_RequestRecovery(void) { }
void ADC_Monitor_Init(void) { }
void ADC_Monitor_Service(void) { }
void ADC_Monitor_Tick1ms(void) { adc_ticks++; }
void ADC_Monitor_GetSnapshot(ADC_MONITOR_SNAPSHOT_T *snapshot)
{
    snapshot_calls++;
    *snapshot = g_AdcMonitor;
}
#if DEMO_UART_ENABLE
void I2C_Master_Demo_Init(void) { }
unsigned char I2C_Master_Demo_Active(void) { return demo_busy; }
unsigned char I2C_Master_Demo_Address(void) { return demo_address; }
unsigned char I2C_Master_Demo_SetAddress(unsigned char address)
{
    address_changes++;
    demo_address = address;
    return I2C1_RESULT_OK;
}
unsigned char I2C_Master_Demo_Start(unsigned char command)
{
    CHECK(command >= 1 && command <= 4);
    demo_starts++;
    return demo_busy ? I2C1_RESULT_IN_USE : I2C1_RESULT_BUSY;
}
unsigned char I2C_Master_Demo_Service(void) { return 0; }
const I2C_MASTER_DEMO_EVENT_T *I2C_Master_Demo_Event(void) { return 0; }
unsigned char I2C1_Master_RecoveryStatus(void) { return 0; }
unsigned char I2C1_Master_RecoveryCount(void) { return 0; }
unsigned char I2C1_Master_RecoveryPulses(void) { return 0; }
unsigned char I2C0_Slave_GetEvent(I2C0_SLAVE_EVENT_T *event) { (void)event; return 0; }
unsigned char I2C0_Slave_GetLog(I2C_LOG_RECORD_T *record) { (void)record; return 0; }
unsigned char I2C1_Master_GetLog(I2C_LOG_RECORD_T *record) { (void)record; return 0; }
unsigned char I2C0_Slave_GetLogDropped(void) { return 0; }
unsigned char I2C1_Master_GetLogDropped(void) { return 0; }
void I2C_Log_Print(unsigned char port, const I2C_LOG_RECORD_T *record) { (void)port; (void)record; }
void I2C_Log_PrintDropped(unsigned char port, unsigned char count) { (void)port; (void)count; }

static void clear_output(void)
{
    captured_size = 0;
    captured[0] = '\0';
}

static void key(unsigned char value)
{
    SBUF = value;
    RI = 1;
    UART0_Process();
    CHECK(RI == 0);
}

static void ticks(unsigned int count)
{
    unsigned int index;
    for (index = 0; index < count; index++)
    {
        Timer0_ISR();
    }
}

static void fill_frame(void)
{
    unsigned char index;
    memset((void *)&g_AdcMonitor, 0, sizeof(g_AdcMonitor));
    g_AdcMonitor.sequence = 65535;
    g_AdcMonitor.status = ADC_MONITOR_OK;
    g_AdcMonitor.enabled_mask = 0xBF;
    g_AdcMonitor.valid_mask = 0xBF;
    g_AdcMonitor.factory_bg = 4095;
    g_AdcMonitor.bandgap_raw = 4095;
    g_AdcMonitor.vdd_mv = 5500;
    g_AdcMonitor.saturated_mask = 0xBF;
    g_AdcMonitor.over_range_mask = 0xBF;
    for (index = 0; index < 8; index++)
    {
        g_AdcMonitor.raw[index] = 4095;
        g_AdcMonitor.millivolts[index] = 5500;
        g_AdcMonitor.filtered_mv[index] = 5500;
    }
}

int main(void)
{
    unsigned int index;
    fill_frame();
    EA = 1;
    CHECK(adc_log_enabled == 0);
    ADCExample_Process();
    ticks(2000);
    ADCExample_Process();
    CHECK(captured_size == 0 && snapshot_calls == 0);
    CHECK(master_ticks == 2000 && slave_ticks == 2000 && adc_ticks == 2000);
    key('a');
    CHECK(adc_log_enabled == 1 && address_changes == 0 && address_digits == 0);
    CHECK(strstr(captured, "ADC LOG ON interval=") != 0);
    clear_output();
    ADCExample_Process();
    CHECK(captured_size == 407);
    CHECK(strstr(captured, "ADC seq=65535 status=1 valid=BF BGcal=4095 BG=4095 VDD=5500mV sat=BF over=BF\r\n") == captured);
    CHECK(strstr(captured, "CH6.") == 0);
    CHECK(strstr(captured, "CH7.raw=4095,CH7.mV=5500,CH7.filtered_mV=5500\r\n") != 0);
    CHECK(strstr(captured, "CH0.raw=4095,CH0.mV=5500,CH0.filtered_mV=5500\r\n") != 0);
    CHECK(strstr(captured, " raw=") == 0 && strstr(captured, " mV=") == 0 && strstr(captured, " filtered_mV=") == 0);
    CHECK(adc_log_wait_ms == DEMO_ADC_LOG_INTERVAL_MS && EA == 1);
    for (index = 0; index < DEMO_ADC_LOG_INTERVAL_MS - 1; index++)
    {
        Timer0_ISR();
        g_AdcMonitor.status = (unsigned char)((index & 1) ? ADC_MONITOR_OK : ADC_MONITOR_TIMEOUT);
        ADCExample_Process();
        CHECK(captured_size == 407);
    }
    g_AdcMonitor.status = ADC_MONITOR_OK;
    Timer0_ISR();
    ADCExample_Process();
    CHECK(captured_size == 407); /* Same successful frame is not reprinted. */
    g_AdcMonitor.sequence = 0;
    ADCExample_Process();
    CHECK(captured_size > 407); /* Sequence rollover is a fresh frame. */
    ticks(DEMO_ADC_LOG_INTERVAL_MS);
    g_AdcMonitor.sequence = 1;
    g_AdcMonitor.raw[0] = 915;
    g_AdcMonitor.millivolts[0] = 688;
    g_AdcMonitor.filtered_mv[0] = 688;
    g_AdcMonitor.raw[1] = 1238;
    g_AdcMonitor.millivolts[1] = 928;
    g_AdcMonitor.filtered_mv[1] = 928;
    clear_output();
    ADCExample_Process();
    CHECK(strstr(captured, "CH0.raw=915,CH0.mV=688,CH0.filtered_mV=688\r\n") != 0);
    CHECK(strstr(captured, "CH1.raw=1238,CH1.mV=928,CH1.filtered_mV=928\r\n") != 0);
    CHECK(strstr(captured, "CH6.") == 0 && captured_size <= 407);
    ticks(DEMO_ADC_LOG_INTERVAL_MS);
    g_AdcMonitor.status = ADC_MONITOR_TIMEOUT;
    clear_output();
    ADCExample_Process();
    CHECK(strstr(captured, "status=4") != 0 && strstr(captured, "CH0.") == 0);
    CHECK(adc_log_wait_ms == DEMO_ADC_LOG_INTERVAL_MS);
    ticks(DEMO_ADC_LOG_INTERVAL_MS);
    g_AdcMonitor.status = ADC_MONITOR_REFERENCE_INVALID;
    g_AdcMonitor.bandgap_diag.valid = 1;
    g_AdcMonitor.bandgap_diag.register_raw = 4095;
    g_AdcMonitor.bandgap_diag.dma_last = 4095;
    g_AdcMonitor.bandgap_diag.dma_base = 0x2CB;
    g_AdcMonitor.bandgap_diag.con0 = 0x88;
    g_AdcMonitor.bandgap_diag.con1 = 0x11;
    g_AdcMonitor.bandgap_diag.adc_status = 0x51;
    clear_output();
    ADCExample_Process();
    CHECK(strstr(captured, "ADC BG diag reg=4095 dma_last=4095 agree=1 base=2CB C0=88 C1=11 C2=00 SR=51 VRF=00\r\n") != 0);
    CHECK(strstr(captured, "CH0.") == 0 && captured_size <= 407);
    ticks(DEMO_ADC_LOG_INTERVAL_MS);
    g_AdcMonitor.bandgap_diag.register_raw = 1017;
    clear_output();
    ADCExample_Process();
    CHECK(strstr(captured, "reg=1017 dma_last=4095 agree=0") != 0 && captured_size <= 407);
    g_AdcMonitor.bandgap_diag.valid = 0;
    ticks(DEMO_ADC_LOG_INTERVAL_MS);
    fill_frame();
    clear_output();
    simulate_overrun = 1;
    ADCExample_Process();
    CHECK(captured_size == 407 && adc_log_wait_ms == DEMO_ADC_LOG_INTERVAL_MS);
    ADCExample_Process();
    CHECK(captured_size == 407); /* No immediate catch-up after an overrun. */
    EA = 0;
    key('A');
    CHECK(EA == 0 && adc_log_enabled == 0 && adc_log_wait_ms == 0);
    clear_output();
    ticks(2000);
    ADCExample_Process();
    CHECK(captured_size == 0);
    demo_busy = 1;
    key('a');
    CHECK(adc_log_enabled == 1 && EA == 0); /* Toggle is independent of master busy. */
    key('a');
    clear_output();
    key('d');
    CHECK(address_digits == 0 && strstr(captured, "busy") != 0);
    demo_busy = 0;
    key('D'); key('4'); key('2');
    CHECK(demo_address == 0x42 && address_changes == 1 && adc_log_enabled == 0);
    key('d'); key('0'); key('7');
    CHECK(address_changes == 1);
    key('d'); key('x');
    CHECK(address_digits == 0);
    key('1'); key('2'); key('3'); key('4');
    CHECK(demo_starts == 4);
    ticks(2000);
    CHECK(demo_starts == 4);
    clear_output();
    PrintMenu();
    CHECK(strstr(captured, "P4.1(pin27)") != 0 && strstr(captured, "P4.0(pin28)") != 0);
    CHECK(strstr(captured, "TXD=P3.1(pin9) RXD=P3.0(pin10)") != 0);
    CHECK(strstr(captured, "ADC_CH0=P2.5(pin12)") != 0 && strstr(captured, "CH7=P3.2(pin8)") != 0);
    CHECK(strstr(captured, "z/Z: MCU software reset to APROM") != 0);
    clear_output();
    EA = 1;
    SFRS = 2;
    CHPCON = 0x43;
    key('z');
    CHECK(CHPCON == 0xC1 && EA == 0 && SFRS == 0 && TA == 0x55);
    CHECK(captured_size == 0 && demo_starts == 4);
    /* Hardware reset is not executed by this host model; test the request only. */
    demo_busy = 1;
    address_digits = 1;
    EA = 1;
    SFRS = 1;
    CHPCON = 0x02;
    key('Z');
    CHECK(CHPCON == 0x80 && EA == 0 && SFRS == 0);
    CHECK(captured_size == 0 && demo_starts == 4 && address_changes == 1);
    CHPCON = 0;
    RI = 0;
    UART0_Process();
    CHECK(CHPCON == 0); /* No received key means no reset request. */
    puts("PASS z/Z reset request overrides busy/address parser; APROM/TA/EA state, no UART wait or replay");
    printf("PASS actual main console ADC toggle, pacing, overrun, 407-char formatter and d42: %u checks; interval=%u nominal ms\n", checks, (unsigned int)DEMO_ADC_LOG_INTERVAL_MS);
    return 0;
}
#else
int main(void)
{
    SYS_Init();
    Timer0_Init();
    Timer0_ISR();
    CHECK(captured_size == 0 && master_ticks == 1 && slave_ticks == 1 && adc_ticks == 1);
    CHECK(ES == 0 && SCON == 0);
    printf("PASS actual main ADC8 path has no console/LOG; tick services retained\n");
    return 0;
}
#endif
