#include "ML51.h"

/* Wired-AND model: Pxx denotes the external release level, never the latch. */
unsigned char mock_i2c_gpio, mock_i2c_scl_rises, mock_i2c_release_after;
unsigned char mock_i2c_slave_low_writes, mock_i2c_latch[2][2] = {{1,1},{1,1}};

void Mock_I2C_ResetLines(void)
{
    P14 = P15 = P40 = P41 = 1;
    mock_i2c_latch[0][0] = mock_i2c_latch[0][1] = 1;
    mock_i2c_latch[1][0] = mock_i2c_latch[1][1] = 1;
    mock_i2c_gpio = 0;
    mock_i2c_scl_rises = 0;
    mock_i2c_release_after = 0;
    mock_i2c_slave_low_writes = 0;
}

unsigned char Mock_I2C_LineRead(unsigned char port, unsigned char line)
{
    unsigned char external;

    external = (port == 1U) ? ((line == 0U) ? P14 : P15) : ((line == 0U) ? P41 : P40);
    return (unsigned char)(external && mock_i2c_latch[port][line]);
}

void Mock_I2C_LineWrite(unsigned char port, unsigned char line, unsigned char release)
{
    unsigned char was_high;

    was_high = Mock_I2C_LineRead(port, line);
    mock_i2c_latch[port][line] = release;
    if ((port == 0U) && (release == 0U)) { mock_i2c_slave_low_writes++; }
    if ((port == 1U) && (line == 0U) && (was_high == 0U) && Mock_I2C_LineRead(1, 0))
    {
        mock_i2c_scl_rises++;
        if ((mock_i2c_release_after != 0U) && (mock_i2c_scl_rises >= mock_i2c_release_after))
        {
            P15 = 1;
        }
    }
}
