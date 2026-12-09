#ifndef APP_I2C_BUS_IO_H
#define APP_I2C_BUS_IO_H

/*_____ I N C L U D E S ____________________________________________________*/

/*_____ D E C L A R A T I O N S ____________________________________________*/

/*_____ D E F I N I T I O N S ______________________________________________*/
#define I2C_BUS_READY                    (0U)
#define I2C_BUS_RECOVERING                (1U)
#define I2C_BUS_WAIT_IDLE                 (2U)
#define I2C_BUS_SCL_HELD                  (3U)
#define I2C_BUS_SDA_HELD                  (4U)
#define I2C_BUS_RECOVERY_TIMEOUT          (5U)

/*_____ M A C R O S ________________________________________________________*/
/* Writing one releases an open-drain latch; it never drives the bus high. */
#ifndef I2C_BUS1_SCL_READ
#define I2C_BUS1_SCL_READ()               (P14)
#define I2C_BUS1_SDA_READ()               (P15)
#define I2C_BUS1_SCL_RELEASE()            do { P14 = 1; } while (0)
#define I2C_BUS1_SDA_RELEASE()            do { P15 = 1; } while (0)
#define I2C_BUS1_SCL_LOW()                do { P14 = 0; } while (0)
#define I2C_BUS1_SDA_LOW()                do { P15 = 0; } while (0)
#endif
#ifndef I2C_BUS0_SCL_READ
#define I2C_BUS0_SCL_READ()               (P41)
#define I2C_BUS0_SDA_READ()               (P40)
#define I2C_BUS0_SCL_RELEASE()            do { P41 = 1; } while (0)
#define I2C_BUS0_SDA_RELEASE()            do { P40 = 1; } while (0)
#endif

/*_____ F U N C T I O N S __________________________________________________*/

#endif
