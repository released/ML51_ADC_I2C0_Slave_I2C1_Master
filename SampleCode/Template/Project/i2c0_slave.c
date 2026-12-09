/*_____ I N C L U D E S ____________________________________________________*/
#include "ML51.h"
#include "i2c0_slave.h"

/*_____ D E C L A R A T I O N S ____________________________________________*/
static volatile unsigned char xdata buffers[2][DEMO_I2C_MAX_LENGTH];
static volatile unsigned char response_bank;
static volatile unsigned char response_size;
static volatile unsigned char receive_size;
static volatile unsigned char receiving;
static volatile unsigned char receive_overflow;
static volatile unsigned char transmit_index;
static volatile unsigned char transmit_count;
static volatile unsigned char event_flags;
static volatile unsigned char last_status;
static volatile unsigned char active;
static volatile unsigned char progress_ms;
static volatile unsigned char fault_pending;
static volatile unsigned char recovery_status;
static volatile unsigned char recovery_left;
static volatile unsigned char idle_high_ms;
static unsigned char recovery_count;
static unsigned char timeout_count;
static unsigned char recovery_irq;
static volatile unsigned char transmit_byte;
#if DEMO_UART_ENABLE
static volatile I2C_LOG_RECORD_T xdata log_records[DEMO_I2C_LOG_DEPTH];
static volatile unsigned char xdata transmit_log[I2C_LOG_MAX_BYTES];
static volatile unsigned char log_head;
static volatile unsigned char log_tail;
static volatile unsigned char log_dropped;
static unsigned char transmit_log_size;
static unsigned char transmit_log_flags;
#endif

/*_____ D E F I N I T I O N S ______________________________________________*/

/*_____ M A C R O S ________________________________________________________*/

/*_____ F U N C T I O N S __________________________________________________*/
#if DEMO_UART_ENABLE
/* ISR-only producer. Publish the byte-wide head after the full record. */
static void I2C0_LogPush(unsigned char direction,
    const volatile unsigned char *bytes, unsigned char length,
    unsigned char captured_length, unsigned char flags)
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
    log_records[slot].address = DEMO_I2C0_ADDRESS_7BIT;
    log_records[slot].length = length;
    log_records[slot].captured_length = captured_length;
    log_records[slot].flags = flags;
    for (index = 0; index < captured_length; index++)
    {
        log_records[slot].bytes[index] = bytes[index];
    }
    log_head++;
}

unsigned char I2C0_Slave_GetLog(I2C_LOG_RECORD_T xdata *record)
{
    if ((record == 0) || (log_tail == log_head))
    {
        return 0;
    }
    /* ISR cannot reuse this slot until tail advances, even while copying. */
    *record = log_records[log_tail & I2C_LOG_QUEUE_MASK];
    log_tail++;
    return 1;
}

unsigned char I2C0_Slave_GetLogDropped(void)
{
    unsigned char saved_irq;
    unsigned char dropped;

    SFRS = 0;
    saved_irq = EIE0 & 0x01U;
    EIE0 &= 0xFE;
    dropped = log_dropped;
    log_dropped = 0;
    EIE0 |= saved_irq;
    return dropped;
}
#endif

/* ISR-only byte completion: record what was clocked, not the next queued byte. */
static void I2C0_CompleteTxByte(void)
{
    if (transmit_count != 0xFFU)
    {
        transmit_count++;
    }
#if DEMO_UART_ENABLE
    else
    {
        transmit_log_flags |= I2C_LOG_COUNT_SATURATED;
    }
    if (transmit_log_size < I2C_LOG_MAX_BYTES)
    {
        transmit_log[transmit_log_size++] = transmit_byte;
    }
    else
    {
        transmit_log_flags |= I2C_LOG_TRUNCATED;
    }
#endif
}

static void I2C0_Slave_Arm(void)
{
    SFRS = 0;
    I2C0CON = 0;
    I2C0TOC = 0;
    I2C_BUS0_SCL_RELEASE();
    I2C_BUS0_SDA_RELEASE();
    I2C0ADDR0 = (unsigned char)(DEMO_I2C0_ADDRESS_7BIT << 1);
    SFRS = 2;
    I2C0ADDR1 = (unsigned char)(DEMO_I2C0_ADDRESS_7BIT << 1);
    I2C0ADDR2 = (unsigned char)(DEMO_I2C0_ADDRESS_7BIT << 1);
    I2C0ADDR3 = (unsigned char)(DEMO_I2C0_ADDRESS_7BIT << 1);
    I2C0ADDRM = 0;
    SFRS = 0;
    I2C0CON = 0x44;
}

/* Foreground only, under saved/restored EA. Never reset the committed bank. */
static void I2C0_Slave_Release(void)
{
    if (recovery_status == I2C_BUS_READY)
    {
        recovery_irq = EIE0 & 0x01U;
    }
    EIE0 &= 0xFE;
    I2C0CON = 0;
    I2C0TOC = 0;
    I2C_BUS0_SCL_RELEASE();
    I2C_BUS0_SDA_RELEASE();
    receiving = 0;
    receive_size = 0;
    receive_overflow = 0;
    active = 0;
    progress_ms = 0;
    fault_pending = 0;
    idle_high_ms = 0;
    recovery_left = DEMO_I2C_RECOVERY_LIMIT_MS;
    recovery_status = I2C_BUS_WAIT_IDLE;
    if (recovery_count != 0xFFU)
    {
        recovery_count++;
    }
    event_flags |= I2C0_EVENT_RECOVERY;
}

void I2C0_Slave_Init(void)
{
    unsigned char index;

    MFP_P41_I2C0_SCL;
    MFP_P40_I2C0_SDA;
    P41_OPENDRAIN_MODE;
    P40_OPENDRAIN_MODE;
    SFRS = 1;
    P4S |= 0x03;
    SFRS = 0;
    I2C0CON = 0;
    I2C0TOC = 0;
    I2C_BUS0_SCL_RELEASE();
    I2C_BUS0_SDA_RELEASE();
    response_bank = 0;
    response_size = DEMO_LONG_LENGTH;
    receive_size = 0;
    receiving = 0;
    receive_overflow = 0;
    transmit_index = 0;
    transmit_count = 0;
    event_flags = 0;
    last_status = 0xF8;
    active = 0;
    progress_ms = 0;
    fault_pending = 0;
    recovery_status = I2C_BUS_READY;
    recovery_count = 0;
    timeout_count = 0;
    recovery_irq = 1;
    idle_high_ms = 0;
    for (index = 0; index < DEMO_LONG_LENGTH; index++)
    {
        buffers[0][index] = (unsigned char)(0xA0U + index);
    }
#if DEMO_UART_ENABLE
    log_head = 0;
    log_tail = 0;
    log_dropped = 0;
#endif
    I2C0_Slave_Arm();
    set_EIE0_EI2C0;
}

void I2C0_Slave_Tick1ms(void)
{
    if ((active != 0U) && (progress_ms != 0U))
    {
        progress_ms--;
    }
    if (recovery_status != I2C_BUS_READY)
    {
        if (recovery_left != 0U)
        {
            recovery_left--;
        }
        if ((I2C_BUS0_SCL_READ() != 0) && (I2C_BUS0_SDA_READ() != 0))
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
}

void I2C0_Slave_Service(void)
{
    unsigned char saved_ea;
    unsigned char held;

    saved_ea = EA;
    EA = 0;
    SFRS = 0;
    if ((recovery_status == I2C_BUS_READY) &&
        ((fault_pending != 0U) || ((active != 0U) && (progress_ms == 0U))))
    {
        if ((active != 0U) && (progress_ms == 0U))
        {
            if (timeout_count != 0xFFU)
            {
                timeout_count++;
            }
            event_flags |= I2C0_EVENT_TIMEOUT;
        }
        I2C0_Slave_Release();
    }
    else if (recovery_status != I2C_BUS_READY)
    {
        if (idle_high_ms >= DEMO_I2C_RECOVERY_IDLE_MS)
        {
            I2C0_Slave_Arm();
            recovery_status = I2C_BUS_READY;
            EIE0 |= recovery_irq;
            event_flags |= I2C0_EVENT_RECOVERY;
        }
        else if (recovery_left == 0U)
        {
            held = (I2C_BUS0_SCL_READ() == 0) ? I2C_BUS_SCL_HELD :
                (I2C_BUS0_SDA_READ() == 0) ? I2C_BUS_SDA_HELD : I2C_BUS_WAIT_IDLE;
            if (held != recovery_status)
            {
                recovery_status = held;
                event_flags |= I2C0_EVENT_RECOVERY;
            }
        }
    }
    EA = saved_ea;
}

void I2C0_Slave_RequestRecovery(void)
{
    unsigned char saved_ea;

    saved_ea = EA;
    EA = 0;
    SFRS = 0;
    I2C0_Slave_Release();
    EA = saved_ea;
}

unsigned char I2C0_Slave_RecoveryStatus(void)
{
    return recovery_status;
}

unsigned char I2C0_Slave_GetEvent(I2C0_SLAVE_EVENT_T xdata *event)
{
    unsigned char saved_irq;
    unsigned char index;

    if ((event == 0) || (event_flags == 0U))
    {
        return 0;
    }
    SFRS = 0;
    saved_irq = EIE0 & 0x01U;
    EIE0 &= 0xFE;
    event->events = event_flags;
    event->response_length = response_size;
    event->read_count = transmit_count;
    event->last_status = last_status;
    event->recovery_status = recovery_status;
    event->recovery_count = recovery_count;
    event->timeout_count = timeout_count;
    for (index = 0; index < response_size; index++)
    {
        event->response[index] = buffers[response_bank][index];
    }
    event_flags = 0;
    EIE0 |= saved_irq;
    return 1;
}

void I2C0_ISR(void) interrupt 6
{
    _push_(SFRS);
    SFRS = 0;
    if ((I2C0TOC & 1U) != 0U)
    {
        I2C0TOC = 0;
        I2C0CON = 0;
        fault_pending = 1;
        event_flags |= I2C0_EVENT_ERROR;
    }
    if ((recovery_status != I2C_BUS_READY) || (fault_pending != 0U))
    {
        SI0 = 0;
        _pop_(SFRS);
        return;
    }
    last_status = I2C0STAT;
    if ((active != 0U) || (I2C0STAT == 0x60U) || (I2C0STAT == 0x68U) ||
        (I2C0STAT == 0xA8U) || (I2C0STAT == 0xB0U))
    {
        progress_ms = DEMO_I2C0_PROGRESS_TIMEOUT_MS;
    }
    switch (I2C0STAT)
    {
        case 0x60:
        case 0x68:
            receive_size = 0;
            receive_overflow = 0;
            receiving = 1;
            active = 1;
            AA0 = 1;
            break;

        case 0x80:
            if (receive_size < DEMO_I2C_MAX_LENGTH)
            {
                buffers[response_bank ^ 1U][receive_size++] = I2C0DAT;
                AA0 = (receive_size < DEMO_I2C_MAX_LENGTH);
            }
            else
            {
                receive_overflow = 1;
                AA0 = 0;
            }
            break;

        case 0x88:
            /* The extra byte was NACKed. Never publish a truncated write. */
            receive_overflow = 1;
            receiving = 0;
            event_flags |= I2C0_EVENT_OVERFLOW;
            AA0 = 1;
            break;

        case 0xA0:
            if ((receiving != 0U) && (receive_size != 0U) &&
                (receive_overflow == 0U))
            {
                response_size = receive_size;
                response_bank ^= 1U;
                event_flags |= I2C0_EVENT_WRITE;
#if DEMO_UART_ENABLE
                I2C0_LogPush(I2C_LOG_RX_COMPLETE, buffers[response_bank],
                    response_size, response_size, 0);
#endif
            }
            receiving = 0;
            receive_size = 0;
            active = 0;
            AA0 = 1;
            break;

        case 0xA8:
        case 0xB0:
            active = 1;
            transmit_count = 0;
            transmit_index = 1;
            transmit_byte = buffers[response_bank][0];
            I2C0DAT = transmit_byte;
#if DEMO_UART_ENABLE
            transmit_log_size = 0;
            transmit_log_flags = 0;
#endif
            AA0 = 1;
            break;

        case 0xB8:
            I2C0_CompleteTxByte();
            if (transmit_index < response_size)
            {
                transmit_byte = buffers[response_bank][transmit_index++];
            }
            else
            {
                transmit_byte = 0xFF;
            }
            I2C0DAT = transmit_byte;
            AA0 = 1;
            break;

        case 0xC0:
        case 0xC8:
            I2C0_CompleteTxByte();
            event_flags |= I2C0_EVENT_READ;
#if DEMO_UART_ENABLE
            I2C0_LogPush(I2C_LOG_TX_COMPLETE, transmit_log, transmit_count,
                transmit_log_size, transmit_log_flags);
#endif
            active = 0;
            AA0 = 1;
            break;

        case 0x00:
            /* In slave mode STO releases the local bus-error state. */
            receiving = 0;
            receive_size = 0;
            event_flags |= I2C0_EVENT_ERROR;
            STA0 = 0;
            STO0 = 1;
            /* Local disable releases stretching; foreground restores the address. */
            I2C0CON = 0;
            fault_pending = 1;
            break;

        default:
            receiving = 0;
            event_flags |= I2C0_EVENT_ERROR;
            I2C0CON = 0;
            fault_pending = 1;
            break;
    }
    SI0 = 0;
    _pop_(SFRS);
}
