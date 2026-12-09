#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ML51.h"
#include "adc_math.h"
#include "adc_monitor.h"

volatile unsigned char SFRS, EA;
volatile unsigned char ADCCON0, ADCCON1, ADCCON2, ADCSR;
volatile unsigned char ADCBAL, ADCBAH, ADCSN, EADC;
volatile unsigned char ADCRH, ADCRL;
volatile unsigned char P2M1, P2M2, P3M1, P3M2, AINDIDS0, VRFCON, TA;
static unsigned int factory_bg = 1085;
static unsigned long checks;
static ADC_MONITOR_SNAPSHOT_T captured_snapshot;
static unsigned char warmups;

unsigned int READ_BANDGAP(void)
{
    return factory_bg;
}

/* Include the transformed actual source to inject its private DMA storage.
 * No test-specific path is added to the firmware implementation.
 */
#include "adc_monitor.c"

#define CHECK(condition) do { checks++; if (!(condition)) { \
    printf("FAIL line %u: %s\n", (unsigned int)__LINE__, #condition); exit(1); \
    } } while (0)

static void pack_sample(volatile unsigned char *packed, unsigned char index,
    unsigned short value)
{
    unsigned char pair;

    packed[index] = (unsigned char)(value >> 4);
    pair = packed[DEMO_ADC_BURST_SAMPLES + index / 2U];
    if ((index & 1U) == 0U) { pair = (unsigned char)((pair & 0xF0U) | (value & 15U)); }
    else { pair = (unsigned char)((pair & 15U) | ((value & 15U) << 4)); }
    packed[DEMO_ADC_BURST_SAMPLES + index / 2U] = pair;
}

static void fill_burst(volatile unsigned char *packed, unsigned short value)
{
    unsigned char index;

    for (index = 0; index < DEMO_ADC_DMA_BYTES; index++) { packed[index] = 0; }
    pack_sample(packed, 0, 4095);
    pack_sample(packed, 1, 0);
    for (index = 2; index < DEMO_ADC_BURST_SAMPLES; index++) { pack_sample(packed, index, value); }
}

static void math_tests(void)
{
    unsigned char packed[DEMO_ADC_DMA_BYTES];
    unsigned short value;
    unsigned short peak;
    unsigned short mv;
    unsigned short previous;
    unsigned long state;
    unsigned long next;
    unsigned char index;

    memset(packed, 0, sizeof(packed));
    packed[0] = 0xAB;
    packed[1] = 0xDE;
    packed[DEMO_ADC_BURST_SAMPLES] = 0xFC;
    CHECK(ADC_DecodeSample(packed, 0) == 0xABC);
    CHECK(ADC_DecodeSample(packed, 1) == 0xDEF);
    for (value = 0; value <= 4095U; value++)
    {
        fill_burst(packed, value);
        CHECK(ADC_FilterBurst(packed, &peak) == value);
        CHECK(peak == value);
    }
    fill_burst(packed, 1234);
    pack_sample(packed, 2, 0);
    pack_sample(packed, 3, 4095);
    CHECK(ADC_FilterBurst(packed, &peak) == 1234);
    CHECK(peak == 4095);
    CHECK(ADC_ReferenceMillivolts(1085, 1010, &mv) == 1);
    CHECK(mv == 3300);
    CHECK(ADC_ReferenceMillivolts(1024, 1024, &mv) == 1);
    CHECK(mv == 3072);
    mv = 999;
    CHECK(ADC_ReferenceMillivolts(0, 1010, &mv) == 0 && mv == 999);
    CHECK(ADC_ReferenceMillivolts(4095, 1010, &mv) == 0);
    CHECK(ADC_ReferenceMillivolts(1085, 0, &mv) == 0);
    CHECK(ADC_ReferenceMillivolts(1085, 4095, &mv) == 0);
    CHECK(ADC_ReferenceMillivolts(1, 4094, &mv) == 0);
    CHECK(ADC_ReferenceMillivolts(4094, 1, &mv) == 0);
    CHECK(ADC_ReferenceMillivolts(2499, 3072, &mv) == 0);
    CHECK(ADC_ReferenceMillivolts(2500, 3072, &mv) == 1 && mv == 2500);
    CHECK(ADC_ReferenceMillivolts(1375, 768, &mv) == 1 && mv == 5500);
    CHECK(ADC_ReferenceMillivolts(1376, 768, &mv) == 0);
    CHECK(ADC_InputMillivolts(0, 3300) == 0);
    CHECK(ADC_InputMillivolts(4095, 3300) == 3300);
    CHECK(ADC_InputMillivolts(2234, 3300) == 1800);
    previous = 0;
    for (value = 0; value <= 4095U; value++)
    {
        mv = ADC_InputMillivolts(value, 5500);
        CHECK(mv >= previous && mv <= 5500U);
        previous = mv;
    }
    state = 0;
    next = ADC_FilterVoltage(state, 1800);
#if DEMO_ADC_IIR_SHIFT == 0
    CHECK(next == (1800UL << 8));
#else
    CHECK(next == ((1800UL << 8) >> DEMO_ADC_IIR_SHIFT));
#endif
    for (index = 0; index < 100U; index++)
    {
        next = ADC_FilterVoltage(state, 1800);
        CHECK(next >= state && next <= (1800UL << 8));
        state = next;
    }
    CHECK(((state + 128UL) >> 8) == 1800);
    for (index = 0; index < 100U; index++)
    {
        next = ADC_FilterVoltage(state, 0);
        CHECK(next <= state);
        state = next;
    }
    CHECK(((state + 128UL) >> 8) == 0);
    puts("PASS ADC DMA decode, all 12-bit constants, outliers, AVDD/mV, IIR properties");
}

static void tick(unsigned int count)
{
    while (count != 0U) { ADC_Monitor_Tick1ms(); count--; }
}

static void init_monitor(void)
{
    EA = 0;
    warmups = 0;
    P3M1 = 0;
    P3M2 = 0;
    factory_bg = 1085;
    ADC_Monitor_Init();
    EA = 1;
    CHECK(g_AdcMonitor.enabled_mask == DEMO_ADC_CHANNEL_MASK);
    CHECK(AINDIDS0 == DEMO_ADC_CHANNEL_MASK);
    CHECK((P3M1 & 4U) != 0U);
    CHECK(((P3M1 & 2U) != 0U) == (DEMO_ADC8_ENABLE != 0));
    CHECK((P2M1 & 0x3FU) == 0x3FU);
    CHECK((P2M2 & 0x3FU) == 0U);
    CHECK(VRFCON == 0);
    CHECK(EADC == 0);
}

static void start_channel(unsigned char expected)
{
    CHECK((ADCCON0 & 15U) == expected);
    if (phase == ADC_PHASE_POWERUP)
    {
        warmups++;
        CHECK((ADCCON0 & 0x40U) == 0U);
        tick(DEMO_ADC_POWERUP_MS - 1U);
        ADC_Monitor_Service();
        CHECK(phase == ADC_PHASE_POWERUP);
        tick(1);
        ADC_Monitor_Service();
    }
    CHECK(phase == ADC_PHASE_DMA);
    CHECK((ADCCON0 & 0x40U) != 0U);
    CHECK(ADCSN == DEMO_ADC_BURST_SAMPLES - 1U);
    CHECK(EADC == 1);
    CHECK(ADCCON1 == 0x11);
}

static void complete_channel_with_register(unsigned short raw, unsigned short register_raw)
{
    fill_burst(dma_buffer, raw);
    ADCRH = (unsigned char)(register_raw >> 4);
    ADCRL = (unsigned char)(register_raw & 0x0FU);
    ADCCON0 = (unsigned char)((ADCCON0 & 15U) | 0x80U);
    ADCSR = 0x51;
    SFRS = 2;
    ADC_ISR();
    CHECK(SFRS == 2);
    CHECK(EADC == 0);
    CHECK((ADCCON1 & 1U) != 0U);
    CHECK((ADCCON0 & 0x80U) != 0U);
    ADC_Monitor_Service();
}

static void complete_channel(unsigned short raw)
{
    complete_channel_with_register(raw, raw);
}

static void run_frame(unsigned short bg, unsigned short raw)
{
    unsigned char index;

    /* No tick is needed to start a new steady-state frame. */
    ADC_Monitor_Service();
    start_channel(8);
    complete_channel(bg);
    for (index = 0; index < 8U; index++)
    {
        if ((DEMO_ADC_CHANNEL_MASK & (1U << index)) != 0U)
        {
            start_channel(index);
            complete_channel(raw);
        }
    }
    CHECK(phase == ADC_PHASE_IDLE);
}

static void monitor_tests(void)
{
    unsigned char index;
    unsigned short sequence;

    init_monitor();
    run_frame(1010, 2234);
    CHECK(g_AdcMonitor.sequence == 1);
    CHECK(g_AdcMonitor.status == ADC_MONITOR_OK);
    CHECK(g_AdcMonitor.valid_mask == DEMO_ADC_CHANNEL_MASK);
    CHECK(g_AdcMonitor.vdd_mv == 3300);
    CHECK(warmups == 1);
    CHECK(g_AdcMonitor.saturated_mask == 0);
    CHECK(g_AdcMonitor.over_range_mask == 0);
    for (index = 0; index < 8U; index++)
    {
        if ((DEMO_ADC_CHANNEL_MASK & (1U << index)) != 0U)
        {
            CHECK(g_AdcMonitor.raw[index] == 2234);
            CHECK(g_AdcMonitor.millivolts[index] == 1800);
            CHECK(g_AdcMonitor.filtered_mv[index] == 1800);
        }
        else { CHECK(g_AdcMonitor.raw[index] == 0); }
    }
    /* A changed reference at constant physical input must not create IIR lag. */
    run_frame(1085, 2400);
    CHECK(g_AdcMonitor.vdd_mv == 3072);
    CHECK(warmups == 1);
    CHECK(g_AdcMonitor.millivolts[0] == 1800);
    CHECK(g_AdcMonitor.filtered_mv[0] == 1800);
    run_frame(1010, 0);
    CHECK(g_AdcMonitor.millivolts[0] == 0);
#if DEMO_ADC_IIR_SHIFT == 0
    CHECK(g_AdcMonitor.filtered_mv[0] == 0);
#else
    CHECK(g_AdcMonitor.filtered_mv[0] == (1800U - (1800U >> DEMO_ADC_IIR_SHIFT)));
#endif
    run_frame(1010, 4095);
    CHECK(g_AdcMonitor.millivolts[0] == 3300);
    CHECK(g_AdcMonitor.saturated_mask == DEMO_ADC_CHANNEL_MASK);
    CHECK(g_AdcMonitor.over_range_mask == DEMO_ADC_CHANNEL_MASK);
    sequence = g_AdcMonitor.sequence;
    run_frame(0, 0);
    CHECK(g_AdcMonitor.status == ADC_MONITOR_REFERENCE_INVALID);
    CHECK(g_AdcMonitor.valid_mask == 0);
    CHECK(g_AdcMonitor.sequence == sequence);
    CHECK(g_AdcMonitor.millivolts[0] == 3300);
    run_frame(1010, 2234);
    CHECK(g_AdcMonitor.filtered_mv[0] == 1800);

    tick(100);
    ADC_Monitor_Service();
    start_channel(8);
    tick(19);
    ADC_Monitor_Service();
    CHECK(phase == ADC_PHASE_DMA);
    tick(1);
    ADC_Monitor_Service();
    CHECK(g_AdcMonitor.status == ADC_MONITOR_TIMEOUT);
    CHECK(g_AdcMonitor.valid_mask == 0);
    CHECK(g_AdcMonitor.timeout_count == 1);
    CHECK(g_AdcMonitor.bandgap_diag.valid == 0);
    CHECK(EADC == 0 && ADCCON1 == 0);
    run_frame(1010, 2234);
    CHECK(g_AdcMonitor.status == ADC_MONITOR_OK);
    ADC_Monitor_GetSnapshot(&captured_snapshot);
    CHECK(captured_snapshot.sequence == g_AdcMonitor.sequence);
    CHECK(captured_snapshot.valid_mask == DEMO_ADC_CHANNEL_MASK);

    tick(100);
    ADC_Monitor_Service();
    start_channel(8);
    ADCCON0 |= 0x80;
    ADCSR = 0x52;
    ADC_ISR();
    ADC_Monitor_Service();
    CHECK(g_AdcMonitor.status == ADC_MONITOR_DMA_ERROR);
    CHECK(g_AdcMonitor.valid_mask == 0);

    EA = 0;
    factory_bg = 4095;
    ADC_Monitor_Init();
    CHECK(g_AdcMonitor.status == ADC_MONITOR_CAL_INVALID);
    CHECK(phase == ADC_PHASE_DISABLED);
    tick(1000);
    ADC_Monitor_Service();
    CHECK(EADC == 0);
    CHECK(g_AdcMonitor.valid_mask == 0);
    puts("PASS ADC scan/mux/settle, masks, coherent frame, saturation, stale/error/recovery");
}

static void bandgap_diagnostic_tests(void)
{
    unsigned char index;

    init_monitor();
    factory_bg = 1093;
    ADC_Monitor_Init();
    run_frame(4095, 0);
    CHECK(g_AdcMonitor.status == ADC_MONITOR_REFERENCE_INVALID);
    CHECK(g_AdcMonitor.sequence == 0 && g_AdcMonitor.valid_mask == 0);
    CHECK(g_AdcMonitor.vdd_mv == 0 && g_AdcMonitor.bandgap_raw == 4095);
    CHECK(g_AdcMonitor.bandgap_diag.valid == 1);
    CHECK(g_AdcMonitor.bandgap_diag.register_raw == 4095);
    CHECK(g_AdcMonitor.bandgap_diag.dma_last == 4095);
    CHECK(g_AdcMonitor.bandgap_diag.con0 == 0x88);
    CHECK(g_AdcMonitor.bandgap_diag.con1 == 0x11);
    CHECK(g_AdcMonitor.bandgap_diag.con2 == 0 && g_AdcMonitor.bandgap_diag.vref_control == 0);
    CHECK(g_AdcMonitor.bandgap_diag.adc_status == 0x51);
    CHECK(g_AdcMonitor.bandgap_diag.dma_base == (((unsigned short)(ADCBAH & 15U) << 8) | ADCBAL));

    init_monitor();
    ADC_Monitor_Service();
    start_channel(8);
    complete_channel_with_register(4095, 1017);
    CHECK(g_AdcMonitor.bandgap_diag.valid == 0); /* Stage until frame publication. */
    for (index = 0; index < 8U; index++)
    {
        if ((DEMO_ADC_CHANNEL_MASK & (1U << index)) != 0U)
        {
            start_channel(index);
            complete_channel(0);
        }
    }
    ADC_Monitor_GetSnapshot(&captured_snapshot);
    CHECK(captured_snapshot.status == ADC_MONITOR_REFERENCE_INVALID);
    CHECK(captured_snapshot.bandgap_diag.valid == 1);
    CHECK(captured_snapshot.bandgap_diag.register_raw == 1017);
    CHECK(captured_snapshot.bandgap_diag.dma_last == 4095);
    CHECK(captured_snapshot.bandgap_diag.con0 == 0x88);
    CHECK(ADCRH == 0 && ADCRL == 0); /* Later channels cannot change the BG snapshot. */

    run_frame(1010, 2234);
    CHECK(g_AdcMonitor.status == ADC_MONITOR_OK && g_AdcMonitor.valid_mask == DEMO_ADC_CHANNEL_MASK);
    CHECK(g_AdcMonitor.bandgap_diag.register_raw == 1010 && g_AdcMonitor.bandgap_diag.dma_last == 1010);
    puts("PASS BG full-scale fault, hardware/DMA agreement and mismatch, scan-owned immutable diagnostics");
}

int main(void)
{
    math_tests();
    monitor_tests();
    bandgap_diagnostic_tests();
    printf("PASS ADC8=%u IIR_SHIFT=%u %lu checks; host register model only\n",
        (unsigned int)DEMO_ADC8_ENABLE, (unsigned int)DEMO_ADC_IIR_SHIFT, checks);
    return 0;
}
