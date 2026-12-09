/*_____ I N C L U D E S ____________________________________________________*/
#include "adc_math.h"

/*_____ D E C L A R A T I O N S ____________________________________________*/

/*_____ D E F I N I T I O N S ______________________________________________*/

/*_____ M A C R O S ________________________________________________________*/

/*_____ F U N C T I O N S __________________________________________________*/
unsigned short ADC_DecodeSample(const volatile unsigned char *packed,
    unsigned char index)
{
    unsigned char low;

    low = packed[DEMO_ADC_BURST_SAMPLES + index / 2U];
    if ((index & 1U) != 0U)
    {
        low >>= 4;
    }
    return (unsigned short)(((unsigned short)packed[index] << 4) | (low & 0x0FU));
}

unsigned short ADC_FilterBurst(const volatile unsigned char *packed,
    unsigned short *peak)
{
    unsigned short sum;
    unsigned short minimum;
    unsigned short maximum;
    unsigned short value;
    unsigned char index;

    /* 16 * 4095 = 65520, including rounding remains within a 16-bit sum. */
    sum = 0;
    minimum = DEMO_ADC_FULL_SCALE;
    maximum = 0;
    for (index = DEMO_ADC_DISCARD_SAMPLES; index < DEMO_ADC_BURST_SAMPLES; index++)
    {
        value = ADC_DecodeSample(packed, index);
        sum += value;
        if (value < minimum)
        {
            minimum = value;
        }
        if (value > maximum)
        {
            maximum = value;
        }
    }
    *peak = maximum;
    sum = (unsigned short)(sum - minimum - maximum);
    return (unsigned short)((sum + (DEMO_ADC_AVERAGE_SAMPLES - 2U) / 2U) /
        (DEMO_ADC_AVERAGE_SAMPLES - 2U));
}

unsigned char ADC_ReferenceMillivolts(unsigned short factory_bg,
    unsigned short measured_bg, unsigned short *reference_mv)
{
    unsigned long voltage;

    if ((factory_bg == 0U) || (factory_bg >= DEMO_ADC_FULL_SCALE) ||
        (measured_bg == 0U) || (measured_bg >= DEMO_ADC_FULL_SCALE))
    {
        return 0;
    }
    voltage = ((unsigned long)factory_bg * DEMO_ADC_CAL_REFERENCE_MV +
        measured_bg / 2U) / measured_bg;
    if ((voltage < DEMO_ADC_MIN_VDD_MV) || (voltage > DEMO_ADC_MAX_VDD_MV))
    {
        return 0;
    }
    *reference_mv = (unsigned short)voltage;
    return 1;
}

unsigned short ADC_InputMillivolts(unsigned short raw, unsigned short reference_mv)
{
    return (unsigned short)(((unsigned long)raw * reference_mv +
        DEMO_ADC_FULL_SCALE / 2U) / DEMO_ADC_FULL_SCALE);
}

unsigned long ADC_FilterVoltage(unsigned long previous_q8, unsigned short input_mv)
{
    unsigned long target_q8;

    target_q8 = (unsigned long)input_mv << 8;
#if DEMO_ADC_IIR_SHIFT == 0
    previous_q8 = target_q8;
    return previous_q8;
#else
    if (target_q8 >= previous_q8)
    {
        return previous_q8 + ((target_q8 - previous_q8 +
            (1UL << (DEMO_ADC_IIR_SHIFT - 1))) >> DEMO_ADC_IIR_SHIFT);
    }
    return previous_q8 - ((previous_q8 - target_q8 +
        (1UL << (DEMO_ADC_IIR_SHIFT - 1))) >> DEMO_ADC_IIR_SHIFT);
#endif
}
