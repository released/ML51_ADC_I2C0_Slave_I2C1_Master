/*_____ I N C L U D E S ____________________________________________________*/
#include "ML51.h"
#include "i2c1_master.h"

/*_____ D E C L A R A T I O N S ____________________________________________*/
static volatile unsigned char xdata tx_buffer[DEMO_I2C1_MAX_LENGTH];
static unsigned char xdata * volatile rx_buffer;
static volatile unsigned char address_byte;
static volatile unsigned char tx_size;
static volatile unsigned char rx_size;
static volatile unsigned char tx_index;
static volatile unsigned char tx_count;
static volatile unsigned char rx_count;
static volatile unsigned char read_phase;
static volatile unsigned char phase;
static volatile unsigned char result;
static volatile unsigned char stop_result;
static volatile unsigned char last_status;
static volatile unsigned short remaining_ms;
static volatile unsigned char expired;
static volatile unsigned char recovery_phase;
static volatile unsigned char recovery_left;
static volatile unsigned char edge_wait;
static volatile unsigned char idle_high_ms;
static volatile unsigned char recovery_status;
static unsigned char recovery_count;
static unsigned char recovery_pulses;
static unsigned char recovery_irq;
static volatile unsigned char clear_permitted;
static volatile unsigned char recovery_pending;
#if DEMO_UART_ENABLE
static I2C_LOG_RECORD_T xdata log_records[DEMO_I2C_LOG_DEPTH];
static unsigned char log_head;
static unsigned char log_tail;
static unsigned char log_dropped;
static unsigned char log_rx_done;
#endif

/*_____ D E F I N I T I O N S ______________________________________________*/
#define MASTER_PHASE_IDLE               (0U)
#define MASTER_PHASE_ACTIVE             (1U)
#define MASTER_PHASE_STOP               (2U)
#define RECOVERY_IDLE                   (0U)
#define RECOVERY_WAIT_CLOCK             (1U)
#define RECOVERY_CLOCK_LOW              (2U)
#define RECOVERY_CLOCK_HIGH             (3U)
#define RECOVERY_STOP_LOW               (4U)
#define RECOVERY_STOP_HIGH              (5U)
#define RECOVERY_VERIFY                 (6U)
#define RECOVERY_PASSIVE                (7U)

/*_____ M A C R O S ________________________________________________________*/

/*_____ F U N C T I O N S __________________________________________________*/
#if DEMO_UART_ENABLE
/* Foreground-only producer; never called by the I2C1 ISR. */
static void I2C1_LogPush(unsigned char direction,
    const volatile unsigned char *bytes, unsigned char length)
{
    unsigned char slot;
    unsigned char index;

    if ((unsigned char)(log_head - log_tail) >= DEMO_I2C_LOG_DEPTH)
    {
        if (log_dropped != 0xFFU)
        {
            log_dropped++;
        }
        return;
    }
    slot = log_head & I2C_LOG_QUEUE_MASK;
    log_records[slot].direction = direction;
    log_records[slot].address = address_byte >> 1;
    log_records[slot].length = length;
    log_records[slot].captured_length = length;
    log_records[slot].flags = 0;
    for (index = 0; index < length; index++)
    {
        log_records[slot].bytes[index] = bytes[index];
    }
    log_head++;
}

unsigned char I2C1_Master_GetLog(I2C_LOG_RECORD_T xdata *record)
{
    if ((record == 0) || (log_tail == log_head))
    {
        return 0;
    }
    *record = log_records[log_tail & I2C_LOG_QUEUE_MASK];
    log_tail++;
    return 1;
}

unsigned char I2C1_Master_GetLogDropped(void)
{
    unsigned char dropped;

    dropped = log_dropped;
    log_dropped = 0;
    return dropped;
}
#endif

/* Recovery helpers are foreground-only; callers preserve EA around state changes. */
static void I2C1_RecoveryFinish(unsigned char status)
{
    I2C1CON = 0;
    I2C1TOC = 0;
    I2C_BUS1_SCL_RELEASE();
    I2C_BUS1_SDA_RELEASE();
    MFP_P14_I2C1_SCL;
    MFP_P15_I2C1_SDA;
    SFRS = 0;
    I2C1CLK = (unsigned char)(DEMO_SYSCLK_HZ / 4UL / DEMO_I2C1_CLOCK_HZ - 1UL);
    recovery_status = status;
    recovery_phase = RECOVERY_IDLE;
    idle_high_ms = 0;
    if (status == I2C_BUS_READY)
    {
        I2C1CON = 0x40;
        EIE1 |= recovery_irq;
    }
}

static void I2C1_RecoveryBegin(void)
{
    if (recovery_status == I2C_BUS_READY)
    {
        recovery_irq = EIE1 & 0x20U;
    }
    EIE1 &= 0xDF;
    I2C1CON = 0;
    I2C1TOC = 0;
    I2C_BUS1_SCL_RELEASE();
    I2C_BUS1_SDA_RELEASE();
    recovery_pulses = 0;
    idle_high_ms = 0;
    if (recovery_count != 0xFFU)
    {
        recovery_count++;
    }
    if ((I2C_BUS1_SCL_READ() != 0) && (I2C_BUS1_SDA_READ() != 0))
    {
        I2C1_RecoveryFinish(I2C_BUS_READY);
        return;
    }
    recovery_left = DEMO_I2C_RECOVERY_LIMIT_MS;
    edge_wait = DEMO_I2C_RECOVERY_EDGE_MS;
    if (clear_permitted != 0U)
    {
        MFP_P14_GPIO;
        MFP_P15_GPIO;
        SFRS = 0;
        recovery_status = I2C_BUS_RECOVERING;
        recovery_phase = RECOVERY_WAIT_CLOCK;
    }
    else
    {
        recovery_status = I2C_BUS_WAIT_IDLE;
        recovery_phase = RECOVERY_PASSIVE;
    }
}

static void I2C1_RecoveryStop(void)
{
    /* Change SDA only while SCL is low, then generate a separate STOP edge. */
    I2C_BUS1_SCL_LOW();
    I2C_BUS1_SDA_LOW();
    edge_wait = DEMO_I2C_RECOVERY_EDGE_MS;
    recovery_phase = RECOVERY_STOP_LOW;
}

static void I2C1_RecoveryService(void)
{
    if (recovery_phase == RECOVERY_IDLE)
    {
        if ((recovery_status != I2C_BUS_READY) &&
            (idle_high_ms >= DEMO_I2C_RECOVERY_IDLE_MS))
        {
            I2C1_RecoveryFinish(I2C_BUS_READY);
        }
        /* An unattached bus may float. Idle levels do not request recovery. */
        return;
    }
    if (recovery_left == 0U)
    {
        I2C_BUS1_SCL_RELEASE();
        I2C_BUS1_SDA_RELEASE();
        if (I2C_BUS1_SCL_READ() == 0)
        {
            I2C1_RecoveryFinish(I2C_BUS_SCL_HELD);
        }
        else if (I2C_BUS1_SDA_READ() == 0)
        {
            I2C1_RecoveryFinish(I2C_BUS_SDA_HELD);
        }
        else
        {
            I2C1_RecoveryFinish(I2C_BUS_RECOVERY_TIMEOUT);
        }
        return;
    }
    if (recovery_phase == RECOVERY_PASSIVE)
    {
        if (idle_high_ms >= DEMO_I2C_RECOVERY_IDLE_MS)
        {
            I2C1_RecoveryFinish(I2C_BUS_READY);
        }
        return;
    }
    if (edge_wait != 0U)
    {
        return;
    }
    switch (recovery_phase)
    {
        case RECOVERY_WAIT_CLOCK:
            if (I2C_BUS1_SCL_READ() != 0)
            {
                if (I2C_BUS1_SDA_READ() != 0)
                {
                    I2C1_RecoveryStop();
                }
                else
                {
                    I2C_BUS1_SCL_LOW();
                    edge_wait = DEMO_I2C_RECOVERY_EDGE_MS;
                    recovery_phase = RECOVERY_CLOCK_LOW;
                }
            }
            break;
        case RECOVERY_CLOCK_LOW:
            I2C_BUS1_SCL_RELEASE();
            edge_wait = DEMO_I2C_RECOVERY_EDGE_MS;
            recovery_phase = RECOVERY_CLOCK_HIGH;
            break;
        case RECOVERY_CLOCK_HIGH:
            if (I2C_BUS1_SCL_READ() != 0)
            {
                recovery_pulses++;
                if (I2C_BUS1_SDA_READ() != 0)
                {
                    I2C1_RecoveryStop();
                }
                else if (recovery_pulses >= 9U)
                {
                    I2C1_RecoveryFinish(I2C_BUS_SDA_HELD);
                }
                else
                {
                    I2C_BUS1_SCL_LOW();
                    edge_wait = DEMO_I2C_RECOVERY_EDGE_MS;
                    recovery_phase = RECOVERY_CLOCK_LOW;
                }
            }
            break;
        case RECOVERY_STOP_LOW:
            I2C_BUS1_SCL_RELEASE();
            edge_wait = DEMO_I2C_RECOVERY_EDGE_MS;
            recovery_phase = RECOVERY_STOP_HIGH;
            break;
        case RECOVERY_STOP_HIGH:
            if (I2C_BUS1_SCL_READ() != 0)
            {
                I2C_BUS1_SDA_RELEASE();
                edge_wait = DEMO_I2C_RECOVERY_EDGE_MS;
                recovery_phase = RECOVERY_VERIFY;
            }
            break;
        case RECOVERY_VERIFY:
            if ((I2C_BUS1_SCL_READ() != 0) && (I2C_BUS1_SDA_READ() != 0))
            {
                I2C1_RecoveryFinish(I2C_BUS_READY);
            }
            else
            {
                I2C1_RecoveryFinish((I2C_BUS1_SCL_READ() == 0) ?
                    I2C_BUS_SCL_HELD : I2C_BUS_SDA_HELD);
            }
            break;
        default:
            I2C1_RecoveryFinish(I2C_BUS_RECOVERY_TIMEOUT);
            break;
    }
}

void I2C1_Master_Init(void)
{
    MFP_P14_I2C1_SCL;
    MFP_P15_I2C1_SDA;
    P14_OPENDRAIN_MODE;
    P15_OPENDRAIN_MODE;
    SFRS = 1;
    P1S |= 0x30;
    SFRS = 0;
    I2C_BUS1_SCL_RELEASE();
    I2C_BUS1_SDA_RELEASE();
    I2C1CON = 0;
    I2C1TOC = 0;
    I2C1CLK = (unsigned char)(DEMO_SYSCLK_HZ / 4UL /
        DEMO_I2C1_CLOCK_HZ - 1UL);
    I2C1CON = 0x40;
    phase = MASTER_PHASE_IDLE;
    result = I2C1_RESULT_IDLE;
    last_status = 0xF8;
    tx_count = 0;
    rx_count = 0;
    remaining_ms = 0;
    expired = 0;
    recovery_phase = RECOVERY_IDLE;
    recovery_status = I2C_BUS_READY;
    recovery_count = 0;
    recovery_pending = 0;
    recovery_pulses = 0;
    recovery_irq = 0x20;
    clear_permitted = DEMO_I2C1_SINGLE_MASTER;
#if DEMO_UART_ENABLE
    log_head = 0;
    log_tail = 0;
    log_dropped = 0;
    log_rx_done = 0;
#endif
    idle_high_ms = 0;
    set_EIE1_EI2C1;
}

static unsigned char I2C1_Master_Start(unsigned char address_7bit,
    const unsigned char *tx_data, unsigned char tx_length,
    unsigned char xdata *rx_data, unsigned char rx_length)
{
    unsigned char index;
    unsigned char saved_ea;

    if (result == I2C1_RESULT_BUSY)
    {
        return I2C1_RESULT_IN_USE;
    }
    if ((address_7bit < 0x08U) || (address_7bit > 0x77U) ||
        (tx_length > DEMO_I2C1_MAX_LENGTH) ||
        (rx_length > DEMO_I2C1_MAX_LENGTH) ||
        ((tx_length == 0U) && (rx_length == 0U)) ||
        ((tx_length != 0U) && (tx_data == 0)) ||
        ((rx_length != 0U) && (rx_data == 0)))
    {
        return I2C1_RESULT_INVALID;
    }
    SFRS = 0;
    if ((EA == 0) || (TR0 == 0) || (ET0 == 0))
    {
        return I2C1_RESULT_IRQ_DISABLED;
    }
    if ((recovery_status != I2C_BUS_READY) || (STO1 != 0) ||
        (I2C_BUS1_SCL_READ() == 0) || (I2C_BUS1_SDA_READ() == 0))
    {
        return I2C1_RESULT_BUS_NOT_IDLE;
    }
    if ((EIE1 & 0x20U) == 0U)
    {
        return I2C1_RESULT_IRQ_DISABLED;
    }
    for (index = 0; index < tx_length; index++)
    {
        tx_buffer[index] = tx_data[index];
    }
    saved_ea = EA;
    EA = 0;
    address_byte = (unsigned char)(address_7bit << 1);
    tx_size = tx_length;
    rx_size = rx_length;
    rx_buffer = rx_data;
    tx_index = 0;
    tx_count = 0;
    rx_count = 0;
    read_phase = (tx_length == 0U);
    remaining_ms = DEMO_TRANSFER_TIMEOUT_MS;
    expired = 0;
    last_status = 0xF8;
    phase = MASTER_PHASE_ACTIVE;
#if DEMO_UART_ENABLE
    log_rx_done = 0;
#endif
    result = I2C1_RESULT_BUSY;
    I2C1CON = 0x60;
    EA = saved_ea;
#if DEMO_UART_ENABLE
    if (tx_length != 0U)
    {
        I2C1_LogPush(I2C_LOG_TX_SUBMIT, tx_buffer, tx_length);
    }
#endif
    return I2C1_RESULT_BUSY;
}

unsigned char I2C1_Master_Write(unsigned char address_7bit,
    const unsigned char *tx_data, unsigned char tx_length)
{
    if (tx_length == 0U)
    {
        return I2C1_RESULT_INVALID;
    }
    return I2C1_Master_Start(address_7bit, tx_data, tx_length, 0, 0);
}

unsigned char I2C1_Master_Read(unsigned char address_7bit,
    unsigned char xdata *rx_data, unsigned char rx_length)
{
    if (rx_length == 0U)
    {
        return I2C1_RESULT_INVALID;
    }
    return I2C1_Master_Start(address_7bit, 0, 0, rx_data, rx_length);
}

unsigned char I2C1_Master_WriteRead(unsigned char address_7bit,
    const unsigned char *tx_data, unsigned char tx_length,
    unsigned char xdata *rx_data, unsigned char rx_length)
{
    if ((tx_length == 0U) || (rx_length == 0U))
    {
        return I2C1_RESULT_INVALID;
    }
    return I2C1_Master_Start(address_7bit, tx_data, tx_length,
        rx_data, rx_length);
}

void I2C1_Master_Tick1ms(void)
{
    if (recovery_phase != RECOVERY_IDLE)
    {
        if (recovery_left != 0U)
        {
            recovery_left--;
        }
        if (edge_wait != 0U)
        {
            edge_wait--;
        }
    }
    if ((phase == MASTER_PHASE_IDLE) && (recovery_status != I2C_BUS_READY))
    {
        if ((I2C_BUS1_SCL_READ() != 0) && (I2C_BUS1_SDA_READ() != 0))
        {
            if (idle_high_ms < DEMO_I2C_RECOVERY_IDLE_MS)
            {
                idle_high_ms++;
            }
        }
        else
        {
            idle_high_ms = 0;
        }
    }
    else
    {
        idle_high_ms = 0;
    }
    if ((phase != MASTER_PHASE_IDLE) && (remaining_ms != 0U))
    {
        remaining_ms--;
        if (remaining_ms == 0U)
        {
            expired = 1;
        }
    }
}

void I2C1_Master_Service(void)
{
    unsigned char saved_ea;

    saved_ea = EA;
    EA = 0;
    SFRS = 0;
#if DEMO_UART_ENABLE
    if ((log_rx_done == 0U) && (rx_size != 0U) && (rx_count == rx_size))
    {
        /* RX is immutable after its final byte; capture before releasing ownership. */
        I2C1_LogPush(I2C_LOG_RX_COMPLETE, rx_buffer, rx_size);
        log_rx_done = 1;
    }
#endif
    if (recovery_pending != 0U)
    {
        recovery_pending = 0;
        I2C1_RecoveryBegin();
    }
    if ((phase != MASTER_PHASE_IDLE) && ((saved_ea == 0U) ||
        (TR0 == 0) || (ET0 == 0) || ((EIE1 & 0x20U) == 0U)))
    {
        phase = MASTER_PHASE_IDLE;
        result = I2C1_RESULT_IRQ_DISABLED;
        I2C1_RecoveryBegin();
    }
    else if (phase == MASTER_PHASE_STOP)
    {
        if (STO1 == 0)
        {
            phase = MASTER_PHASE_IDLE;
            result = stop_result;
            if ((result == I2C1_RESULT_BUS_ERROR) ||
                (result == I2C1_RESULT_PROTOCOL_ERROR))
            {
                I2C1_RecoveryBegin();
            }
        }
        else if (expired != 0U)
        {
            phase = MASTER_PHASE_IDLE;
            result = I2C1_RESULT_STOP_TIMEOUT;
            I2C1_RecoveryBegin();
        }
    }
    else if ((phase == MASTER_PHASE_ACTIVE) && (expired != 0U))
    {
        /* Release only this controller. A write may already have taken effect. */
        phase = MASTER_PHASE_IDLE;
        result = I2C1_RESULT_TIMEOUT;
        I2C1_RecoveryBegin();
    }
    if (phase == MASTER_PHASE_IDLE)
    {
        if ((recovery_phase != RECOVERY_IDLE) &&
            ((saved_ea == 0U) || (TR0 == 0) || (ET0 == 0)))
        {
            I2C1_RecoveryFinish(I2C_BUS_RECOVERY_TIMEOUT);
        }
        else
        {
            I2C1_RecoveryService();
        }
    }
    EA = saved_ea;
}

unsigned char I2C1_Master_RequestRecovery(void)
{
    unsigned char saved_ea;

    if ((phase != MASTER_PHASE_IDLE) || (recovery_phase != RECOVERY_IDLE))
    {
        return I2C1_RESULT_IN_USE;
    }
    if ((EA == 0) || (TR0 == 0) || (ET0 == 0))
    {
        return I2C1_RESULT_IRQ_DISABLED;
    }
    saved_ea = EA;
    EA = 0;
    SFRS = 0;
    I2C1_RecoveryBegin();
    EA = saved_ea;
    return (recovery_status == I2C_BUS_READY) ? I2C1_RESULT_OK : I2C1_RESULT_BUSY;
}

unsigned char I2C1_Master_RecoveryStatus(void)
{
    return recovery_status;
}

unsigned char I2C1_Master_RecoveryCount(void)
{
    return recovery_count;
}

unsigned char I2C1_Master_RecoveryPulses(void)
{
    return recovery_pulses;
}

unsigned char I2C1_Master_Status(void)
{
    return result;
}

unsigned char I2C1_Master_LastStatus(void)
{
    return last_status;
}

unsigned char I2C1_Master_TxCount(void)
{
    return tx_count;
}

unsigned char I2C1_Master_RxCount(void)
{
    return rx_count;
}

/* Called only by I2C1_ISR; no foreground/ISR C51 overlay sharing. */
static void I2C1_Master_Stop(unsigned char completion)
{
    stop_result = completion;
    remaining_ms = DEMO_STOP_TIMEOUT_MS;
    expired = 0;
    phase = MASTER_PHASE_STOP;
    STA1 = 0;
    AA1 = 0;
    STO1 = 1;
}

void I2C1_ISR(void) interrupt 24
{
    _push_(SFRS);
    SFRS = 0;
    if ((I2C1TOC & 1U) != 0U)
    {
        I2C1TOC = 0;
        I2C1CON = 0;
        if (recovery_status == I2C_BUS_READY)
        {
            if (phase != MASTER_PHASE_IDLE)
            {
                result = I2C1_RESULT_TIMEOUT;
                phase = MASTER_PHASE_IDLE;
            }
            recovery_pending = 1;
        }
        SI1 = 0;
        _pop_(SFRS);
        return;
    }
    if (phase == MASTER_PHASE_ACTIVE)
    {
        last_status = I2C1STAT;
        switch (I2C1STAT)
        {
            case 0x08:
            case 0x10:
                STA1 = 0;
                I2C1DAT = (unsigned char)(address_byte | read_phase);
                break;

            case 0x18:
                if ((read_phase != 0U) || (tx_size == 0U))
                {
                    I2C1_Master_Stop(I2C1_RESULT_PROTOCOL_ERROR);
                }
                else
                {
                    I2C1DAT = tx_buffer[tx_index++];
                }
                break;

            case 0x28:
                tx_count = tx_index;
                if (tx_index < tx_size)
                {
                    I2C1DAT = tx_buffer[tx_index++];
                }
                else if (rx_size != 0U)
                {
                    read_phase = 1;
                    STA1 = 1;
                }
                else
                {
                    I2C1_Master_Stop(I2C1_RESULT_OK);
                }
                break;

            case 0x40:
                if ((read_phase == 0U) || (rx_size == 0U))
                {
                    I2C1_Master_Stop(I2C1_RESULT_PROTOCOL_ERROR);
                }
                else
                {
                    AA1 = (rx_size > 1U);
                }
                break;

            case 0x50:
                if ((rx_size == 0U) || (rx_count >= (rx_size - 1U)))
                {
                    I2C1_Master_Stop(I2C1_RESULT_PROTOCOL_ERROR);
                }
                else
                {
                    rx_buffer[rx_count++] = I2C1DAT;
                    AA1 = (rx_count < (rx_size - 1U));
                }
                break;

            case 0x58:
                if ((rx_size == 0U) || (rx_count != (rx_size - 1U)))
                {
                    I2C1_Master_Stop(I2C1_RESULT_PROTOCOL_ERROR);
                }
                else
                {
                    rx_buffer[rx_count++] = I2C1DAT;
                    I2C1_Master_Stop(I2C1_RESULT_OK);
                }
                break;

            case 0x20:
            case 0x48:
                I2C1_Master_Stop(I2C1_RESULT_ADDRESS_NACK);
                break;

            case 0x30:
                I2C1_Master_Stop(I2C1_RESULT_DATA_NACK);
                break;

            case 0x38:
                /* The winning master owns STOP after arbitration is lost. */
                clear_permitted = 0;
                STA1 = 0;
                AA1 = 0;
                phase = MASTER_PHASE_IDLE;
                result = I2C1_RESULT_ARBITRATION_LOST;
                break;

            case 0x00:
                I2C1_Master_Stop(I2C1_RESULT_BUS_ERROR);
                break;

            default:
                I2C1_Master_Stop(I2C1_RESULT_PROTOCOL_ERROR);
                break;
        }
    }
    SI1 = 0;
    _pop_(SFRS);
}
