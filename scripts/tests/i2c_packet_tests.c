#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ML51.h"
#include "I2C_master_driver.h"
#include "i2c_master_demo.h"

static unsigned long checks;
static unsigned char payload[33];
static unsigned char response[38];
static unsigned char expected[37];
static unsigned char received[38];
void I2C1_ISR(void);

#define CHECK(condition) do { checks++; if (!(condition)) { \
    printf("FAIL packet line %u: %s\n", (unsigned int)__LINE__, #condition); exit(1); \
    } } while (0)

static void init(void)
{
    Mock_I2C_ResetLines();
    EA = 1;
    TR0 = 1;
    ET0 = 1;
    I2C_Master_Init();
    I2C_Master_Demo_Init();
    memset(received, 0xEE, sizeof(received));
}

static void irq(unsigned char status, unsigned char value)
{
    SFRS = 2;
    I2C1STAT = status;
    I2C1DAT = value;
    SI1 = 1;
    I2C1_ISR();
    CHECK(SFRS == 2 && SI1 == 0);
}

static void ticks(unsigned short count)
{
    while (count != 0U)
    {
        I2C_Master_Tick1ms();
        count--;
    }
}

static void write_frame(const unsigned char *frame, unsigned char length)
{
    unsigned char index;

    irq(0x08, 0);
    CHECK(I2C1DAT == 0x84);
    irq(0x18, 0);
    for (index = 0; index < length; index++)
    {
        CHECK(I2C1DAT == frame[index]);
        irq(0x28, 0);
    }
    CHECK(STO1 == 1 && STA1 == 0);
}

static void stop(void)
{
    CHECK(STO1 == 1);
    I2C_Master_Service();
    CHECK(I2C_Master_Status() == I2C1_RESULT_BUSY);
    STO1 = 0;
    I2C_Master_Service();
}

static void read_frame(const unsigned char *frame, unsigned char length)
{
    unsigned char index;

    CHECK(STA1 == 1 && STO1 == 0);
    irq(0x08, 0);
    CHECK(I2C1DAT == 0x85);
    irq(0x40, 0);
    for (index = 0; index < length; index++)
    {
        CHECK(AA1 == (index < length - 1U));
        irq((unsigned char)((index == length - 1U) ? 0x58 : 0x50), frame[index]);
    }
    stop();
}

static void query_start(unsigned char reg, unsigned char rx_length)
{
    unsigned char query[5];

    query[0] = 0x5A;
    query[1] = reg;
    query[2] = 0;
    query[3] = reg;
    query[4] = 0xA5;
    CHECK(I2C_Master_WriteThenReadPacket(0x42, reg, received + 1, rx_length) == I2C1_RESULT_BUSY);
    write_frame(query, 5);
    stop();
    CHECK(I2C1_Master_Status() == I2C1_RESULT_OK && STA1 == 0);
    CHECK(I2C_Master_Status() == I2C1_RESULT_BUSY);
    CHECK(I2C_Master_TxCount() == 5);
    ticks(1);
    I2C_Master_Service();
    CHECK(I2C1_Master_Status() == I2C1_RESULT_BUSY);
}

static void packet_lengths(void)
{
    unsigned char length;
    unsigned char index;
    unsigned int checksum;

    for (length = 0; length <= 32U; length++)
    {
        init();
        expected[0] = 0x5A;
        expected[1] = 0x30;
        expected[2] = length;
        for (index = 0; index < length; index++)
        {
            payload[index] = index;
            expected[index + 3U] = index;
        }
        checksum = 0x30U + length + (unsigned int)length * (length - 1U) / 2U;
        expected[length + 3U] = (unsigned char)checksum;
        expected[length + 4U] = 0xA5;
        CHECK(I2C_Master_SendWriteOnlyPacket(0x42, 0x30, payload, length) == I2C1_RESULT_BUSY);
        memset(payload, 0xFF, sizeof(payload));
        CHECK(I2C_Master_WriteThenReadPacket(0x42, 0x40, received, 8) == I2C1_RESULT_IN_USE);
        write_frame(expected, (unsigned char)(length + 5U));
        stop();
        CHECK(I2C_Master_Status() == I2C1_RESULT_OK);
        CHECK(I2C_Master_TxCount() == length + 5U && I2C_Master_RxCount() == 0);

        init();
        response[0] = 0x41;
        response[1] = length;
        for (index = 0; index < length; index++) { response[index + 2U] = index; }
        response[length + 2U] = (unsigned char)(checksum + 0x11U);
        response[length + 3U] = 0xA5;
        query_start(0x40, (unsigned char)(length + 4U));
        read_frame(response, (unsigned char)(length + 4U));
        CHECK(I2C_Master_Status() == I2C1_RESULT_OK);
        CHECK(I2C_Master_RxCount() == length + 4U);
        CHECK(received[0] == 0xEE && received[length + 5U] == 0xEE);
        CHECK(memcmp(received + 1, response, length + 4U) == 0);
    }
    puts("PASS packet payload 0..32, exact frames, TX copy, RX sentinels and fresh START after STOP");
}

static void packet_validation(void)
{
    static const unsigned char valid[8] = {0x41, 0x04, 0x10, 0x20, 0x30, 0x40, 0xE5, 0xA5};
    I2C_MASTER_PACKET_TRANSFER_T transfer;
    unsigned char mutation;
    unsigned char status;

    init();
    CHECK(I2C_Master_Transfer(0) == I2C1_RESULT_INVALID);
    CHECK(I2C_Master_SendWriteOnlyPacket(0x07, 0x30, 0, 0) == I2C1_RESULT_INVALID);
    CHECK(I2C_Master_SendWriteOnlyPacket(0x78, 0x30, 0, 0) == I2C1_RESULT_INVALID);
    CHECK(I2C_Master_SendWriteOnlyPacket(0x42, 0x31, 0, 0) == I2C1_RESULT_INVALID);
    CHECK(I2C_Master_SendWriteOnlyPacket(0x42, 0x30, payload, 33) == I2C1_RESULT_INVALID);
    CHECK(I2C_Master_SendWriteOnlyPacket(0x42, 0x30, 0, 1) == I2C1_RESULT_INVALID);
    CHECK(I2C_Master_WriteThenReadPacket(0x42, 0x40, 0, 8) == I2C1_RESULT_INVALID);
    CHECK(I2C_Master_WriteThenReadPacket(0x42, 0x40, received, 3) == I2C1_RESULT_INVALID);
    CHECK(I2C_Master_WriteThenReadPacket(0x42, 0x40, received, 37) == I2C1_RESULT_INVALID);
    CHECK(I2C_Master_Status() == I2C1_RESULT_IDLE && STA1 == 0);
    transfer.device_addr = 0x42;
    transfer.write_reg_addr = 0x40;
    transfer.tx_payload = 0;
    transfer.tx_payload_len = 0;
    transfer.is_write_then_read = 2;
    transfer.read_delay_ms = 3;
    transfer.rx_buf = received + 1;
    transfer.rx_len = 8;
    CHECK(I2C_Master_Transfer(&transfer) == I2C1_RESULT_INVALID);
    transfer.is_write_then_read = 1;
    CHECK(I2C_Master_Transfer(&transfer) == I2C1_RESULT_BUSY);
    memset(&transfer, 0xCC, sizeof(transfer));
    expected[0] = 0x5A; expected[1] = 0x40; expected[2] = 0; expected[3] = 0x40; expected[4] = 0xA5;
    write_frame(expected, 5);
    stop();
    ticks(2);
    I2C_Master_Service();
    CHECK(I2C1_Master_Status() == I2C1_RESULT_OK && STA1 == 0);
    ticks(1);
    I2C_Master_Service();
    read_frame(valid, 8);
    CHECK(I2C_Master_Status() == I2C1_RESULT_OK);

    for (mutation = 0; mutation < 4U; mutation++)
    {
        init();
        memcpy(response, valid, 8);
        response[(mutation == 0U) ? 0U : (mutation == 1U) ? 1U : (mutation == 2U) ? 7U : 6U] ^= 1;
        query_start(0x40, 8);
        read_frame(response, 8);
        status = I2C_Master_Status();
        if (mutation < 3U) { CHECK(status == I2C_MASTER_RESULT_FRAME_ERROR); }
#if I2C_MASTER_RX_CHECKSUM_ENABLE
        else { CHECK(status == I2C_MASTER_RESULT_CHECKSUM_ERROR); }
#else
        else { CHECK(status == I2C1_RESULT_OK); }
#endif
        ticks(1000);
        I2C_Master_Service();
        CHECK(STA1 == 0 && I2C_Master_Status() == status);
        CHECK(I2C_Master_SendWriteOnlyPacket(0x42, 0x30, 0, 33) == I2C1_RESULT_INVALID);
        CHECK(I2C_Master_Status() == status);
    }
    puts("PASS packet argument rejection, descriptor lifetime, delayed read, register/length/tail/checksum checks");
}

static void packet_failures(void)
{
    unsigned char fault;
    unsigned char status;

    for (fault = 0; fault < 4U; fault++)
    {
        init();
        CHECK(I2C_Master_WriteThenReadPacket(0x42, 0x40, received, 8) == I2C1_RESULT_BUSY);
        if (fault == 0U) { irq(0x08, 0); irq(0x20, 0); stop(); status = I2C1_RESULT_ADDRESS_NACK; }
        else if (fault == 1U) { irq(0x38, 0); I2C_Master_Service(); status = I2C1_RESULT_ARBITRATION_LOST; }
        else if (fault == 2U) { ticks(DEMO_TRANSFER_TIMEOUT_MS); I2C_Master_Service(); status = I2C1_RESULT_TIMEOUT; }
        else { irq(0x08, 0); irq(0x20, 0); ticks(DEMO_STOP_TIMEOUT_MS); I2C_Master_Service(); status = I2C1_RESULT_STOP_TIMEOUT; }
        CHECK(I2C_Master_Status() == status);
        ticks(1000);
        I2C_Master_Service();
        CHECK(STA1 == 0 && I2C_Master_Status() == status);
    }
    init();
    query_start(0x40, 8);
    irq(0x08, 0); irq(0x48, 0); stop();
    CHECK(I2C_Master_Status() == I2C1_RESULT_ADDRESS_NACK && I2C_Master_TxCount() == 5);
    init();
    CHECK(I2C1_Master_Read(0x42, received, 8) == I2C1_RESULT_BUSY);
    CHECK(I2C_Master_SendWriteOnlyPacket(0x42, 0x30, payload, 4) == I2C1_RESULT_IN_USE);
    puts("PASS packet write/read NACK, arbitration, transfer/STOP timeout and raw ownership rejection; no replay");
}

static void demo_single_shot(void)
{
    static const unsigned char first_write[9] = {0x5A,0x30,4,0x11,0x22,0x33,0,0x9A,0xA5};
    static const unsigned char second_write[9] = {0x5A,0x30,4,0x11,0x22,0x33,1,0x9B,0xA5};
    static const unsigned char long_write[13] = {0x5A,0x50,8,8,9,10,11,12,13,14,0,0xA5,0xA5};
    static const unsigned char query_long[5] = {0x5A,0x60,0,0x60,0xA5};
    static const unsigned char query_short[5] = {0x5A,0x40,0,0x40,0xA5};
    static const unsigned char reply_short[8] = {0x41,4,0,1,2,3,0x4B,0xA5};
    const I2C_MASTER_DEMO_EVENT_T *event;
    unsigned char index;

    init(); ticks(1000);
    CHECK(I2C_Master_Demo_Service() == 0 && I2C1_Master_Status() == I2C1_RESULT_IDLE);
    CHECK(I2C_Master_Demo_Start(0) == I2C1_RESULT_INVALID);
    CHECK(I2C_Master_Demo_Start(5) == I2C1_RESULT_INVALID);
    CHECK(I2C_Master_Demo_SetAddress(0x07) == I2C1_RESULT_INVALID);
    CHECK(I2C_Master_Demo_SetAddress(0x43) == I2C1_RESULT_OK && I2C_Master_Demo_Address() == 0x43);
    CHECK(I2C_Master_Demo_SetAddress(0x42) == I2C1_RESULT_OK);
    CHECK(I2C_Master_Demo_Start(1) == I2C1_RESULT_BUSY);
    CHECK(I2C_Master_Demo_Start(2) == I2C1_RESULT_IN_USE);
    CHECK(I2C_Master_Demo_Start(1) == I2C1_RESULT_IN_USE);
    CHECK(I2C_Master_Demo_SetAddress(0x43) == I2C1_RESULT_IN_USE);
    write_frame(first_write, 9); stop();
    CHECK(I2C_Master_Demo_Start(3) == I2C1_RESULT_IN_USE);
    CHECK(I2C_Master_Demo_Service() == 1);
    event = I2C_Master_Demo_Event();
    CHECK(event->command == 1 && event->address == 0x42 && event->result == I2C1_RESULT_OK && event->tx_ack == 9);
    ticks(1000);
    CHECK(I2C_Master_Demo_Service() == 0 && I2C_Master_Demo_Active() == 0 && STA1 == 0);
    CHECK(I2C_Master_Demo_Start(1) == I2C1_RESULT_BUSY);
    write_frame(second_write, 9); stop();
    CHECK(I2C_Master_Demo_Service() == 1);
    CHECK(I2C_Master_Demo_Start(3) == I2C1_RESULT_BUSY);
    write_frame(long_write, 13); stop();
    CHECK(I2C_Master_Demo_Service() == 1);
    CHECK(I2C_Master_Demo_Start(4) == I2C1_RESULT_BUSY);
    write_frame(query_long, 5); stop(); ticks(1); I2C_Master_Service();
    response[0] = 0x61; response[1] = 16;
    for (index = 0; index < 16U; index++) { response[index + 2U] = index; }
    response[18] = 0xE9; response[19] = 0xA5;
    read_frame(response, 20);
    CHECK(I2C_Master_Demo_Service() == 1);
    CHECK(I2C_Master_Demo_Event()->command == 4 && I2C_Master_Demo_Event()->rx_count == 20);
    CHECK(I2C_Master_Demo_Start(2) == I2C1_RESULT_BUSY);
    write_frame(query_short, 5); stop(); ticks(1); I2C_Master_Service();
    read_frame(reply_short, 8);
    CHECK(I2C_Master_Demo_Service() == 1 && I2C_Master_Demo_Event()->result == I2C1_RESULT_OK);
    ticks(1000);
    CHECK(I2C_Master_Demo_Service() == 0 && I2C_Master_Demo_Active() == 0 && STA1 == 0);

    init(); CHECK(I2C_Master_Demo_Start(1) == I2C1_RESULT_BUSY);
    irq(0x08,0); irq(0x20,0); stop();
    CHECK(I2C_Master_Demo_Service() == 1 && I2C_Master_Demo_Event()->result == I2C1_RESULT_ADDRESS_NACK);
    ticks(1000);
    CHECK(I2C_Master_Demo_Service() == 0 && I2C_Master_Demo_Active() == 0 && STA1 == 0);
    init(); P15 = 0;
    CHECK(I2C_Master_Demo_Start(3) == I2C1_RESULT_BUS_NOT_IDLE);
    CHECK(I2C_Master_Demo_Service() == 0 && I2C_Master_Demo_Active() == 0);
    puts("PASS four single-shot commands, one request per key, busy rejection, no queue or timed repeat");
}

unsigned long run_packet_tests(void)
{
    packet_lengths();
    packet_validation();
    packet_failures();
    demo_single_shot();
    printf("PASS packet CHECKSUM=%u: %lu checks\n", (unsigned int)I2C_MASTER_RX_CHECKSUM_ENABLE, checks);
    return checks;
}
