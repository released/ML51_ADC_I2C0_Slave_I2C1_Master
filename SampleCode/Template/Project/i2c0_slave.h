#ifndef APP_I2C0_SLAVE_H
#define APP_I2C0_SLAVE_H

/*_____ I N C L U D E S ____________________________________________________*/
#include "i2c_demo_config.h"
#include "i2c_bus_io.h"
#include "i2c_log.h"

/*_____ D E C L A R A T I O N S ____________________________________________*/
typedef struct
{
    unsigned char events;
    unsigned char response_length;
    unsigned char read_count;
    unsigned char last_status;
    unsigned char recovery_status;
    unsigned char recovery_count;
    unsigned char timeout_count;
    unsigned char response[DEMO_I2C_MAX_LENGTH];
} I2C0_SLAVE_EVENT_T;

/*_____ D E F I N I T I O N S ______________________________________________*/
#define I2C0_EVENT_WRITE                 (0x01U)
#define I2C0_EVENT_READ                  (0x02U)
#define I2C0_EVENT_ERROR                 (0x04U)
#define I2C0_EVENT_OVERFLOW              (0x08U)
#define I2C0_EVENT_RECOVERY              (0x10U)
#define I2C0_EVENT_TIMEOUT               (0x20U)

/*_____ M A C R O S ________________________________________________________*/

/*_____ F U N C T I O N S __________________________________________________*/
void I2C0_Slave_Init(void);
/* Tick from Timer0, Service from foreground in both ADC/UART configurations.
 * Recovery preserves the committed echo, discards an incomplete transfer and
 * releases this controller. A slave never generates bus-clear clocks.
 */
void I2C0_Slave_Tick1ms(void);
void I2C0_Slave_Service(void);
void I2C0_Slave_RequestRecovery(void);
unsigned char I2C0_Slave_RecoveryStatus(void);

/* Foreground snapshot of coalesced diagnostics, not a transaction queue.
 * The ISR commits raw writes on STOP/repeated START without waiting for main.
 * Reads start at byte zero; bytes past the committed response return 0xFF.
 */
unsigned char I2C0_Slave_GetEvent(I2C0_SLAVE_EVENT_T xdata *event);
#if DEMO_UART_ENABLE
/* Independent completed-data records; event flags above remain coalesced.
 * GetLog keeps a slot owned until the foreground snapshot is complete.
 */
unsigned char I2C0_Slave_GetLog(I2C_LOG_RECORD_T xdata *record);
unsigned char I2C0_Slave_GetLogDropped(void);
#endif

#endif
