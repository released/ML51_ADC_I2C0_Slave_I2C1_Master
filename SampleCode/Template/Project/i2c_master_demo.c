/*_____ I N C L U D E S ____________________________________________________*/
#include "ML51.h"
#include "i2c_master_demo.h"

/*_____ D E C L A R A T I O N S ____________________________________________*/
static I2C_MASTER_DEMO_EVENT_T xdata demo_event;
static unsigned char xdata payload[8];
static unsigned char target_address;
static unsigned char active;
static unsigned char short_counter;
static unsigned char long_counter;

/*_____ D E F I N I T I O N S ______________________________________________*/

/*_____ M A C R O S ________________________________________________________*/

/*_____ F U N C T I O N S __________________________________________________*/
void I2C_Master_Demo_Init(void)
{
    target_address = DEMO_PICO_ADDRESS_7BIT;
    active = 0;
    short_counter = 0;
    long_counter = 0;
}

unsigned char I2C_Master_Demo_Active(void)
{
    return active;
}

unsigned char I2C_Master_Demo_Address(void)
{
    return target_address;
}

unsigned char I2C_Master_Demo_SetAddress(unsigned char address)
{
    if ((active != 0U) || (I2C_Master_Status() == I2C1_RESULT_BUSY))
    {
        return I2C1_RESULT_IN_USE;
    }
    if ((address < 0x08U) || (address > 0x77U))
    {
        return I2C1_RESULT_INVALID;
    }
    target_address = address;
    return I2C1_RESULT_OK;
}

unsigned char I2C_Master_Demo_Start(unsigned char command)
{
    unsigned char accepted;
    unsigned char index;

    if ((active != 0U) || (I2C_Master_Status() == I2C1_RESULT_BUSY))
    {
        return I2C1_RESULT_IN_USE;
    }
    if ((command < 1U) || (command > 4U))
    {
        return I2C1_RESULT_INVALID;
    }
    demo_event.command = command;
    demo_event.address = target_address;
    demo_event.tx_ack = 0;
    demo_event.rx_count = 0;
    demo_event.hw_status = 0xF8;
    accepted = I2C1_RESULT_INVALID;
    if (command == 1U)
    {
        payload[0] = 0x11;
        payload[1] = 0x22;
        payload[2] = 0x33;
        payload[3] = short_counter++;
        accepted = I2C_Master_SendWriteOnlyPacket(target_address, 0x30, payload, 4);
    }
    else if (command == 3U)
    {
        for (index = 0; index < 7U; index++)
        {
            payload[index] = (unsigned char)(0x08U + index);
        }
        payload[7] = long_counter++;
        accepted = I2C_Master_SendWriteOnlyPacket(target_address, 0x50, payload, 8);
    }
    else
    {
        accepted = I2C_Master_WriteThenReadPacket(target_address,
            (command == 2U) ? 0x40U : 0x60U, demo_event.rx_data,
            (command == 2U) ? 8U : 20U);
    }
    demo_event.result = accepted;
    if (accepted == I2C1_RESULT_BUSY)
    {
        active = command;
    }
    return accepted;
}

unsigned char I2C_Master_Demo_Service(void)
{
    unsigned char completion;

    if (active == 0U)
    {
        return 0;
    }
    completion = I2C_Master_Status();
    if (completion == I2C1_RESULT_BUSY)
    {
        return 0;
    }
    demo_event.result = completion;
    demo_event.tx_ack = I2C_Master_TxCount();
    demo_event.rx_count = I2C_Master_RxCount();
    demo_event.hw_status = I2C1_Master_LastStatus();
    active = 0;
    return 1;
}

const I2C_MASTER_DEMO_EVENT_T xdata *I2C_Master_Demo_Event(void)
{
    return &demo_event;
}
