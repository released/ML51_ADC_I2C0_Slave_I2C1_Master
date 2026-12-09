/*_____ I N C L U D E S ____________________________________________________*/
#include "ML51.h"
#include "I2C_master_driver.h"

/*_____ D E C L A R A T I O N S ____________________________________________*/
static unsigned char xdata packet_tx[I2C_MASTER_FRAME_MAX_LEN];
static unsigned char xdata *packet_rx;
static unsigned char packet_address;
static unsigned char packet_register;
static unsigned char packet_rx_length;
static unsigned char packet_result;
static unsigned char packet_tx_count;
static unsigned char packet_rx_count;
static unsigned short read_delay;
static volatile unsigned short delay_ticks;
static volatile unsigned char packet_phase;

/*_____ D E F I N I T I O N S ______________________________________________*/
#define PACKET_PHASE_IDLE               (0U)
#define PACKET_PHASE_WRITE              (1U)
#define PACKET_PHASE_DELAY              (2U)
#define PACKET_PHASE_READ               (3U)

/*_____ M A C R O S ________________________________________________________*/

/*_____ F U N C T I O N S __________________________________________________*/
void I2C_Master_Init(void)
{
    I2C1_Master_Init();
    packet_phase = PACKET_PHASE_IDLE;
    packet_result = I2C1_RESULT_IDLE;
    packet_tx_count = 0;
    packet_rx_count = 0;
    delay_ticks = 0;
}

unsigned char I2C_Master_Transfer(const I2C_MASTER_PACKET_TRANSFER_T *transfer)
{
    unsigned char index;
    unsigned char checksum;
    unsigned char accepted;

    if ((packet_phase != PACKET_PHASE_IDLE) ||
        (I2C1_Master_Status() == I2C1_RESULT_BUSY))
    {
        return I2C1_RESULT_IN_USE;
    }
    if ((transfer == 0) || (transfer->device_addr < 0x08U) ||
        (transfer->device_addr > 0x77U) ||
        ((transfer->write_reg_addr & 1U) != 0U) ||
        (transfer->tx_payload_len > I2C_MASTER_MAX_PAYLOAD) ||
        ((transfer->tx_payload_len != 0U) && (transfer->tx_payload == 0)) ||
        (transfer->is_write_then_read > 1U))
    {
        return I2C1_RESULT_INVALID;
    }
    if ((transfer->is_write_then_read != 0U) &&
        ((transfer->rx_buf == 0) || (transfer->rx_len < 4U) ||
        (transfer->rx_len > I2C_MASTER_RX_MAX_LEN)))
    {
        return I2C1_RESULT_INVALID;
    }
    packet_tx[0] = I2C_PACKET_HEADER;
    packet_tx[1] = transfer->write_reg_addr;
    packet_tx[2] = transfer->tx_payload_len;
    checksum = (unsigned char)(transfer->write_reg_addr + transfer->tx_payload_len);
    for (index = 0; index < transfer->tx_payload_len; index++)
    {
        packet_tx[3U + index] = transfer->tx_payload[index];
        checksum = (unsigned char)(checksum + transfer->tx_payload[index]);
    }
    packet_tx[3U + transfer->tx_payload_len] = checksum;
    packet_tx[4U + transfer->tx_payload_len] = I2C_PACKET_TAIL;
    accepted = I2C1_Master_Write(transfer->device_addr, packet_tx,
        (unsigned char)(transfer->tx_payload_len + 5U));
    if (accepted != I2C1_RESULT_BUSY)
    {
        return accepted;
    }
    packet_address = transfer->device_addr;
    packet_register = transfer->write_reg_addr;
    packet_rx = (transfer->is_write_then_read != 0U) ? transfer->rx_buf : 0;
    packet_rx_length = (transfer->is_write_then_read != 0U) ? transfer->rx_len : 0U;
    read_delay = (transfer->is_write_then_read != 0U) ? transfer->read_delay_ms : 0U;
    packet_tx_count = 0;
    packet_rx_count = 0;
    packet_result = I2C1_RESULT_BUSY;
    packet_phase = PACKET_PHASE_WRITE;
    return I2C1_RESULT_BUSY;
}

unsigned char I2C_Master_SendWriteOnlyPacket(unsigned char device_addr,
    unsigned char reg_addr, const unsigned char *payload, unsigned char payload_len)
{
    I2C_MASTER_PACKET_TRANSFER_T transfer;

    transfer.device_addr = device_addr;
    transfer.write_reg_addr = reg_addr;
    transfer.tx_payload = payload;
    transfer.tx_payload_len = payload_len;
    transfer.is_write_then_read = 0;
    transfer.read_delay_ms = 0;
    transfer.rx_buf = 0;
    transfer.rx_len = 0;
    return I2C_Master_Transfer(&transfer);
}

unsigned char I2C_Master_WriteThenReadPacket(unsigned char device_addr,
    unsigned char write_reg_addr, unsigned char xdata *rx_buf, unsigned char rx_len)
{
    I2C_MASTER_PACKET_TRANSFER_T transfer;

    transfer.device_addr = device_addr;
    transfer.write_reg_addr = write_reg_addr;
    transfer.tx_payload = 0;
    transfer.tx_payload_len = 0;
    transfer.is_write_then_read = 1;
    transfer.read_delay_ms = 1;
    transfer.rx_buf = rx_buf;
    transfer.rx_len = rx_len;
    return I2C_Master_Transfer(&transfer);
}

static unsigned char I2C_Master_ValidateResponse(void)
{
#if I2C_MASTER_RX_CHECKSUM_ENABLE
    unsigned char index;
    unsigned char checksum;
#endif

    if ((packet_rx[0] != (unsigned char)(packet_register | 1U)) ||
        (packet_rx[1] != (unsigned char)(packet_rx_length - 4U)) ||
        (packet_rx[packet_rx_length - 1U] != I2C_PACKET_TAIL))
    {
        return I2C_MASTER_RESULT_FRAME_ERROR;
    }
#if I2C_MASTER_RX_CHECKSUM_ENABLE
    checksum = 0;
    for (index = 0; index < packet_rx_length - 2U; index++)
    {
        checksum = (unsigned char)(checksum + packet_rx[index]);
    }
    if (checksum != packet_rx[packet_rx_length - 2U])
    {
        return I2C_MASTER_RESULT_CHECKSUM_ERROR;
    }
#endif
    return I2C1_RESULT_OK;
}

void I2C_Master_Tick1ms(void)
{
    I2C1_Master_Tick1ms();
    if ((packet_phase == PACKET_PHASE_DELAY) && (delay_ticks != 0U))
    {
        delay_ticks--;
    }
}

void I2C_Master_Service(void)
{
    unsigned char completion;
    unsigned char saved_ea;
    unsigned short remaining;

    I2C1_Master_Service();
    if ((packet_phase == PACKET_PHASE_WRITE) || (packet_phase == PACKET_PHASE_READ))
    {
        completion = I2C1_Master_Status();
        if (completion == I2C1_RESULT_BUSY)
        {
            return;
        }
        if (packet_phase == PACKET_PHASE_WRITE)
        {
            packet_tx_count = I2C1_Master_TxCount();
        }
        else
        {
            packet_rx_count = I2C1_Master_RxCount();
        }
        if (completion != I2C1_RESULT_OK)
        {
            packet_result = completion;
            packet_phase = PACKET_PHASE_IDLE;
            return;
        }
        if (packet_phase == PACKET_PHASE_READ)
        {
            packet_result = I2C_Master_ValidateResponse();
            packet_phase = PACKET_PHASE_IDLE;
            return;
        }
        if (packet_rx_length == 0U)
        {
            packet_result = I2C1_RESULT_OK;
            packet_phase = PACKET_PHASE_IDLE;
            return;
        }
        saved_ea = EA;
        EA = 0;
        delay_ticks = read_delay;
        packet_phase = PACKET_PHASE_DELAY;
        EA = saved_ea;
    }
    if (packet_phase == PACKET_PHASE_DELAY)
    {
        if ((EA == 0) || (TR0 == 0) || (ET0 == 0))
        {
            packet_result = I2C1_RESULT_IRQ_DISABLED;
            packet_phase = PACKET_PHASE_IDLE;
            return;
        }
        if (I2C1_Master_RecoveryStatus() != I2C_BUS_READY)
        {
            packet_result = I2C1_RESULT_BUS_NOT_IDLE;
            packet_phase = PACKET_PHASE_IDLE;
            return;
        }
        saved_ea = EA;
        EA = 0;
        remaining = delay_ticks;
        EA = saved_ea;
        if (remaining == 0U)
        {
            completion = I2C1_Master_Read(packet_address, packet_rx, packet_rx_length);
            if (completion == I2C1_RESULT_BUSY)
            {
                packet_phase = PACKET_PHASE_READ;
            }
            else
            {
                packet_result = completion;
                packet_phase = PACKET_PHASE_IDLE;
            }
        }
    }
}

unsigned char I2C_Master_Status(void)
{
    return packet_result;
}

unsigned char I2C_Master_TxCount(void)
{
    return packet_tx_count;
}

unsigned char I2C_Master_RxCount(void)
{
    return packet_rx_count;
}

unsigned char I2C_Master_RequestRecovery(void)
{
    if (packet_phase != PACKET_PHASE_IDLE)
    {
        return I2C1_RESULT_IN_USE;
    }
    return I2C1_Master_RequestRecovery();
}
