#ifndef APP_ADC_MONITOR_H
#define APP_ADC_MONITOR_H

/*_____ I N C L U D E S ____________________________________________________*/
#include "i2c_demo_config.h"

/*_____ D E C L A R A T I O N S ____________________________________________*/
typedef struct
{
    unsigned short register_raw;       /* Final BG conversion from ADCRH/L. */
    unsigned short dma_last;           /* Same final conversion in XRAM. */
    unsigned short dma_base;           /* Programmed ADCBAH/L address. */
    unsigned char valid;               /* Captured during this scan. */
    unsigned char con0;
    unsigned char con1;
    unsigned char con2;
    unsigned char adc_status;
    unsigned char vref_control;
} ADC_BANDGAP_DIAG_T;

typedef struct
{
    unsigned short sequence;
    unsigned short factory_bg;
    unsigned short bandgap_raw;
    unsigned short vdd_mv;
    unsigned short raw[8];             /* Trimmed burst mean, ADC counts. */
    unsigned short millivolts[8];      /* Current frame, before the IIR. */
    unsigned short filtered_mv[8];     /* IIR in the voltage domain. */
    unsigned char enabled_mask;
    unsigned char valid_mask;
    unsigned char saturated_mask;
    unsigned char over_range_mask;
    unsigned char status;
    unsigned char timeout_count;
    ADC_BANDGAP_DIAG_T bandgap_diag;    /* Published with a complete/fault frame. */
} ADC_MONITOR_SNAPSHOT_T;

/* Foreground publication; inspect with a halted debugger in the silent build.
 * vdd_mv measures MCU VDD through the externally connected VREF pin.
 * The internal VREF generator is disabled.
 * Only valid_mask channels with status OK are current valid voltage results.
 * This mask does not detect floating/unwired inputs or validate accuracy.
 */
extern volatile ADC_MONITOR_SNAPSHOT_T xdata g_AdcMonitor;

/*_____ D E F I N I T I O N S ______________________________________________*/
#define ADC_MONITOR_STARTING             (0U)
#define ADC_MONITOR_OK                   (1U)
#define ADC_MONITOR_CAL_INVALID          (2U)
#define ADC_MONITOR_REFERENCE_INVALID    (3U)
#define ADC_MONITOR_TIMEOUT              (4U)
#define ADC_MONITOR_DMA_ERROR            (5U)

/*_____ M A C R O S ________________________________________________________*/

/*_____ F U N C T I O N S __________________________________________________*/
/* Init once before enabling global interrupts; reads factory UID calibration. */
void ADC_Monitor_Init(void);
void ADC_Monitor_Tick1ms(void);
void ADC_Monitor_Service(void);
/* Foreground only, in the same superloop that calls Service. */
void ADC_Monitor_GetSnapshot(ADC_MONITOR_SNAPSHOT_T xdata *snapshot);

#endif
