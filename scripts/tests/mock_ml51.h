#ifndef MOCK_ML51_H
#define MOCK_ML51_H

/* Host model: no pin timing, C51 ABI, silicon or hardware interrupt execution. */
#define xdata
#define code
void Mock_I2C_LineWrite(unsigned char port, unsigned char line, unsigned char release);
unsigned char Mock_I2C_LineRead(unsigned char port, unsigned char line);
void Mock_I2C_ResetLines(void);
extern unsigned char mock_i2c_gpio, mock_i2c_scl_rises, mock_i2c_release_after;
extern unsigned char mock_i2c_slave_low_writes, mock_i2c_latch[2][2];
#define I2C_BUS1_SCL_READ() Mock_I2C_LineRead(1, 0)
#define I2C_BUS1_SDA_READ() Mock_I2C_LineRead(1, 1)
#define I2C_BUS1_SCL_RELEASE() Mock_I2C_LineWrite(1, 0, 1)
#define I2C_BUS1_SDA_RELEASE() Mock_I2C_LineWrite(1, 1, 1)
#define I2C_BUS1_SCL_LOW() Mock_I2C_LineWrite(1, 0, 0)
#define I2C_BUS1_SDA_LOW() Mock_I2C_LineWrite(1, 1, 0)
#define I2C_BUS0_SCL_READ() Mock_I2C_LineRead(0, 0)
#define I2C_BUS0_SDA_READ() Mock_I2C_LineRead(0, 1)
#define I2C_BUS0_SCL_RELEASE() Mock_I2C_LineWrite(0, 0, 1)
#define I2C_BUS0_SDA_RELEASE() Mock_I2C_LineWrite(0, 1, 1)
typedef union
{
    unsigned char value;
    struct
    {
        unsigned char b0:1;
        unsigned char b1:1;
        unsigned char b2:1;
        unsigned char b3:1;
        unsigned char b4:1;
        unsigned char b5:1;
        unsigned char b6:1;
        unsigned char b7:1;
    } bits;
} MOCK_SFR_T;

extern volatile MOCK_SFR_T model_con0, model_con1;
extern volatile unsigned char SFRS, P1S, P2S, P4S, P14, P15, P24, P25, P40, P41;
extern volatile unsigned char I2C0TOC, I2C1TOC, I2C1CLK;
extern volatile unsigned char I2C0ADDR0, I2C0ADDR1, I2C0ADDR2, I2C0ADDR3, I2C0ADDRM;
extern volatile unsigned char EIE0, EIE1, EA, TR0, ET0;
extern volatile unsigned char I2C0STAT, I2C1STAT, I2C0DAT, I2C1DAT;
#define I2C0CON model_con0.value
#define I2C1CON model_con1.value
#define AA0 model_con0.bits.b2
#define SI0 model_con0.bits.b3
#define STO0 model_con0.bits.b4
#define STA0 model_con0.bits.b5
#define AA1 model_con1.bits.b2
#define SI1 model_con1.bits.b3
#define STO1 model_con1.bits.b4
#define STA1 model_con1.bits.b5
#define MFP_P14_I2C1_SCL (mock_i2c_gpio = 0)
#define MFP_P15_I2C1_SDA (mock_i2c_gpio = 0)
#define MFP_P14_GPIO (mock_i2c_gpio = 1)
#define MFP_P15_GPIO (mock_i2c_gpio = 1)
#define MFP_P40_I2C0_SDA ((void)0)
#define MFP_P41_I2C0_SCL ((void)0)
#define P14_OPENDRAIN_MODE ((void)0)
#define P15_OPENDRAIN_MODE ((void)0)
#define P40_OPENDRAIN_MODE ((void)0)
#define P41_OPENDRAIN_MODE ((void)0)
#define set_EIE0_EI2C0 EIE0 |= 0x01
#define set_EIE1_EI2C1 EIE1 |= 0x20
#define _push_(reg) unsigned char saved_##reg = reg
#define _pop_(reg) reg = saved_##reg

extern volatile unsigned char ADCCON0, ADCCON1, ADCCON2, ADCSR;
extern volatile unsigned char ADCBAL, ADCBAH, ADCSN, EADC;
extern volatile unsigned char ADCRH, ADCRL;
extern volatile unsigned char P2M1, P2M2, P3M1, P3M2, AINDIDS0, VRFCON, TA;
#define MFP_P25_ADC_CH0 ((void)0)
#define MFP_P24_ADC_CH1 ((void)0)
#define MFP_P23_ADC_CH2 ((void)0)
#define MFP_P22_ADC_CH3 ((void)0)
#define MFP_P21_ADC_CH4 ((void)0)
#define MFP_P20_ADC_CH5 ((void)0)
#define MFP_P31_ADC_CH6 ((void)0)
#define MFP_P32_ADC_CH7 ((void)0)
#define P31_INPUT_MODE do { P3M1 |= 2; P3M2 &= 0xFD; } while (0)
unsigned int READ_BANDGAP(void);

#endif
