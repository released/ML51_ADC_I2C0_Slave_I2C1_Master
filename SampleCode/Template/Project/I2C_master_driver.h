#ifndef APP_I2C_MASTER_DRIVER_H
#define APP_I2C_MASTER_DRIVER_H

/*_____ I N C L U D E S ____________________________________________________*/
#include "i2c1_master.h"

/*_____ D E C L A R A T I O N S ____________________________________________*/

/*_____ D E F I N I T I O N S ______________________________________________*/
#define I2C_PACKET_HEADER                 (0x5AU)
#define I2C_PACKET_TAIL                   (0xA5U)
#define I2C_MASTER_MAX_PAYLOAD            (32U)
#define I2C_MASTER_FRAME_MAX_LEN          (I2C_MASTER_MAX_PAYLOAD + 5U)
#define I2C_MASTER_RX_MAX_LEN             (I2C_MASTER_MAX_PAYLOAD + 4U)
#define I2C_MASTER_RESULT_FRAME_ERROR     (14U)
#define I2C_MASTER_RESULT_CHECKSUM_ERROR  (15U)
#ifndef I2C_MASTER_RX_CHECKSUM_ENABLE
#define I2C_MASTER_RX_CHECKSUM_ENABLE     (0)
#endif
#if (I2C_MASTER_RX_CHECKSUM_ENABLE != 0) && (I2C_MASTER_RX_CHECKSUM_ENABLE != 1)
#error I2C_MASTER_RX_CHECKSUM_ENABLE must be 0 or 1
#endif
#if I2C_MASTER_FRAME_MAX_LEN > DEMO_I2C1_MAX_LENGTH
#error I2C1 transport cannot hold the maximum packet
#endif

typedef struct
{
    unsigned char device_addr;
    unsigned char write_reg_addr;
    const unsigned char *tx_payload;
    unsigned char tx_payload_len;
    unsigned char is_write_then_read;
    unsigned short read_delay_ms;
    unsigned char xdata *rx_buf;
    unsigned char rx_len;
} I2C_MASTER_PACKET_TRANSFER_T;

/*_____ M A C R O S ________________________________________________________*/

/*_____ F U N C T I O N S __________________________________________________*/
/* Initialize once before EA is enabled. Includes I2C1_Master_Init(). */
void I2C_Master_Init(void);

/* Foreground, asynchronous: BUSY accepts; IN_USE rejects another submission.
 * Addresses are unshifted 7-bit values; write registers must be even.
 * Payload 0..32 is copied before return; descriptor may then be reused.
 * For reads, rx_len includes reg, length, checksum and tail (4..36 bytes).
 * RX XDATA storage must remain valid until Status leaves BUSY.
 * A read uses write + STOP + nominal delay + fresh START/read, not repeated START.
 * Do not submit raw I2C1 operations until this packet is complete.
 */
unsigned char I2C_Master_Transfer(const I2C_MASTER_PACKET_TRANSFER_T *transfer);
unsigned char I2C_Master_SendWriteOnlyPacket(unsigned char device_addr,
    unsigned char reg_addr, const unsigned char *payload, unsigned char payload_len);
unsigned char I2C_Master_WriteThenReadPacket(unsigned char device_addr,
    unsigned char write_reg_addr, unsigned char xdata *rx_buf, unsigned char rx_len);

/* Service and Tick1ms also service/tick the raw I2C1 transport.
 * Call Tick1ms once from Timer0; do not additionally tick I2C1_Master_Tick1ms.
 */
void I2C_Master_Service(void);
void I2C_Master_Tick1ms(void);
unsigned char I2C_Master_Status(void);
unsigned char I2C_Master_TxCount(void);
unsigned char I2C_Master_RxCount(void);
/* Rejects a request during any packet phase, including its read delay.
 * Poll I2C1_Master_RecoveryStatus(); the last transaction result is preserved.
 */
unsigned char I2C_Master_RequestRecovery(void);

#endif
