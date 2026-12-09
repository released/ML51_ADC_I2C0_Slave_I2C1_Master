/*_____ I N C L U D E S ____________________________________________________*/
#include "ML51.h"
#include "i2c_demo_config.h"
#include "i2c0_slave.h"
#include "I2C_master_driver.h"
#include "i2c_master_demo.h"
#include "adc_monitor.h"
#include "i2c_log.h"

/*_____ D E C L A R A T I O N S ____________________________________________*/
#if DEMO_UART_ENABLE
static I2C0_SLAVE_EVENT_T xdata slave_event;
static ADC_MONITOR_SNAPSHOT_T xdata adc_snapshot;
static I2C_LOG_RECORD_T xdata log_record;
static unsigned char address_digits;
static unsigned char address_value;
static unsigned char adc_log_enabled;
static volatile unsigned short adc_log_wait_ms;
static unsigned char adc_log_have_sequence;
static unsigned short adc_log_sequence;
#endif

/*_____ D E F I N I T I O N S ______________________________________________*/
#define TIMER0_RELOAD                   (65536UL - DEMO_SYSCLK_HZ / 12UL / 1000UL)

/*_____ M A C R O S ________________________________________________________*/

/*_____ F U N C T I O N S __________________________________________________*/
#if DEMO_UART_ENABLE
static void I2CLog_Process(void)
{
    unsigned char dropped;

    if (I2C1_Master_GetLog(&log_record) != 0U)
    {
        I2C_Log_Print(1, &log_record);
    }
    if (I2C0_Slave_GetLog(&log_record) != 0U)
    {
        I2C_Log_Print(0, &log_record);
    }
    dropped = I2C1_Master_GetLogDropped();
    I2C_Log_PrintDropped(1, dropped);
    dropped = I2C0_Slave_GetLogDropped();
    I2C_Log_PrintDropped(0, dropped);
}

static void PrintResult(unsigned char completion)
{
    switch (completion)
    {
        case I2C1_RESULT_OK:               printf("OK"); break;
        case I2C1_RESULT_ADDRESS_NACK:     printf("ADDRESS_NACK"); break;
        case I2C1_RESULT_DATA_NACK:        printf("DATA_NACK (partial write possible)"); break;
        case I2C1_RESULT_ARBITRATION_LOST: printf("ARBITRATION_LOST (outcome unknown)"); break;
        case I2C1_RESULT_BUS_ERROR:        printf("BUS_ERROR (outcome unknown)"); break;
        case I2C1_RESULT_TIMEOUT:          printf("TIMEOUT (outcome unknown)"); break;
        case I2C1_RESULT_STOP_TIMEOUT:     printf("STOP_TIMEOUT (outcome unknown)"); break;
        case I2C1_RESULT_IRQ_DISABLED:     printf("IRQ_OR_TICK_DISABLED"); break;
        case I2C1_RESULT_BUS_NOT_IDLE:     printf("BUS_NOT_IDLE"); break;
        case I2C1_RESULT_IN_USE:           printf("IN_USE"); break;
        case I2C1_RESULT_INVALID:          printf("INVALID"); break;
        case I2C_MASTER_RESULT_FRAME_ERROR: printf("FRAME_ERROR"); break;
        case I2C_MASTER_RESULT_CHECKSUM_ERROR: printf("CHECKSUM_ERROR"); break;
        default:                          printf("PROTOCOL_ERROR (outcome unknown)"); break;
    }
}

static void PrintMenu(void)
{
    printf("\r\nML51EC0AE I2C interrupt demo\r\n");
    printf("I2C0 SLAVE: SCL=P4.1(pin27) SDA=P4.0(pin28) addr7=0x50 raw echo, max32\r\n");
    printf("I2C1 MASTER: SCL=P1.4(pin1) SDA=P1.5(pin2) 100kHz addr7=0x%02X\r\n",
        (unsigned int)I2C_Master_Demo_Address());
    printf("1: once write reg30, payload4 11 22 33 counter\r\n");
    printf("2: once query reg40, read reg41 payload4\r\n");
    printf("3: once write reg50, payload8 08..0E counter\r\n");
    printf("4: once query reg60, read reg61 payload16\r\n");
    printf("Packet TX: 5A reg len data cs A5; RX: reg|1 len data cs A5\r\n");
    printf("RX checksum verify=%u; read uses STOP + 1 tick + START\r\n",
        (unsigned int)I2C_MASTER_RX_CHECKSUM_ENABLE);
    printf("d42: addr7 (08..77) while idle; r: master recovery; s: slave release; ?: help\r\n");
    printf("a: toggle ADC LOG (boot OFF), interval=%ums, now=%s\r\n",
        (unsigned int)DEMO_ADC_LOG_INTERVAL_MS, adc_log_enabled ? "ON" : "OFF");
    printf("z/Z: MCU software reset to APROM\r\n");
    printf("I2C idle: no presence probe or idle-low recovery; connect before a command.\r\n");
    printf("I2C keys1..4: one transaction; busy commands rejected, never queued or replayed.\r\n");
    printf("I2C TX/RX HEX: eight bytes per row; RX data only after all bytes arrive.\r\n");
    printf("UART0 LOG/console: TXD=P3.1(pin9) RXD=P3.0(pin10), 115200 8N1\r\n");
    printf("ADC_CH0=P2.5(pin12) CH1=P2.4(pin13) CH2=P2.3(pin14)\r\n");
    printf("ADC_CH3=P2.2(pin15) CH4=P2.1(pin16) CH5=P2.0(pin17)\r\n");
    printf("ADC_CH6=P3.1(pin9, Custom only) CH7=P3.2(pin8); VREF=VDD(pin11)\r\n");
    printf("ADC DMA continuous; LOG does not change acquisition.\r\n");
}

static void MasterExample_Process(void)
{
    const I2C_MASTER_DEMO_EVENT_T xdata *event;

    if (I2C_Master_Demo_Service() == 0U)
    {
        return;
    }
    event = I2C_Master_Demo_Event();
    printf("I2C1 packet cmd=%u addr7=0x%02X ", (unsigned int)event->command,
        (unsigned int)event->address);
    PrintResult(event->result);
    printf(" status=0x%02X tx_ack=%u rx=%u\r\n",
        (unsigned int)event->hw_status, (unsigned int)event->tx_ack,
        (unsigned int)event->rx_count);
    if (event->result != I2C1_RESULT_OK)
    {
        printf("Inspect the slave before submitting a new transaction.\r\n");
    }
}

static unsigned char HexDigit(unsigned char value)
{
    if ((value >= '0') && (value <= '9'))
    {
        return (unsigned char)(value - '0');
    }
    if ((value >= 'A') && (value <= 'F'))
    {
        return (unsigned char)(value - 'A' + 10U);
    }
    if ((value >= 'a') && (value <= 'f'))
    {
        return (unsigned char)(value - 'a' + 10U);
    }
    return 0xFF;
}

static void MCU_ResetToAPROM(void)
{
    /* TRM: software reset preserves BS, so select this application's APROM.
     * Do not wait for UART output, I2C completion or a timeout tick here.
     * The SWRST write is the final instruction executed before hardware reset.
     */
    EA = 0;
    SFRS = 0;
    TA = 0xAA;
    TA = 0x55;
    CHPCON &= 0xFD;
    TA = 0xAA;
    TA = 0x55;
    CHPCON |= 0x80;
}

static void UART0_Process(void)
{
    unsigned char command;
    unsigned char digit;

    if (RI == 0)
    {
        return;
    }
    command = SBUF;
    RI = 0;
    /* Reset remains available while busy or entering a partial address. */
    if ((command == 'z') || (command == 'Z'))
    {
        MCU_ResetToAPROM();
        return;
    }
    if (address_digits != 0U)
    {
        digit = HexDigit(command);
        if (digit == 0xFFU)
        {
            address_digits = 0;
            printf("Address canceled; use d42 (two hex digits).\r\n");
            return;
        }
        address_value = (unsigned char)((address_value << 4) | digit);
        address_digits--;
        if (address_digits == 0U)
        {
            if ((address_value >= 0x08U) && (address_value <= 0x77U))
            {
                if (I2C_Master_Demo_SetAddress(address_value) == I2C1_RESULT_OK)
                {
                    printf("I2C1 addr7=0x%02X\r\n", (unsigned int)I2C_Master_Demo_Address());
                }
            }
            else
            {
                printf("Address rejected: allowed 08..77.\r\n");
            }
        }
        return;
    }
    if ((command >= '1') && (command <= '4'))
    {
        digit = I2C_Master_Demo_Start((unsigned char)(command - '0'));
        if (digit != I2C1_RESULT_BUSY)
        {
            printf("I2C1 command rejected: ");
            PrintResult(digit);
            printf("\r\n");
        }
    }
    else if ((command == 'r') || (command == 'R'))
    {
        digit = I2C_Master_RequestRecovery();
        printf("I2C1 recovery request=%u bus=%u\r\n", (unsigned int)digit,
            (unsigned int)I2C1_Master_RecoveryStatus());
    }
    else if ((command == 's') || (command == 'S'))
    {
        I2C0_Slave_RequestRecovery();
        printf("I2C0 released; incomplete transfer discarded, waiting for idle.\r\n");
    }
    else if ((command == 'a') || (command == 'A'))
    {
        adc_log_enabled = (unsigned char)(adc_log_enabled == 0U);
        /* Timer0 shares a 16-bit countdown; preserve the caller's IRQ state. */
        digit = EA;
        EA = 0;
        adc_log_wait_ms = 0;
        EA = digit;
        adc_log_have_sequence = 0;
        if (adc_log_enabled != 0U)
        {
            printf("ADC LOG ON interval=%ums\r\n", (unsigned int)DEMO_ADC_LOG_INTERVAL_MS);
        }
        else
        {
            printf("ADC LOG OFF\r\n");
        }
    }
    else if ((command == 'd') || (command == 'D'))
    {
        if (I2C_Master_Demo_Active() == 0U)
        {
            address_value = 0;
            address_digits = 2;
        }
        else
        {
            printf("I2C1 busy; address unchanged.\r\n");
        }
    }
    else if ((command == '?') || (command == 'h') || (command == 'H'))
    {
        if (I2C_Master_Demo_Active() == 0U)
        {
            PrintMenu();
        }
    }
}

static void SlaveExample_Process(void)
{
    if (I2C0_Slave_GetEvent(&slave_event) == 0U)
    {
        return;
    }
    printf("I2C0 events=0x%02X status=0x%02X echo_len=%u last_read=%u\r\n",
        (unsigned int)slave_event.events, (unsigned int)slave_event.last_status,
        (unsigned int)slave_event.response_length, (unsigned int)slave_event.read_count);
    if ((slave_event.events & (I2C0_EVENT_RECOVERY | I2C0_EVENT_TIMEOUT)) != 0U)
    {
        printf("I2C0 bus=%u recovery=%u timeouts=%u\r\n",
            (unsigned int)slave_event.recovery_status,
            (unsigned int)slave_event.recovery_count, (unsigned int)slave_event.timeout_count);
    }
    if ((slave_event.events & I2C0_EVENT_OVERFLOW) != 0U)
    {
        printf("I2C0 write overflow: previous response retained.\r\n");
    }
}

static void BusRecovery_Process(void)
{
    static unsigned char last_state;
    static unsigned char last_count;
    unsigned char state;
    unsigned char count;

    state = I2C1_Master_RecoveryStatus();
    count = I2C1_Master_RecoveryCount();
    if ((state != last_state) || (count != last_count))
    {
        printf("I2C1 bus=%u recovery=%u clear_clocks=%u\r\n", (unsigned int)state,
            (unsigned int)count, (unsigned int)I2C1_Master_RecoveryPulses());
        last_state = state;
        last_count = count;
    }
}

static void ADCExample_Process(void)
{
    unsigned char index;
    unsigned char saved_ea;

    if (adc_log_enabled == 0U)
    {
        return;
    }
    saved_ea = EA;
    EA = 0;
    if (adc_log_wait_ms != 0U)
    {
        EA = saved_ea;
        return;
    }
    EA = saved_ea;
    ADC_Monitor_GetSnapshot(&adc_snapshot);
    if ((adc_snapshot.status == ADC_MONITOR_OK) &&
        (adc_log_have_sequence != 0U) && (adc_snapshot.sequence == adc_log_sequence))
    {
        return;
    }
    saved_ea = EA;
    EA = 0;
    adc_log_wait_ms = DEMO_ADC_LOG_INTERVAL_MS;
    EA = saved_ea;
    adc_log_sequence = adc_snapshot.sequence;
    adc_log_have_sequence = (unsigned char)(adc_snapshot.status == ADC_MONITOR_OK);
    /* <=407 chars for 7 valid channels: 35.330ms wire time at115200 8N1.
     * ADC+printf/loop/IRQ time is not a measured total. See config budget.
     * Polling UART delays foreground; ADCF holds a completed DMA burst.
     */
    printf("ADC seq=%u status=%u valid=%02X BGcal=%u BG=%u VDD=%umV sat=%02X over=%02X\r\n",
        adc_snapshot.sequence, (unsigned int)adc_snapshot.status,
        (unsigned int)adc_snapshot.valid_mask, adc_snapshot.factory_bg,
        adc_snapshot.bandgap_raw, adc_snapshot.vdd_mv,
        (unsigned int)adc_snapshot.saturated_mask,
        (unsigned int)adc_snapshot.over_range_mask);
    if (adc_snapshot.status == ADC_MONITOR_OK)
    {
        for (index = 0; index < 8U; index++)
        {
            if ((adc_snapshot.valid_mask & (1U << index)) != 0U)
            {
                /* Each key is self-contained for plain key=value receivers. */
                printf("CH%u.raw=%u,CH%u.mV=%u,CH%u.filtered_mV=%u\r\n",
                    (unsigned int)index, adc_snapshot.raw[index],
                    (unsigned int)index, adc_snapshot.millivolts[index],
                    (unsigned int)index, adc_snapshot.filtered_mv[index]);
            }
        }
    }
    else if (adc_snapshot.bandgap_diag.valid != 0U)
    {
        printf("ADC BG diag reg=%u dma_last=%u agree=%u base=%03X C0=%02X C1=%02X C2=%02X SR=%02X VRF=%02X\r\n",
            adc_snapshot.bandgap_diag.register_raw, adc_snapshot.bandgap_diag.dma_last,
            (unsigned int)(adc_snapshot.bandgap_diag.register_raw == adc_snapshot.bandgap_diag.dma_last),
            adc_snapshot.bandgap_diag.dma_base, (unsigned int)adc_snapshot.bandgap_diag.con0,
            (unsigned int)adc_snapshot.bandgap_diag.con1, (unsigned int)adc_snapshot.bandgap_diag.con2,
            (unsigned int)adc_snapshot.bandgap_diag.adc_status,
            (unsigned int)adc_snapshot.bandgap_diag.vref_control);
    }
    saved_ea = EA;
    EA = 0;
    if (adc_log_wait_ms == 0U)
    {
        /* Missed deadline: wait a new period instead of printing a catch-up burst. */
        adc_log_wait_ms = DEMO_ADC_LOG_INTERVAL_MS;
    }
    EA = saved_ea;
}
#endif

void Timer0_ISR(void) interrupt 1
{
    _push_(SFRS);
    SFRS = 0;
    TF0 = 0;
    TH0 = (unsigned char)(TIMER0_RELOAD >> 8);
    TL0 = (unsigned char)(TIMER0_RELOAD & 0xFFUL);
    I2C_Master_Tick1ms();
    I2C0_Slave_Tick1ms();
    ADC_Monitor_Tick1ms();
#if DEMO_UART_ENABLE
    if (adc_log_wait_ms != 0U)
    {
        adc_log_wait_ms--;
    }
#endif
    _pop_(SFRS);
}

static void Timer0_Init(void)
{
    SFRS = 0;
    TR0 = 0;
    TMOD = (TMOD & 0xF0U) | 0x01U;
    CKCON &= 0xF7;
    TH0 = (unsigned char)(TIMER0_RELOAD >> 8);
    TL0 = (unsigned char)(TIMER0_RELOAD & 0xFFUL);
    TF0 = 0;
    ET0 = 1;
    TR0 = 1;
}

#if DEMO_UART_ENABLE
static void UART0_Init(void)
{
    /* UART0_TXD=P3.1/TSSOP28 pin9; UART0_RXD=P3.0/pin10 (EVB only). */
    MFP_P31_UART0_TXD;
    P31_QUASI_MODE;
    MFP_P30_UART0_RXD;
    P30_QUASI_MODE;
    SFRS = 0;
    /* 24 MHz / (16 * 13) = 115384 baud, nominal 115200 8N1. */
    SCON = 0x50;
    PCON |= 0x80;
    T3CON = (T3CON & 0xF8U) | 0x20U;
    RH3 = 0xFF;
    RL3 = 0xF3;
    T3CON |= 0x08;
    /* putchar polls TI; enabling the shared serial IRQ would consume TI. */
    ES = 0;
    TI = 1;
}
#endif

static void SYS_Init(void)
{
    EA = 0;
    FsysSelect(FSYS_HIRC);
    SFRS = 0;
    CKDIV = 0;
#if !DEMO_UART_ENABLE
    ES = 0;
    SCON = 0;
    T3CON &= 0xF7;
    MFP_P30_GPIO;
    P30_INPUT_MODE;
    SFRS = 0;
#endif
}

void main(void)
{
    SYS_Init();
#if DEMO_UART_ENABLE
    UART0_Init();
#endif
    I2C0_Slave_Init();
    I2C_Master_Init();
#if DEMO_UART_ENABLE
    I2C_Master_Demo_Init();
#endif
    ADC_Monitor_Init();
    Timer0_Init();
    EA = 1;
#if DEMO_UART_ENABLE
    PrintMenu();
#endif
    while (1)
    {
        I2C_Master_Service();
        I2C0_Slave_Service();
        ADC_Monitor_Service();
#if DEMO_UART_ENABLE
        UART0_Process();
        I2CLog_Process();
        MasterExample_Process();
        if (I2C_Master_Demo_Active() == 0U)
        {
            BusRecovery_Process();
            SlaveExample_Process();
            ADCExample_Process();
        }
#endif
    }
}
