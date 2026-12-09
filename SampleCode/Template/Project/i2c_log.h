#ifndef APP_I2C_LOG_H
#define APP_I2C_LOG_H

/*_____ I N C L U D E S ____________________________________________________*/
#include "i2c_demo_config.h"

/*_____ D E C L A R A T I O N S ____________________________________________*/

/*_____ D E F I N I T I O N S ______________________________________________*/
#define I2C_LOG_TX_SUBMIT                 (1U)
#define I2C_LOG_RX_COMPLETE               (2U)
#define I2C_LOG_TX_COMPLETE               (3U)
#define I2C_LOG_TRUNCATED                 (0x01U)
#define I2C_LOG_COUNT_SATURATED           (0x02U)
#define I2C_LOG_MAX_BYTES                 (DEMO_I2C1_MAX_LENGTH)
#define I2C_LOG_QUEUE_MASK                (DEMO_I2C_LOG_DEPTH - 1U)

typedef struct
{
    unsigned char direction;
    unsigned char address;
    unsigned char length;
    unsigned char captured_length;
    unsigned char flags;
    unsigned char bytes[I2C_LOG_MAX_BYTES];
} I2C_LOG_RECORD_T;

/*_____ M A C R O S ________________________________________________________*/

/*_____ F U N C T I O N S __________________________________________________*/
#if DEMO_UART_ENABLE
/* Foreground only. Eight hexadecimal bytes per row, with a short final row. */
void I2C_Log_Print(unsigned char port, const I2C_LOG_RECORD_T xdata *record);
void I2C_Log_PrintDropped(unsigned char port, unsigned char count);
#endif

#endif
