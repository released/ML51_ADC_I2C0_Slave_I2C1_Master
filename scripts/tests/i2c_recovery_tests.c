#include <stdio.h>
#include <stdlib.h>
#include "ML51.h"
#include "i2c0_slave.h"
#include "I2C_master_driver.h"

static unsigned long checks;
static unsigned char rx[8];
static unsigned char tx[2] = {0x11,0x22};
static I2C0_SLAVE_EVENT_T event;
void I2C0_ISR(void);
void I2C1_ISR(void);

#define CHECK(condition) do { checks++; if (!(condition)) { \
    printf("FAIL recovery line %u: %s\n", (unsigned int)__LINE__, #condition); exit(1); \
    } } while (0)

static void init(void)
{
    Mock_I2C_ResetLines();
    EA = 1; TR0 = 1; ET0 = 1;
    I2C_Master_Init();
    I2C0_Slave_Init();
}

static void irq(unsigned char port, unsigned char status, unsigned char value)
{
    SFRS = 2;
    if (port == 1U)
    {
        I2C1STAT = status; I2C1DAT = value; SI1 = 1; I2C1_ISR();
        CHECK(SI1 == 0);
    }
    else
    {
        I2C0STAT = status; I2C0DAT = value; SI0 = 1; I2C0_ISR();
        CHECK(SI0 == 0);
    }
    CHECK(SFRS == 2);
}

static void tick(unsigned short count)
{
    while (count != 0U)
    {
        I2C_Master_Tick1ms();
        I2C0_Slave_Tick1ms();
        I2C_Master_Service();
        I2C0_Slave_Service();
        CHECK(EA == 1);
        count--;
    }
}

static void check_released(void)
{
    CHECK(mock_i2c_latch[1][0] == 1 && mock_i2c_latch[1][1] == 1);
    CHECK(mock_i2c_gpio == 0);
    CHECK(mock_i2c_slave_low_writes == 0);
}

static void master_lines(void)
{
    unsigned char before;

    init();
    P15 = 0;
    CHECK(I2C1_Master_Read(0x42, rx, 1) == I2C1_RESULT_BUS_NOT_IDLE);
    tick(1000);
    CHECK(I2C1_Master_RecoveryStatus() == I2C_BUS_READY && I2C1_Master_RecoveryCount() == 0);
    CHECK(mock_i2c_gpio == 0 && mock_i2c_scl_rises == 0 && STA1 == 0);
    CHECK(I2C1_Master_RequestRecovery() == I2C1_RESULT_BUSY);
#if DEMO_I2C1_SINGLE_MASTER
    CHECK(I2C1_Master_RecoveryStatus() == I2C_BUS_RECOVERING);
    mock_i2c_release_after = 3;
    tick(DEMO_I2C_RECOVERY_LIMIT_MS);
    CHECK(I2C1_Master_RecoveryPulses() == 3);
#else
    CHECK(I2C1_Master_RecoveryStatus() == I2C_BUS_WAIT_IDLE && mock_i2c_gpio == 0);
    P15 = 1;
    tick(DEMO_I2C_RECOVERY_IDLE_MS);
    CHECK(I2C1_Master_RecoveryPulses() == 0);
#endif
    CHECK(I2C1_Master_RecoveryStatus() == I2C_BUS_READY && I2C1_Master_RecoveryCount() == 1);
    CHECK(I2C1_Master_Status() == I2C1_RESULT_IDLE && STA1 == 0);
    check_released();

    init(); P15 = 0;
    CHECK(I2C1_Master_RequestRecovery() == I2C1_RESULT_BUSY);
    tick(DEMO_I2C_RECOVERY_LIMIT_MS + 2U);
    CHECK(I2C1_Master_RecoveryStatus() == I2C_BUS_SDA_HELD);
#if DEMO_I2C1_SINGLE_MASTER
    CHECK(I2C1_Master_RecoveryPulses() == 9 && mock_i2c_scl_rises == 9);
#else
    CHECK(I2C1_Master_RecoveryPulses() == 0 && mock_i2c_scl_rises == 0);
#endif
    check_released();
    before = mock_i2c_scl_rises;
    tick(1000);
    CHECK(mock_i2c_scl_rises == before && I2C1_Master_RecoveryCount() == 1);
    CHECK(I2C1_Master_Read(0x42, rx, 1) == I2C1_RESULT_BUS_NOT_IDLE);
    P15 = 1;
    tick(DEMO_I2C_RECOVERY_IDLE_MS);
    CHECK(I2C1_Master_RecoveryStatus() == I2C_BUS_READY && I2C1_Master_RecoveryCount() == 1);
    CHECK(I2C1_Master_Read(0x42, rx, 1) == I2C1_RESULT_BUSY);

    init(); P14 = 0;
    CHECK(I2C1_Master_RequestRecovery() == I2C1_RESULT_BUSY);
    tick(DEMO_I2C_RECOVERY_LIMIT_MS + 2U);
    CHECK(I2C1_Master_RecoveryStatus() == I2C_BUS_SCL_HELD);
    CHECK(I2C1_Master_RecoveryPulses() == 0 && mock_i2c_scl_rises == 0);
    check_released();
    P14 = 1; tick(DEMO_I2C_RECOVERY_IDLE_MS);
    CHECK(I2C1_Master_RecoveryStatus() == I2C_BUS_READY);
    CHECK((EIE1 & 0x20U) != 0 && I2C1CON == 0x40);
    puts("PASS recovery: early SDA release, nine-clock cap, permanent SDA/SCL holds, latch release and passive rearm");
}

static void idle_detached_bus(void)
{
    unsigned char index;

    init();
    /* Unattached/floating/held inputs cannot establish device presence. */
    for (index = 0; index < 12U; index++)
    {
        P14 = index & 1U;
        P15 = (index >> 1) & 1U;
        P40 = P14;
        P41 = P15;
        tick(1000);
        CHECK(I2C1_Master_RecoveryStatus() == I2C_BUS_READY);
        CHECK(I2C1_Master_RecoveryCount() == 0 && I2C1_Master_RecoveryPulses() == 0);
        CHECK(mock_i2c_gpio == 0 && mock_i2c_scl_rises == 0 && STA1 == 0);
        CHECK(I2C0_Slave_RecoveryStatus() == I2C_BUS_READY);
    }
    P14 = 0;
    CHECK(I2C1_Master_Write(0x42, tx, 2) == I2C1_RESULT_BUS_NOT_IDLE);
    tick(1000);
    CHECK(I2C1_Master_RecoveryCount() == 0 && STA1 == 0);
    P14 = 1; P15 = 1; P40 = 1; P41 = 1;
    tick(10);
    CHECK(I2C1_Master_RecoveryCount() == 0 && I2C1_Master_Status() == I2C1_RESULT_IDLE);
    CHECK(I2C1_Master_Write(0x42, tx, 2) == I2C1_RESULT_BUSY);
    irq(1, 0x08, 0); irq(1, 0x18, 0); irq(1, 0x28, 0); irq(1, 0x28, 0);
    CHECK(STO1 == 1);
    STO1 = 0;
    I2C1_Master_Service();
    CHECK(I2C1_Master_Status() == I2C1_RESULT_OK && I2C1_Master_TxCount() == 2);
    P14 = 0; P15 = 0;
    tick(1000);
    CHECK(I2C1_Master_RecoveryCount() == 0 && I2C1_Master_Status() == I2C1_RESULT_OK && STA1 == 0);
    check_released();
    puts("PASS unattached idle low/high/flapping buses stay quiet; preflight rejection and later explicit transfer");
}

static void master_faults(void)
{
#if DEMO_I2C1_SINGLE_MASTER
    unsigned short limit;
#endif

    init();
    CHECK(I2C1_Master_Write(0x42, tx, 2) == I2C1_RESULT_BUSY);
    CHECK(I2C_Master_RequestRecovery() == I2C1_RESULT_IN_USE);
    P15 = 0;
    tick(DEMO_TRANSFER_TIMEOUT_MS);
    CHECK(I2C1_Master_Status() == I2C1_RESULT_TIMEOUT);
    CHECK(I2C1_Master_RecoveryCount() == 1);
    tick(DEMO_I2C_RECOVERY_LIMIT_MS + 2U);
    CHECK(I2C1_Master_Status() == I2C1_RESULT_TIMEOUT && STA1 == 0);
    CHECK(I2C1_Master_TxCount() == 0 && I2C1_Master_RxCount() == 0);

    init();
    CHECK(I2C1_Master_Write(0x42, tx, 2) == I2C1_RESULT_BUSY);
    irq(1, 0x08, 0); irq(1, 0x38, 0);
    CHECK(I2C1_Master_Status() == I2C1_RESULT_ARBITRATION_LOST && STO1 == 0);
    P15 = 0;
    CHECK(I2C1_Master_RequestRecovery() == I2C1_RESULT_BUSY);
    CHECK(mock_i2c_gpio == 0);
    tick(DEMO_I2C_RECOVERY_LIMIT_MS + 2U);
    CHECK(I2C1_Master_RecoveryPulses() == 0 && mock_i2c_scl_rises == 0);
    CHECK(I2C1_Master_Status() == I2C1_RESULT_ARBITRATION_LOST && STA1 == 0);

    init();
    CHECK(I2C1_Master_Read(0x42, rx, 1) == I2C1_RESULT_BUSY);
    I2C1TOC = 1;
    irq(1, 0x40, 0);
    CHECK(I2C1TOC == 0 && I2C1_Master_Status() == I2C1_RESULT_TIMEOUT);
    I2C_Master_Service();
    CHECK(I2C1_Master_RecoveryCount() == 1 && I2C1_Master_RecoveryStatus() == I2C_BUS_READY);
    CHECK(I2C1_Master_RxCount() == 0 && STA1 == 0);

    init();
    CHECK(I2C1_Master_Read(0x42, rx, 1) == I2C1_RESULT_BUSY);
    TR0 = 0;
    I2C_Master_Service();
    CHECK(I2C1_Master_Status() == I2C1_RESULT_IRQ_DISABLED && EA == 1);
    TR0 = 1;

#if DEMO_I2C1_SINGLE_MASTER
    init(); P15 = 0;
    CHECK(I2C1_Master_RequestRecovery() == I2C1_RESULT_BUSY);
    for (limit = 0; limit < 10U && mock_i2c_latch[1][0] != 0U; limit++) { tick(1); }
    CHECK(mock_i2c_latch[1][0] == 0);
    P14 = 0;
    tick(4);
    CHECK(mock_i2c_latch[1][0] == 1 && I2C1_Master_RecoveryPulses() == 0);
    P14 = P15 = 1;
    tick(12);
    CHECK(I2C1_Master_RecoveryStatus() == I2C_BUS_READY && I2C1_Master_RecoveryPulses() == 1);

    init(); P15 = 0;
    CHECK(I2C1_Master_RequestRecovery() == I2C1_RESULT_BUSY);
    for (limit = 0; limit < 10U && mock_i2c_latch[1][0] != 0U; limit++) { tick(1); }
    CHECK(mock_i2c_latch[1][0] == 0);
    TR0 = 0;
    I2C_Master_Service();
    CHECK(I2C1_Master_RecoveryStatus() == I2C_BUS_RECOVERY_TIMEOUT);
    check_released();
    TR0 = 1;
#endif
    puts("PASS recovery: transaction-result preservation, no replay, arbitration suppression, timeout flag and lost tick source");
}

static void slave_preservation(void)
{
    unsigned char index;

    init();
    irq(0, 0x60, 0); irq(0, 0x80, 0x11); irq(0, 0x80, 0x22); irq(0, 0xA0, 0);
    CHECK(I2C0_Slave_GetEvent(&event) == 1 && event.response_length == 2);
    irq(0, 0x60, 0); irq(0, 0x80, 0x99);
    P41 = 0;
    tick(DEMO_I2C0_PROGRESS_TIMEOUT_MS - 1U);
    CHECK(I2C0_Slave_RecoveryStatus() == I2C_BUS_READY);
    tick(1);
    CHECK(I2C0_Slave_RecoveryStatus() == I2C_BUS_WAIT_IDLE);
    CHECK(I2C0CON == 0 && (EIE0 & 1U) == 0);
    CHECK(I2C0_Slave_GetEvent(&event) == 1);
    CHECK((event.events & I2C0_EVENT_TIMEOUT) != 0 && event.timeout_count == 1 && event.recovery_count == 1);
    CHECK(event.response_length == 2 && event.response[0] == 0x11 && event.response[1] == 0x22);
    tick(DEMO_I2C_RECOVERY_LIMIT_MS);
    CHECK(I2C0_Slave_RecoveryStatus() == I2C_BUS_SCL_HELD);
    CHECK(mock_i2c_latch[0][0] == 1 && mock_i2c_latch[0][1] == 1 && mock_i2c_slave_low_writes == 0);
    P41 = 1;
    tick(DEMO_I2C_RECOVERY_IDLE_MS);
    CHECK(I2C0_Slave_RecoveryStatus() == I2C_BUS_READY && I2C0CON == 0x44 && (EIE0 & 1U));
    CHECK(I2C0ADDR0 == 0xA0 && I2C0ADDR1 == 0xA0 && I2C0ADDR2 == 0xA0 && I2C0ADDR3 == 0xA0 && I2C0ADDRM == 0);
    irq(0, 0xA8, 0); CHECK(I2C0DAT == 0x11);
    irq(0, 0xB8, 0); CHECK(I2C0DAT == 0x22);
    irq(0, 0xC0, 0);
    CHECK(I2C0_Slave_GetEvent(&event) == 1 && event.recovery_count == 1);
    irq(0, 0xA8, 0);
    P40 = 0;
    tick(DEMO_I2C0_PROGRESS_TIMEOUT_MS + DEMO_I2C_RECOVERY_LIMIT_MS);
    CHECK(I2C0_Slave_RecoveryStatus() == I2C_BUS_SDA_HELD);
    P40 = 1; tick(DEMO_I2C_RECOVERY_IDLE_MS);
    CHECK(I2C0_Slave_GetEvent(&event) == 1 && event.timeout_count == 2 && event.response[0] == 0x11);

    init(); irq(0, 0x60, 0);
    for (index = 0; index < 3U; index++)
    {
        tick(DEMO_I2C0_PROGRESS_TIMEOUT_MS - 1U);
        irq(0, 0x80, (unsigned char)(0x30U + index));
        CHECK(I2C0_Slave_RecoveryStatus() == I2C_BUS_READY);
    }
    irq(0, 0xA0, 0);
    tick(DEMO_I2C0_PROGRESS_TIMEOUT_MS + 2U);
    CHECK(I2C0_Slave_GetEvent(&event) == 1 && event.recovery_count == 0 && event.response_length == 3);
    puts("PASS slave RX/TX progress watchdog, committed echo preservation, passive SCL/SDA hold and address restoration");
}

static void slave_faults(void)
{
    init();
    irq(0, 0x60, 0); irq(0, 0x80, 0x99); irq(0, 0x00, 0);
    CHECK(I2C0CON == 0);
    I2C0_Slave_Service();
    CHECK(I2C0_Slave_RecoveryStatus() == I2C_BUS_WAIT_IDLE);
    irq(0, 0xA0, 0);
    tick(DEMO_I2C_RECOVERY_IDLE_MS);
    CHECK(I2C0_Slave_GetEvent(&event) == 1 && event.response_length == 16 && event.response[0] == 0xA0);
    CHECK((event.events & I2C0_EVENT_WRITE) == 0 && (event.events & I2C0_EVENT_ERROR) != 0);
    I2C0TOC = 1;
    irq(0, 0x80, 0xEE);
    CHECK(I2C0TOC == 0);
    I2C0_Slave_Service(); tick(DEMO_I2C_RECOVERY_IDLE_MS);
    CHECK(I2C0_Slave_GetEvent(&event) == 1 && event.recovery_count == 2);
    EA = 0;
    I2C0_Slave_RequestRecovery();
    CHECK(EA == 0 && I2C0CON == 0);
    I2C0_Slave_Service(); CHECK(EA == 0);
    EA = 1;
    tick(DEMO_I2C_RECOVERY_IDLE_MS);
    CHECK(I2C0_Slave_RecoveryStatus() == I2C_BUS_READY && mock_i2c_slave_low_writes == 0);
    puts("PASS slave bus-error/timeout-flag handling, stale IRQ rejection and saved EA state");
}

static void packet_delay_failure(void)
{
    unsigned char index;

    init();
    CHECK(I2C_Master_WriteThenReadPacket(0x42, 0x40, rx, 8) == I2C1_RESULT_BUSY);
    irq(1, 0x08, 0); irq(1, 0x18, 0);
    for (index = 0; index < 5U; index++) { irq(1, 0x28, 0); }
    CHECK(STO1 == 1);
    STO1 = 0;
    I2C_Master_Service();
    CHECK(I2C_Master_Status() == I2C1_RESULT_BUSY && I2C1_Master_Status() == I2C1_RESULT_OK);
    CHECK(I2C_Master_RequestRecovery() == I2C1_RESULT_IN_USE);
    ET0 = 0;
    I2C_Master_Service();
    CHECK(I2C_Master_Status() == I2C1_RESULT_IRQ_DISABLED && I2C_Master_TxCount() == 5);
    CHECK(STA1 == 0 && I2C_Master_RxCount() == 0);
    ET0 = 1;
    tick(1000);
    CHECK(I2C_Master_Status() == I2C1_RESULT_IRQ_DISABLED && STA1 == 0);
    puts("PASS packet read-delay ownership and lost tick exit without replaying the completed query write");
}

unsigned long run_recovery_tests(void)
{
    idle_detached_bus();
    master_lines();
    master_faults();
    slave_preservation();
    slave_faults();
    packet_delay_failure();
    printf("PASS recovery SINGLE_MASTER=%u: %lu checks\n", (unsigned int)DEMO_I2C1_SINGLE_MASTER, checks);
    return checks;
}
