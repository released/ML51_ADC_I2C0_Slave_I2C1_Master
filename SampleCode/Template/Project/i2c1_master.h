#ifndef APP_I2C1_MASTER_H
#define APP_I2C1_MASTER_H

/*_____ I N C L U D E S ____________________________________________________*/
#include "i2c_demo_config.h"
#include "i2c_bus_io.h"
#include "i2c_log.h"

/*_____ D E C L A R A T I O N S ____________________________________________*/

/*_____ D E F I N I T I O N S ______________________________________________*/
#define I2C1_RESULT_IDLE                 (0U)
#define I2C1_RESULT_BUSY                 (1U)
#define I2C1_RESULT_OK                   (2U)
#define I2C1_RESULT_INVALID              (3U)
#define I2C1_RESULT_ADDRESS_NACK         (4U)
#define I2C1_RESULT_DATA_NACK            (5U)
#define I2C1_RESULT_ARBITRATION_LOST     (6U)
#define I2C1_RESULT_BUS_ERROR            (7U)
#define I2C1_RESULT_TIMEOUT              (8U)
#define I2C1_RESULT_STOP_TIMEOUT         (9U)
#define I2C1_RESULT_IRQ_DISABLED         (10U)
#define I2C1_RESULT_PROTOCOL_ERROR       (11U)
#define I2C1_RESULT_BUS_NOT_IDLE         (12U)
#define I2C1_RESULT_IN_USE               (13U)

/*_____ M A C R O S ________________________________________________________*/

/*_____ F U N C T I O N S __________________________________________________*/
void I2C1_Master_Init(void);

/* Foreground only. Addresses are unshifted 7-bit values, lengths are 1..37.
 * BUSY means accepted/in progress; IN_USE rejects a second submission.
 * Other returns reject this submission without replacing the active result.
 * TX is copied before return. RX must remain valid until Status is not BUSY.
 * One outstanding transaction; each new submission replaces the old result.
 */
unsigned char I2C1_Master_Write(unsigned char address_7bit,
    const unsigned char *tx_data, unsigned char tx_length);
unsigned char I2C1_Master_Read(unsigned char address_7bit,
    unsigned char xdata *rx_data, unsigned char rx_length);
unsigned char I2C1_Master_WriteRead(unsigned char address_7bit,
    const unsigned char *tx_data, unsigned char tx_length,
    unsigned char xdata *rx_data, unsigned char rx_length);

/* Call Tick1ms from Timer0 ISR and Service frequently from the foreground.
 * Recovery never retries the failed transaction. GPIO bus clear is restricted
 * to the configured single-master bus and is suppressed after arbitration loss.
 */
void I2C1_Master_Tick1ms(void);
void I2C1_Master_Service(void);
unsigned char I2C1_Master_Status(void);
unsigned char I2C1_Master_LastStatus(void);
unsigned char I2C1_Master_TxCount(void);
unsigned char I2C1_Master_RxCount(void);

/* Foreground, idle transaction only. OK means already locally restored;
 * BUSY accepts a bounded recovery; poll RecoveryStatus, not transaction Status.
 * A recovery does not replace the last transaction result/counts.
 */
unsigned char I2C1_Master_RequestRecovery(void);
unsigned char I2C1_Master_RecoveryStatus(void);
unsigned char I2C1_Master_RecoveryCount(void);
unsigned char I2C1_Master_RecoveryPulses(void);
#if DEMO_UART_ENABLE
/* Foreground records: TX submission and fully received raw RX data.
 * RX complete does not assert STOP completion or packet/checksum validity.
 * Dropped count is saturating and consumed separately from protocol results.
 */
unsigned char I2C1_Master_GetLog(I2C_LOG_RECORD_T xdata *record);
unsigned char I2C1_Master_GetLogDropped(void);
#endif

#endif
