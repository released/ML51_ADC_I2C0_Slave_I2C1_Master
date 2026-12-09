/*_____ I N C L U D E S ____________________________________________________*/
#include "ML51.h"
#include "adc_math.h"
#include "adc_monitor.h"

/*_____ D E C L A R A T I O N S ____________________________________________*/
volatile ADC_MONITOR_SNAPSHOT_T xdata g_AdcMonitor;
static volatile unsigned char xdata dma_buffer[DEMO_ADC_DMA_BYTES];
static unsigned short xdata frame_raw[8];
static unsigned long xdata voltage_q8[8];
static unsigned short bandgap_raw;
static ADC_BANDGAP_DIAG_T xdata frame_bg_diag;
static unsigned char channel;
static unsigned char frame_saturated;
static unsigned char filter_ready;
static volatile unsigned char phase;
static volatile unsigned char powerup_ms;
static volatile unsigned char timeout_ms;
static volatile unsigned char frame_ms;
static volatile unsigned char frame_due;
static volatile unsigned char dma_done;
static volatile unsigned char dma_error;

/*_____ D E F I N I T I O N S ______________________________________________*/
#define ADC_PHASE_IDLE                  (0U)
#define ADC_PHASE_POWERUP               (1U)
#define ADC_PHASE_DMA                   (2U)
#define ADC_PHASE_DISABLED              (3U)
#define ADC_PHASE_READY                 (4U)
#define ADC_BANDGAP_CHANNEL             (8U)

/*_____ M A C R O S ________________________________________________________*/

/*_____ F U N C T I O N S __________________________________________________*/
static void ADC_SelectChannel(unsigned char selected)
{
    unsigned char saved_ea;

    saved_ea = EA;
    EA = 0;
    SFRS = 0;
    EADC = 0;
    /* Completed DMA is held by ADCF; retain ADC power across channel changes. */
    if ((ADCCON1 & 0x01U) == 0U)
    {
        powerup_ms = DEMO_ADC_POWERUP_MS;
        phase = ADC_PHASE_POWERUP;
    }
    else
    {
        phase = ADC_PHASE_READY;
    }
    ADCCON0 = selected;
    ADCSR = DEMO_ADC_SAMPLE_DIVIDER << 4;
    ADCCON1 = 0x11;
    EA = saved_ea;
}

void ADC_Monitor_Init(void)
{
    unsigned char index;

    /* TSSOP28: CH0=P2.5/pin12, CH1=P2.4/pin13, CH2=P2.3/pin14,
     * CH3=P2.2/pin15, CH4=P2.1/pin16, CH5=P2.0/pin17,
     * CH6=P3.1/pin9 (Custom; shares UART0_TXD), CH7=P3.2/pin8.
     * Configure once; per-channel BSP macros reset AINDIDS0.
     */
    MFP_P25_ADC_CH0;
    MFP_P24_ADC_CH1;
    MFP_P23_ADC_CH2;
    MFP_P22_ADC_CH3;
    MFP_P21_ADC_CH4;
    MFP_P20_ADC_CH5;
    MFP_P32_ADC_CH7;
    SFRS = 1;
    P2M1 |= 0x3F;
    P2M2 &= 0xC0;
    P3M1 |= 0x04;
    P3M2 &= 0xFB;
#if DEMO_ADC8_ENABLE
    MFP_P31_ADC_CH6;
    P31_INPUT_MODE;
#endif
    SFRS = 1;
    AINDIDS0 = DEMO_ADC_CHANNEL_MASK;
    /* VREF is wired to MCU VDD; never drive that node internally. */
    TA = 0xAA;
    TA = 0x55;
    VRFCON = 0;
    SFRS = 0;
    EADC = 0;
    ADCCON1 = 0;
    ADCCON0 = 0;
    /* Timing derivation and six-sample/channel flow are in i2c_demo_config.h.
     * ADC-only: 15.333us/conversion, 92us/batch, 736us EVB / 828us Custom.
     * CPU/ISR/UART costs are additional; no measured frame-rate claim.
     */
    ADCCON2 = DEMO_ADC_ACQUISITION << 1;
    ADCSR = DEMO_ADC_SAMPLE_DIVIDER << 4;
    g_AdcMonitor.sequence = 0;
    g_AdcMonitor.factory_bg = (unsigned short)READ_BANDGAP();
    g_AdcMonitor.bandgap_raw = 0;
    g_AdcMonitor.vdd_mv = 0;
    g_AdcMonitor.enabled_mask = DEMO_ADC_CHANNEL_MASK;
    g_AdcMonitor.valid_mask = 0;
    g_AdcMonitor.saturated_mask = 0;
    g_AdcMonitor.over_range_mask = 0;
    g_AdcMonitor.timeout_count = 0;
    frame_bg_diag.register_raw = 0;
    frame_bg_diag.dma_last = 0;
    frame_bg_diag.dma_base = 0;
    frame_bg_diag.valid = 0;
    frame_bg_diag.con0 = 0;
    frame_bg_diag.con1 = 0;
    frame_bg_diag.con2 = 0;
    frame_bg_diag.adc_status = 0;
    frame_bg_diag.vref_control = 0;
    g_AdcMonitor.bandgap_diag = frame_bg_diag;
    g_AdcMonitor.status = ADC_MONITOR_STARTING;
    for (index = 0; index < 8U; index++)
    {
        frame_raw[index] = 0;
        voltage_q8[index] = 0;
        g_AdcMonitor.raw[index] = 0;
        g_AdcMonitor.millivolts[index] = 0;
        g_AdcMonitor.filtered_mv[index] = 0;
    }
    frame_ms = DEMO_ADC_FRAME_MS;
    frame_due = 1;
    dma_done = 0;
    dma_error = 0;
    filter_ready = 0;
    phase = ADC_PHASE_IDLE;
    if ((g_AdcMonitor.factory_bg == 0U) ||
        (g_AdcMonitor.factory_bg >= DEMO_ADC_FULL_SCALE))
    {
        g_AdcMonitor.status = ADC_MONITOR_CAL_INVALID;
        phase = ADC_PHASE_DISABLED;
    }
}

void ADC_Monitor_Tick1ms(void)
{
    if (phase == ADC_PHASE_DISABLED)
    {
        return;
    }
#if DEMO_ADC_FRAME_MS != 0
    if (frame_ms != 0U)
    {
        frame_ms--;
        if (frame_ms == 0U)
        {
            frame_ms = DEMO_ADC_FRAME_MS;
            frame_due = 1;
        }
    }
#endif
    if ((phase == ADC_PHASE_POWERUP) && (powerup_ms != 0U))
    {
        powerup_ms--;
    }
    if ((phase == ADC_PHASE_DMA) && (timeout_ms != 0U))
    {
        timeout_ms--;
    }
}

static void ADC_StartBurst(void)
{
    unsigned int base_address;
    unsigned char saved_ea;

    base_address = (unsigned int)dma_buffer;
    saved_ea = EA;
    EA = 0;
    SFRS = 0;
    ADCBAL = (unsigned char)base_address;
    ADCBAH = (unsigned char)(base_address >> 8);
    ADCSN = DEMO_ADC_BURST_SAMPLES - 1U;
    ADCSR = DEMO_ADC_SAMPLE_DIVIDER << 4;
    ADCCON0 &= 0x0F;
    dma_done = 0;
    dma_error = 0;
    timeout_ms = DEMO_ADC_TIMEOUT_MS;
    phase = ADC_PHASE_DMA;
    EADC = 1;
    ADCCON0 |= 0x40;
    EA = saved_ea;
}

static void ADC_FailFrame(unsigned char status)
{
    g_AdcMonitor.bandgap_diag = frame_bg_diag;
    SFRS = 0;
    EADC = 0;
    ADCCON1 = 0;
    ADCCON0 &= 0x0F;
    ADCSR = DEMO_ADC_SAMPLE_DIVIDER << 4;
    g_AdcMonitor.status = status;
    g_AdcMonitor.valid_mask = 0;
    filter_ready = 0;
    phase = ADC_PHASE_IDLE;
}

static void ADC_PublishFrame(void)
{
    unsigned short reference_mv;
    unsigned short input_mv;
    unsigned char index;
    unsigned char over_range;

    g_AdcMonitor.bandgap_raw = bandgap_raw;
    g_AdcMonitor.bandgap_diag = frame_bg_diag;
    if (ADC_ReferenceMillivolts(g_AdcMonitor.factory_bg, bandgap_raw,
        &reference_mv) == 0U)
    {
        ADC_FailFrame(ADC_MONITOR_REFERENCE_INVALID);
        return;
    }
    over_range = 0;
    g_AdcMonitor.valid_mask = 0;
    for (index = 0; index < 8U; index++)
    {
        if ((DEMO_ADC_CHANNEL_MASK & (1U << index)) != 0U)
        {
            input_mv = ADC_InputMillivolts(frame_raw[index], reference_mv);
            g_AdcMonitor.raw[index] = frame_raw[index];
            g_AdcMonitor.millivolts[index] = input_mv;
            if (filter_ready == 0U)
            {
                voltage_q8[index] = (unsigned long)input_mv << 8;
            }
            else
            {
                voltage_q8[index] = ADC_FilterVoltage(voltage_q8[index], input_mv);
            }
            g_AdcMonitor.filtered_mv[index] = (unsigned short)((voltage_q8[index] + 128UL) >> 8);
            if (input_mv > DEMO_ADC_EXPECTED_MAX_MV)
            {
                over_range |= (unsigned char)(1U << index);
            }
        }
    }
    g_AdcMonitor.vdd_mv = reference_mv;
    g_AdcMonitor.saturated_mask = frame_saturated;
    g_AdcMonitor.over_range_mask = over_range;
    g_AdcMonitor.sequence++;
    g_AdcMonitor.status = ADC_MONITOR_OK;
    g_AdcMonitor.valid_mask = DEMO_ADC_CHANNEL_MASK;
    filter_ready = 1;
    phase = ADC_PHASE_IDLE;
}

void ADC_Monitor_Service(void)
{
    unsigned short average;
    unsigned short peak;
    unsigned char saved_ea;

    SFRS = 0;
    if ((phase == ADC_PHASE_IDLE) &&
        ((DEMO_ADC_FRAME_MS == 0U) || (frame_due != 0U)))
    {
        saved_ea = EA;
        EA = 0;
        frame_due = 0;
        EA = saved_ea;
        channel = ADC_BANDGAP_CHANNEL;
        frame_bg_diag.valid = 0;
        frame_saturated = 0;
        ADC_SelectChannel(channel);
    }
    else if ((phase == ADC_PHASE_POWERUP) && (powerup_ms == 0U))
    {
        ADC_StartBurst();
    }
    else if (phase == ADC_PHASE_DMA)
    {
        if (dma_error != 0U)
        {
            ADC_FailFrame(ADC_MONITOR_DMA_ERROR);
        }
        else if (dma_done != 0U)
        {
            /* ADCF holds DMA idle until this foreground owner starts a new burst. */
            average = ADC_FilterBurst(dma_buffer, &peak);
            if (channel == ADC_BANDGAP_CHANNEL)
            {
                /* ADCF holds the final conversion while foreground compares
                 * the hardware result with its DMA counterpart. No ISR printf.
                 * These registers distinguish a full-scale ADC result from
                 * a DMA/address/packing discrepancy; they do not measure VREF.
                 */
                frame_bg_diag.register_raw = (unsigned short)(
                    ((unsigned short)ADCRH << 4) | (ADCRL & 0x0FU));
                frame_bg_diag.dma_last = ADC_DecodeSample(dma_buffer,
                    DEMO_ADC_BURST_SAMPLES - 1U);
                frame_bg_diag.dma_base = (unsigned short)(
                    ((unsigned short)(ADCBAH & 0x0FU) << 8) | ADCBAL);
                frame_bg_diag.con0 = ADCCON0;
                frame_bg_diag.con1 = ADCCON1;
                frame_bg_diag.con2 = ADCCON2;
                frame_bg_diag.adc_status = ADCSR;
                SFRS = 1;
                frame_bg_diag.vref_control = VRFCON;
                SFRS = 0;
                frame_bg_diag.valid = 1;
                bandgap_raw = average;
                channel = 0;
            }
            else
            {
                frame_raw[channel] = average;
                if (peak == DEMO_ADC_FULL_SCALE)
                {
                    frame_saturated |= (unsigned char)(1U << channel);
                }
                channel++;
            }
            while ((channel < 8U) && ((DEMO_ADC_CHANNEL_MASK & (1U << channel)) == 0U))
            {
                channel++;
            }
            if (channel < 8U)
            {
                ADC_SelectChannel(channel);
            }
            else
            {
                ADC_PublishFrame();
            }
        }
        else if (timeout_ms == 0U)
        {
            if (g_AdcMonitor.timeout_count != 0xFFU)
            {
                g_AdcMonitor.timeout_count++;
            }
            ADC_FailFrame(ADC_MONITOR_TIMEOUT);
        }
    }
    if (phase == ADC_PHASE_READY)
    {
        ADC_StartBurst();
    }
}

void ADC_Monitor_GetSnapshot(ADC_MONITOR_SNAPSHOT_T xdata *snapshot)
{
    if (snapshot != 0)
    {
        *snapshot = g_AdcMonitor;
    }
}

void ADC_ISR(void) interrupt 11
{
    _push_(SFRS);
    SFRS = 0;
    EADC = 0;
    if (((ADCCON0 & 0x80U) != 0U) && ((ADCSR & 0x01U) != 0U))
    {
        /* ADCF blocks another conversion; retain power for the next channel. */
        dma_done = 1;
    }
    else
    {
        ADCCON1 = 0;
        dma_error = 1;
    }
    /* Keep ADCF set until foreground processing has consumed the DMA buffer. */
    _pop_(SFRS);
}
