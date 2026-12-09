#ifndef APP_ADC_MATH_H
#define APP_ADC_MATH_H

/*_____ I N C L U D E S ____________________________________________________*/
#include "i2c_demo_config.h"

/*_____ D E C L A R A T I O N S ____________________________________________*/

/*_____ D E F I N I T I O N S ______________________________________________*/

/*_____ M A C R O S ________________________________________________________*/

/*_____ F U N C T I O N S __________________________________________________*/
/* Packed DMA: N high bytes followed by N/2 low-nibble pairs, even sample first. */
unsigned short ADC_DecodeSample(const volatile unsigned char *packed,
    unsigned char index);
unsigned short ADC_FilterBurst(const volatile unsigned char *packed,
    unsigned short *peak);
unsigned char ADC_ReferenceMillivolts(unsigned short factory_bg,
    unsigned short measured_bg, unsigned short *reference_mv);
unsigned short ADC_InputMillivolts(unsigned short raw, unsigned short reference_mv);
unsigned long ADC_FilterVoltage(unsigned long previous_q8, unsigned short input_mv);

#endif
