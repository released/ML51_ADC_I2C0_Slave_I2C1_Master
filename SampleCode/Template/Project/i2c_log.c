/*_____ I N C L U D E S ____________________________________________________*/
#include <stdio.h>
#include "ML51.h"
#include "i2c_log.h"

/*_____ D E C L A R A T I O N S ____________________________________________*/

/*_____ D E F I N I T I O N S ______________________________________________*/

/*_____ M A C R O S ________________________________________________________*/

/*_____ F U N C T I O N S __________________________________________________*/
#if DEMO_UART_ENABLE
void I2C_Log_Print(unsigned char port, const I2C_LOG_RECORD_T xdata *record)
{
    unsigned char index;
    unsigned char length;

    if (record == 0)
    {
        return;
    }
    length = record->captured_length;
    if (length > I2C_LOG_MAX_BYTES)
    {
        length = I2C_LOG_MAX_BYTES;
    }
    printf("I2C%u ", (unsigned int)port);
    if (record->direction == I2C_LOG_TX_SUBMIT)
    {
        printf("TX submit");
    }
    else if (record->direction == I2C_LOG_TX_COMPLETE)
    {
        printf("TX complete");
    }
    else
    {
        printf("RX complete");
    }
    printf(" addr7=0x%02X bytes", (unsigned int)record->address);
    if ((record->flags & I2C_LOG_COUNT_SATURATED) != 0U)
    {
        printf(">=");
    }
    else
    {
        printf("=");
    }
    printf("%u", (unsigned int)record->length);
    if (((record->flags & I2C_LOG_TRUNCATED) != 0U) || (length < record->length))
    {
        printf(" captured=%u TRUNCATED", (unsigned int)length);
    }
    printf("\r\n");
    for (index = 0; index < length; index++)
    {
        printf("%02X", (unsigned int)record->bytes[index]);
        if (((index & 7U) == 7U) || (index + 1U == length))
        {
            printf("\r\n");
        }
        else
        {
            printf(" ");
        }
    }
}

void I2C_Log_PrintDropped(unsigned char port, unsigned char count)
{
    if (count != 0U)
    {
        printf("I2C%u LOG dropped", (unsigned int)port);
        if (count == 0xFFU)
        {
            printf(">=");
        }
        else
        {
            printf("=");
        }
        printf("%u records\r\n", (unsigned int)count);
    }
}
#endif
