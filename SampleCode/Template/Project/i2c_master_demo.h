#ifndef APP_I2C_MASTER_DEMO_H
#define APP_I2C_MASTER_DEMO_H

/*_____ I N C L U D E S ____________________________________________________*/
#include "I2C_master_driver.h"

/*_____ D E C L A R A T I O N S ____________________________________________*/

/*_____ D E F I N I T I O N S ______________________________________________*/
typedef struct
{
    unsigned char command;
    unsigned char address;
    unsigned char result;
    unsigned char tx_ack;
    unsigned char rx_count;
    unsigned char hw_status;
    unsigned char rx_data[I2C_MASTER_RX_MAX_LEN];
} I2C_MASTER_DEMO_EVENT_T;

/*_____ M A C R O S ________________________________________________________*/

/*_____ F U N C T I O N S __________________________________________________*/
void I2C_Master_Demo_Init(void);
/* One foreground submission per call. BUSY accepts; IN_USE rejects another
 * key while the prior completion is pending. No queue, periodic work or replay.
 */
unsigned char I2C_Master_Demo_Start(unsigned char command);
unsigned char I2C_Master_Demo_Active(void);
unsigned char I2C_Master_Demo_Address(void);
unsigned char I2C_Master_Demo_SetAddress(unsigned char address);
/* Returns 1 once for completion. Inspect Event before the next Start. */
unsigned char I2C_Master_Demo_Service(void);
const I2C_MASTER_DEMO_EVENT_T xdata *I2C_Master_Demo_Event(void);

#endif
