#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include "ML51.h"
#include "i2c0_slave.h"
#include "i2c1_master.h"
#include "i2c_log.h"

static unsigned long checks;
static I2C_LOG_RECORD_T test_record;
static unsigned char tx[37];
static unsigned char rx[37];
static char output[2048];
static unsigned int output_size;
void I2C0_ISR(void);
void I2C1_ISR(void);

#define CHECK(condition) do { checks++; if (!(condition)) { \
    printf("FAIL log line %u: %s\n", (unsigned int)__LINE__, #condition); exit(1); \
    } } while (0)

static int Capture_Printf(const char *format, ...)
{
    va_list args;
    int length;

    va_start(args, format);
    length = vsnprintf(output + output_size, sizeof(output) - output_size, format, args);
    va_end(args);
    if ((length < 0) || ((unsigned int)length >= sizeof(output) - output_size))
    {
        puts("FAIL capture output limit");
        exit(1);
    }
    output_size += (unsigned int)length;
    return length;
}

/* Compile the actual formatter with only its output sink replaced. */
#define printf Capture_Printf
#include "i2c_log.c"
#undef printf

static void init(void)
{
    Mock_I2C_ResetLines();
    EA = 1; TR0 = 1; ET0 = 1;
    I2C1_Master_Init();
    I2C0_Slave_Init();
}

static void irq(unsigned char port, unsigned char status, unsigned char value)
{
    SFRS = 2;
    if (port == 1U)
    {
        I2C1STAT = status; I2C1DAT = value; SI1 = 1; I2C1_ISR();
    }
    else
    {
        I2C0STAT = status; I2C0DAT = value; SI0 = 1; I2C0_ISR();
    }
    CHECK(SFRS == 2);
}

static void slave_write(unsigned char value)
{
    irq(0, 0x60, 0);
    irq(0, 0x80, value);
    irq(0, 0xA0, 0);
}

static void master_logs(void)
{
    unsigned char index;
    unsigned char length;

    for (length = 1; length <= 37U; length++)
    {
        init();
        for (index = 0; index < length; index++) { tx[index] = (unsigned char)(0x30U + index); }
        CHECK(I2C1_Master_Write(0x42, tx, length) == I2C1_RESULT_BUSY);
        memset(tx, 0, sizeof(tx));
        CHECK(I2C1_Master_GetLog(&test_record) == 1);
        CHECK(test_record.direction == I2C_LOG_TX_SUBMIT && test_record.address == 0x42);
        CHECK(test_record.length == length && test_record.captured_length == length && test_record.flags == 0);
        for (index = 0; index < length; index++) { CHECK(test_record.bytes[index] == (unsigned char)(0x30U + index)); }
        CHECK(I2C1_Master_GetLog(&test_record) == 0);

        init();
        CHECK(I2C1_Master_Read(0x42, rx, length) == I2C1_RESULT_BUSY);
        CHECK(I2C1_Master_GetLog(&test_record) == 0);
        irq(1, 0x08, 0); irq(1, 0x40, 0);
        for (index = 0; index < length; index++)
        {
            CHECK(I2C1_Master_GetLog(&test_record) == 0);
            irq(1, (unsigned char)((index + 1U == length) ? 0x58 : 0x50), (unsigned char)(0x80U + index));
        }
        I2C1_Master_Service();
        CHECK(I2C1_Master_Status() == I2C1_RESULT_BUSY);
        CHECK(I2C1_Master_GetLog(&test_record) == 1 && test_record.direction == I2C_LOG_RX_COMPLETE);
        CHECK(test_record.length == length && test_record.captured_length == length);
        memset(rx, 0xEE, sizeof(rx));
        for (index = 0; index < length; index++) { CHECK(test_record.bytes[index] == (unsigned char)(0x80U + index)); }
        STO1 = 0; I2C1_Master_Service();
        CHECK(I2C1_Master_GetLog(&test_record) == 0);
    }
    init();
    CHECK(I2C1_Master_Read(0x42, rx, 8) == I2C1_RESULT_BUSY);
    irq(1, 0x08, 0); irq(1, 0x40, 0); irq(1, 0x50, 0xAA); irq(1, 0x00, 0);
    STO1 = 0; I2C1_Master_Service();
    CHECK(I2C1_Master_GetLog(&test_record) == 0);
    puts("PASS master TX snapshots and RX publication only after all bytes; partial RX is not dumped");
}

static void slave_logs(void)
{
    unsigned int index;

    init();
    irq(0, 0x60, 0); irq(0, 0x80, 0x11);
    CHECK(I2C0_Slave_GetLog(&test_record) == 0);
    irq(0, 0x80, 0x22); irq(0, 0xA0, 0);
    CHECK(I2C0_Slave_GetLog(&test_record) == 1 && test_record.direction == I2C_LOG_RX_COMPLETE);
    CHECK(test_record.length == 2 && test_record.bytes[0] == 0x11 && test_record.bytes[1] == 0x22);
    irq(0, 0xA8, 0);
    for (index = 0; index < 15U; index++)
    {
        CHECK(I2C0_Slave_GetLog(&test_record) == 0);
        irq(0, 0xB8, 0xEE);
    }
    CHECK(I2C0_Slave_GetLog(&test_record) == 0);
    irq(0, 0xC0, 0xEE);
    slave_write(0x99);
    CHECK(I2C0_Slave_GetLog(&test_record) == 1 && test_record.direction == I2C_LOG_TX_COMPLETE);
    CHECK(test_record.length == 16 && test_record.captured_length == 16 && test_record.flags == 0);
    CHECK(test_record.bytes[0] == 0x11 && test_record.bytes[1] == 0x22);
    for (index = 2; index < 16U; index++) { CHECK(test_record.bytes[index] == 0xFF); }
    CHECK(I2C0_Slave_GetLog(&test_record) == 1 && test_record.bytes[0] == 0x99);
    CHECK(I2C0_Slave_GetLog(&test_record) == 0);

    init(); irq(0, 0x60, 0); irq(0, 0x80, 0x77);
    I2C0_Slave_RequestRecovery();
    CHECK(I2C0_Slave_GetLog(&test_record) == 0);
    init(); irq(0, 0xA8, 0);
    for (index = 0; index < 299U; index++) { irq(0, 0xB8, 0xEE); }
    irq(0, 0xC0, 0xEE);
    CHECK(I2C0_Slave_GetLog(&test_record) == 1);
    CHECK(test_record.length == 255 && test_record.captured_length == 37);
    CHECK(test_record.flags == (I2C_LOG_TRUNCATED | I2C_LOG_COUNT_SATURATED));
    for (index = 0; index < 37U; index++) { CHECK(test_record.bytes[index] == (index < 16U ? 0xA0U + index : 0xFFU)); }
    puts("PASS slave complete RX/TX data, immutable history, FF tail and explicit oversized-read truncation");
}

static void queues(void)
{
    unsigned int index;
    unsigned char slot;

    init();
    for (index = 0; index < 300U; index++) { slave_write((unsigned char)index); }
    CHECK(I2C0_Slave_GetLogDropped() == 255 && I2C0_Slave_GetLogDropped() == 0);
    for (slot = 0; slot < DEMO_I2C_LOG_DEPTH; slot++)
    {
        CHECK(I2C0_Slave_GetLog(&test_record) == 1 && test_record.bytes[0] == slot);
    }
    CHECK(I2C0_Slave_GetLog(&test_record) == 0);
    for (index = 0; index < 300U; index++)
    {
        slave_write((unsigned char)index);
        CHECK(I2C0_Slave_GetLog(&test_record) == 1 && test_record.bytes[0] == (unsigned char)index);
    }
    EIE0 = 0; EA = 0;
    CHECK(I2C0_Slave_GetLogDropped() == 0 && EIE0 == 0 && EA == 0);
    EA = 1;

    init();
    for (slot = 0; slot < DEMO_I2C_LOG_DEPTH + 1U; slot++)
    {
        tx[0] = slot;
        CHECK(I2C1_Master_Write(0x42, tx, 1) == I2C1_RESULT_BUSY);
        irq(1, 0x08, 0); irq(1, 0x18, 0); irq(1, 0x28, 0);
        STO1 = 0; I2C1_Master_Service();
    }
    CHECK(I2C1_Master_GetLogDropped() == 1 && I2C1_Master_GetLogDropped() == 0);
    for (slot = 0; slot < DEMO_I2C_LOG_DEPTH; slot++)
    {
        CHECK(I2C1_Master_GetLog(&test_record) == 1 && test_record.bytes[0] == slot);
    }
    CHECK(I2C1_Master_GetLog(&test_record) == 0);
    puts("PASS log FIFO order/wrap, overflow reporting and IRQ/EA preservation without protocol blocking");
}

static void format_rows(void)
{
    static const char golden[] =
        "I2C1 TX submit addr7=0x42 bytes=17\r\n"
        "00 01 02 03 04 05 06 07\r\n"
        "08 09 0A 0B 0C 0D 0E 0F\r\n"
        "10\r\n";
    unsigned char length;
    unsigned char index;
    unsigned int rows;
    unsigned int bytes;
    const char *line;
    const char *end;

    test_record.direction = I2C_LOG_TX_SUBMIT; test_record.address = 0x42; test_record.flags = 0;
    for (index = 0; index < 37U; index++) { test_record.bytes[index] = index; }
    test_record.length = 17; test_record.captured_length = 17;
    output_size = 0; output[0] = 0;
    I2C_Log_Print(1, &test_record);
    CHECK(strcmp(output, golden) == 0);
    for (length = 0; length <= 37U; length++)
    {
        test_record.length = length; test_record.captured_length = length;
        output_size = 0; output[0] = 0;
        I2C_Log_Print(1, &test_record);
        line = strstr(output, "\r\n"); CHECK(line != 0); line += 2; rows = 0; bytes = 0;
        while (*line)
        {
            end = strstr(line, "\r\n"); CHECK(end != 0);
            CHECK(end - line <= 23 && (end - line + 1) % 3 == 0);
            bytes += (unsigned int)(end - line + 1) / 3U;
            if ((unsigned int)length > (rows + 1U) * 8U) { CHECK(end - line == 23); }
            rows++; line = end + 2;
        }
        CHECK(rows == (length + 7U) / 8U);
        CHECK(bytes == length);
    }
    test_record.direction = I2C_LOG_TX_COMPLETE; test_record.length = 255; test_record.captured_length = 37;
    test_record.flags = I2C_LOG_TRUNCATED | I2C_LOG_COUNT_SATURATED;
    output_size = 0; output[0] = 0; I2C_Log_Print(0, &test_record);
    CHECK(strstr(output, "TX complete addr7=0x42 bytes>=255 captured=37 TRUNCATED\r\n") != 0);
    output_size = 0; output[0] = 0; I2C_Log_PrintDropped(0, 255);
    CHECK(strcmp(output, "I2C0 LOG dropped>=255 records\r\n") == 0);
    puts("PASS actual formatter: golden HEX, zero/8-byte boundaries through37 bytes and overflow labels");
}

unsigned long run_log_tests(void)
{
    master_logs();
    slave_logs();
    queues();
    format_rows();
    printf("PASS I2C LOG: %lu checks\n", checks);
    return checks;
}
