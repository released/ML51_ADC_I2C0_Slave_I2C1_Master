#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ML51.h"
#include "i2c0_slave.h"
#include "i2c1_master.h"

volatile MOCK_SFR_T model_con0, model_con1;
volatile unsigned char SFRS, P1S, P2S, P4S, P14, P15, P24, P25, P40, P41;
volatile unsigned char I2C0TOC, I2C1TOC, I2C1CLK;
volatile unsigned char I2C0ADDR0, I2C0ADDR1, I2C0ADDR2, I2C0ADDR3, I2C0ADDRM;
volatile unsigned char EIE0, EIE1, EA, TR0, ET0;
volatile unsigned char I2C0STAT, I2C1STAT, I2C0DAT, I2C1DAT;
static unsigned long checks;
static unsigned char tx[DEMO_I2C1_MAX_LENGTH + 1U];
static unsigned char rx[DEMO_I2C1_MAX_LENGTH + 2U];
static I2C0_SLAVE_EVENT_T event;
void I2C0_ISR(void);
void I2C1_ISR(void);
unsigned long run_packet_tests(void);
unsigned long run_recovery_tests(void);
unsigned long run_log_tests(void);

#define CHECK(condition) do { checks++; if (!(condition)) { \
    printf("FAIL line %u: %s\n", (unsigned int)__LINE__, #condition); exit(1); \
    } } while (0)

static void irq1(unsigned char status, unsigned char value)
{
    SFRS = 2;
    I2C1STAT = status;
    I2C1DAT = value;
    SI1 = 1;
    I2C1_ISR();
    CHECK(SFRS == 2);
    CHECK(SI1 == 0);
}

static void irq0(unsigned char status, unsigned char value)
{
    SFRS = 1;
    I2C0STAT = status;
    I2C0DAT = value;
    SI0 = 1;
    I2C0_ISR();
    CHECK(SFRS == 1);
    CHECK(SI0 == 0);
}

static void init_master(void)
{
    Mock_I2C_ResetLines();
    EA = 1;
    TR0 = 1;
    ET0 = 1;
    I2C1_Master_Init();
    CHECK(I2C1CLK == 59);
}

static void finish_stop(unsigned char expected)
{
    CHECK(STO1 == 1);
    CHECK(I2C1_Master_Status() == I2C1_RESULT_BUSY);
    I2C1_Master_Service();
    CHECK(I2C1_Master_Status() == I2C1_RESULT_BUSY);
    STO1 = 0;
    I2C1_Master_Service();
    CHECK(I2C1_Master_Status() == expected);
}

static void send_write(unsigned char length)
{
    unsigned char index;

    irq1(0x08, 0);
    CHECK(I2C1DAT == 0x84);
    irq1(0x18, 0);
    for (index = 0; index < length; index++)
    {
        CHECK(I2C1DAT == (unsigned char)(0x30U + index));
        irq1(0x28, 0);
    }
    CHECK(I2C1_Master_TxCount() == length);
}

static void receive_read(unsigned char length)
{
    unsigned char index;

    irq1(0x40, 0);
    for (index = 0; index < length; index++)
    {
        CHECK(AA1 == (index < length - 1U));
        irq1((unsigned char)((index == length - 1U) ? 0x58 : 0x50),
            (unsigned char)(0xA0U + index));
    }
    CHECK(I2C1_Master_RxCount() == length);
    CHECK(rx[0] == 0xEE);
    CHECK(rx[length + 1U] == 0xEE);
    for (index = 0; index < length; index++)
    {
        CHECK(rx[index + 1U] == (unsigned char)(0xA0U + index));
    }
}

static void master_lengths(void)
{
    unsigned char length;
    unsigned char index;

    for (length = 1; length <= DEMO_I2C1_MAX_LENGTH; length++)
    {
        init_master();
        for (index = 0; index < length; index++) { tx[index] = (unsigned char)(0x30U + index); }
        CHECK(I2C1_Master_Write(0x42, tx, length) == I2C1_RESULT_BUSY);
        memset(tx, 0, sizeof(tx));
        CHECK(I2C1_Master_Read(0x43, rx, 2) == I2C1_RESULT_IN_USE);
        send_write(length);
        finish_stop(I2C1_RESULT_OK);

        init_master();
        memset(rx, 0xEE, sizeof(rx));
        CHECK(I2C1_Master_Read(0x42, rx + 1, length) == I2C1_RESULT_BUSY);
        irq1(0x08, 0);
        CHECK(I2C1DAT == 0x85);
        receive_read(length);
        finish_stop(I2C1_RESULT_OK);

        init_master();
        memset(rx, 0xEE, sizeof(rx));
        for (index = 0; index < length; index++) { tx[index] = (unsigned char)(0x30U + index); }
        CHECK(I2C1_Master_WriteRead(0x42, tx, length, rx + 1, length) == I2C1_RESULT_BUSY);
        send_write(length);
        CHECK(STO1 == 0);
        CHECK(STA1 == 1);
        irq1(0x10, 0);
        CHECK(I2C1DAT == 0x85);
        receive_read(length);
        finish_stop(I2C1_RESULT_OK);
    }
    puts("PASS master write/read/repeated-START: every length 1..37");
}

static void master_errors(void)
{
    unsigned int index;

    init_master();
    CHECK(I2C1_Master_Write(0x07, tx, 2) == I2C1_RESULT_INVALID);
    CHECK(I2C1_Master_Write(0x78, tx, 2) == I2C1_RESULT_INVALID);
    CHECK(I2C1_Master_Write(0x42, tx, DEMO_I2C1_MAX_LENGTH + 1U) == I2C1_RESULT_INVALID);
    CHECK(I2C1_Master_Write(0x42, tx, 0) == I2C1_RESULT_INVALID);
    CHECK(I2C1_Master_Read(0x42, rx, 0) == I2C1_RESULT_INVALID);
    CHECK(I2C1_Master_Read(0x42, 0, 2) == I2C1_RESULT_INVALID);
    CHECK(I2C1_Master_Write(0x42, 0, 2) == I2C1_RESULT_INVALID);
    CHECK(I2C1_Master_WriteRead(0x42, tx, 0, rx, 2) == I2C1_RESULT_INVALID);
    CHECK(I2C1_Master_WriteRead(0x42, tx, 2, rx, 0) == I2C1_RESULT_INVALID);
    CHECK(I2C1_Master_Status() == I2C1_RESULT_IDLE);
    EA = 0;
    CHECK(I2C1_Master_Read(0x42, rx, 2) == I2C1_RESULT_IRQ_DISABLED);
    I2C1_Master_Service();
    CHECK(EA == 0);
    EA = 1;
    ET0 = 0;
    CHECK(I2C1_Master_Read(0x42, rx, 2) == I2C1_RESULT_IRQ_DISABLED);
    ET0 = 1;
    P15 = 0;
    CHECK(I2C1_Master_Read(0x42, rx, 2) == I2C1_RESULT_BUS_NOT_IDLE);
    P15 = 1;
    CHECK(I2C1_Master_Write(0x42, tx, 2) == I2C1_RESULT_BUSY);
    irq1(0x08, 0);
    irq1(0x20, 0);
    finish_stop(I2C1_RESULT_ADDRESS_NACK);

    init_master();
    CHECK(I2C1_Master_Read(0x42, rx, 2) == I2C1_RESULT_BUSY);
    irq1(0x08, 0);
    irq1(0x48, 0);
    finish_stop(I2C1_RESULT_ADDRESS_NACK);

    init_master();
    CHECK(I2C1_Master_Write(0x42, tx, 2) == I2C1_RESULT_BUSY);
    irq1(0x08, 0);
    irq1(0x18, 0);
    irq1(0x28, 0);
    irq1(0x30, 0);
    CHECK(I2C1_Master_TxCount() == 1);
    finish_stop(I2C1_RESULT_DATA_NACK);

    init_master();
    CHECK(I2C1_Master_Write(0x42, tx, 2) == I2C1_RESULT_BUSY);
    irq1(0x38, 0);
    CHECK(STO1 == 0);
    CHECK(STA1 == 0);
    CHECK(I2C1_Master_Status() == I2C1_RESULT_ARBITRATION_LOST);

    init_master();
    CHECK(I2C1_Master_Read(0x42, rx, 1) == I2C1_RESULT_BUSY);
    irq1(0x00, 0);
    finish_stop(I2C1_RESULT_BUS_ERROR);

    init_master();
    CHECK(I2C1_Master_Read(0x42, rx, 1) == I2C1_RESULT_BUSY);
    irq1(0x50, 0xAA);
    finish_stop(I2C1_RESULT_PROTOCOL_ERROR);

    init_master();
    CHECK(I2C1_Master_Read(0x42, rx, 2) == I2C1_RESULT_BUSY);
    for (index = 0; index < DEMO_TRANSFER_TIMEOUT_MS - 1U; index++) { I2C1_Master_Tick1ms(); }
    I2C1_Master_Service();
    CHECK(I2C1_Master_Status() == I2C1_RESULT_BUSY);
    I2C1_Master_Tick1ms();
    I2C1_Master_Service();
    CHECK(I2C1_Master_Status() == I2C1_RESULT_TIMEOUT);
    CHECK(I2C1CON == 0x40);
    CHECK(I2C1_Master_Read(0x43, rx, 1) == I2C1_RESULT_BUSY);
    irq1(0x08, 0);
    CHECK(I2C1DAT == 0x87);
    irq1(0x40, 0);
    irq1(0x58, 0x55);
    for (index = 0; index < DEMO_STOP_TIMEOUT_MS; index++) { I2C1_Master_Tick1ms(); }
    I2C1_Master_Service();
    CHECK(I2C1_Master_Status() == I2C1_RESULT_STOP_TIMEOUT);
    CHECK(I2C1CON == 0x40);
    puts("PASS master validation, in-use, NACK, arbitration, bus/protocol errors, timeouts");
}

static void slave_read(unsigned char length, unsigned char payload_length, unsigned char base)
{
    unsigned char index;

    irq0(0xA8, 0);
    for (index = 0; index < length; index++)
    {
        CHECK(I2C0DAT == ((index < payload_length) ? (unsigned char)(base + index) : 0xFFU));
        if (index + 1U < length) { irq0(0xB8, 0); }
    }
    irq0(0xC0, 0);
    CHECK(I2C0_Slave_GetEvent(&event) == 1);
    CHECK(event.read_count == length);
    CHECK((event.events & I2C0_EVENT_READ) != 0U);
}

static void slave_lengths(void)
{
    unsigned char length;
    unsigned char index;

    I2C0_Slave_Init();
    CHECK(P40 == 1 && P41 == 1);
    CHECK((P4S & 3U) == 3U);
    CHECK(I2C0ADDR0 == 0xA0);
    CHECK(I2C0ADDR1 == 0xA0);
    CHECK(I2C0ADDR2 == 0xA0);
    CHECK(I2C0ADDR3 == 0xA0);
    CHECK(I2C0ADDRM == 0);
    slave_read(2, 16, 0xA0);
    slave_read(16, 16, 0xA0);
    for (length = 1; length <= 32U; length++)
    {
        irq0(0x60, 0);
        for (index = 0; index < length; index++) { irq0(0x80, (unsigned char)(0x30U + index)); }
        irq0(0xA0, 0);
        /* No foreground processing before read: also models repeated START. */
        slave_read(length, length, 0x30);
        CHECK((event.events & I2C0_EVENT_WRITE) != 0U);
        CHECK(event.response_length == length);
        for (index = 0; index < length; index++) { CHECK(event.response[index] == (unsigned char)(0x30U + index)); }
        CHECK(I2C0_Slave_GetEvent(&event) == 0);
        slave_read(34, length, 0x30);
    }
    irq0(0x60, 0);
    irq0(0xA0, 0);
    slave_read(2, 32, 0x30);
    irq0(0x60, 0);
    for (index = 0; index < 32U; index++) { irq0(0x80, 0x99); }
    CHECK(AA0 == 0);
    irq0(0x88, 0x99);
    irq0(0xA0, 0);
    slave_read(32, 32, 0x30);
    CHECK((event.events & I2C0_EVENT_OVERFLOW) != 0U);
    CHECK((event.events & I2C0_EVENT_WRITE) == 0U);
    irq0(0x60, 0);
    irq0(0x80, 0x99);
    irq0(0x00, 0);
    I2C0_Slave_Service();
    I2C0_Slave_Tick1ms();
    I2C0_Slave_Tick1ms();
    I2C0_Slave_Service();
    slave_read(2, 32, 0x30);
    CHECK((event.events & I2C0_EVENT_ERROR) != 0U);
    EIE0 = 0;
    irq0(0x60, 0);
    irq0(0x80, 0x30);
    irq0(0xA0, 0);
    CHECK(I2C0_Slave_GetEvent(&event) == 1);
    CHECK(EIE0 == 0);
    puts("PASS slave default/echo/read restart/zero write/overflow/abort/snapshot IRQ state");
}

static void interleaved_ports(void)
{
    unsigned char index;

    init_master();
    I2C0_Slave_Init();
    memset(rx, 0xEE, sizeof(rx));
    CHECK(I2C1_Master_Read(0x42, rx + 1, 16) == I2C1_RESULT_BUSY);
    irq1(0x08, 0);
    irq1(0x40, 0);
    irq0(0x60, 0);
    irq0(0x80, 0x30);
    irq1(0x50, 0xA0);
    I2C1_Master_Tick1ms();
    irq0(0x80, 0x31);
    irq0(0xA0, 0);
    slave_read(2, 2, 0x30);
    for (index = 1; index < 16U; index++)
    {
        irq1((unsigned char)((index == 15U) ? 0x58 : 0x50),
            (unsigned char)(0xA0U + index));
    }
    finish_stop(I2C1_RESULT_OK);
    for (index = 0; index < 16U; index++) { CHECK(rx[index + 1U] == (unsigned char)(0xA0U + index)); }
    CHECK(event.response_length == 2);
    puts("PASS interleaved I2C0/I2C1 interrupts and timeout tick");
}

int main(void)
{
    master_lengths();
    master_errors();
    slave_lengths();
    interleaved_ports();
    checks += run_packet_tests();
    checks += run_recovery_tests();
    checks += run_log_tests();
    printf("PASS %lu checks; host register model only\n", checks);
    return 0;
}
