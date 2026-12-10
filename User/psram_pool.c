/**
 * @file psram_pool.c
 * @brief CH32V467RET 内置 4MB PSRAM 初始化与自检（LVGL 池使用）。
 * @author xemowo (xemowo@qq.com)
 * @version 0.1.1
 * @date 2026-12-10
 *
 * @copyright Copyright (c) 2026
 */

/*
 *@Note
 * PSRAM 内存映射在 0x80000000，控制器寄存器在 0x40024400。
 * 初始化参数来自 WCH EVT/EXAM/PSRAM（4MB RET 版本，200MHz 档）。
 * 本文件只负责上电初始化和读写自检；LVGL 通过 LV_MEM_ADR 直接使用
 * 0x80000000 起的 PSRAM 作为对象池。
 */

#include "psram_pool.h"
#include "ch32v4x7_psram.h"
#include "ch32v4x7_pwr.h"
#include "debug.h"

#define PSRAM_BASE_ADDR       0x80000000U
#define PSRAM_TOTAL_BYTES     (4U * 1024U * 1024U)
#define PSRAM_POOL_TEST_BYTES (512U * 1024U)

#define PSRAM_WR_FREQ_200M    0x01U
#define PSRAM_RD_FREQ_200M    0x04U
#define PSRAM_LATENCY_200M    0x07U
#define PSRAM_MR_WRITE_CMD    ((uint8_t)((PSRAM->CMD1_CFG >> 8) & 0xFFU))

#define PSRAM_BUSY_TIMEOUT    2000000U

/*********************************************************************
 * @fn      psram_wait_busy
 *
 * @brief   等待 PSRAM 状态机空闲（带超时）。
 *
 * @return  1=空闲 0=超时
 */
static uint8_t psram_wait_busy(void)
{
    uint32_t timeout = PSRAM_BUSY_TIMEOUT;

    while((PSRAM->ADDR & PSRAM_BUSY) != 0U)
    {
        if(--timeout == 0U)
        {
            return 0U;
        }
    }
    return 1U;
}

/*********************************************************************
 * @fn      psram_wait_idle
 *
 * @brief   等待 PSRAM 控制器状态机回到空闲。
 */
static void psram_wait_idle(void)
{
    uint32_t timeout = PSRAM_BUSY_TIMEOUT;

    while(((PSRAM->STATUS & PSRAM_STATE) != Idle_state) && (--timeout != 0U))
    {
    }
}

/*********************************************************************
 * @fn      psram_read_reg
 *
 * @brief   读取 PSRAM 模式寄存器。
 *
 * @param[in] addr 模式寄存器号（MR0/MR4...）
 *
 * @return  寄存器值，超时返回 0xFFFFFFFF
 */
static uint32_t psram_read_reg(uint32_t addr)
{
    if(!psram_wait_busy())
    {
        return 0xFFFFFFFFU;
    }

    PSRAM_Set_MR_ADDR(addr);
    PSRAM_Set_CMD((uint8_t)(PSRAM->CMD1_CFG & 0xFFU));
    PSRAM_Set_Busy(ENABLE);
    PSRAM_Set_MW(DISABLE);
    if(!psram_wait_busy())
    {
        return 0xFFFFFFFFU;
    }
    return PSRAM->DATA;
}

/*********************************************************************
 * @fn      psram_set_wr_latency
 *
 * @brief   写 MR4 写延迟（200MHz 档）。
 *
 * @return  1=成功 0=失败
 */
static uint8_t psram_set_wr_latency(void)
{
    if(!psram_wait_busy())
    {
        return 0U;
    }

    PSRAMSetData((uint16_t)(PSRAM_WR_FREQ_200M << 5));
    PSRAMSetWrLatency(PSRAM_LATENCY_200M);
    PSRAM_Set_MR_ADDR(0x04);
    PSRAM_Set_CMD(PSRAM_MR_WRITE_CMD);
    PSRAM_Set_Busy(ENABLE);
    PSRAM_Set_MW(ENABLE);

    return psram_wait_busy();
}

/*********************************************************************
 * @fn      psram_set_rd_latency
 *
 * @brief   写 MR0 读延迟（200MHz 档）。
 *
 * @return  1=成功 0=失败
 */
static uint8_t psram_set_rd_latency(void)
{
    if(!psram_wait_busy())
    {
        return 0U;
    }

    PSRAMSetData((uint16_t)(PSRAM_RD_FREQ_200M << 2));
    PSRAMSetRdLatency(PSRAM_LATENCY_200M);
    PSRAM_Set_MR_ADDR(0x00);
    PSRAM_Set_CMD(PSRAM_MR_WRITE_CMD);
    PSRAM_Set_Busy(ENABLE);
    PSRAM_Set_MW(ENABLE);

    return psram_wait_busy();
}

/*********************************************************************
 * @fn      psram_enable_usbhs_pll
 *
 * @brief   打开 USBHS PLL，排查 PSRAM 时钟上游是否未启动。
 */
static void psram_enable_usbhs_pll(void)
{
    uint32_t timeout = 2000000U;

    RCC->CFGR2 &= ~(RCC_USBHSPLLSRC | RCC_USBHSPLLCLK);
    RCC->CFGR2 |= (RCC_USBHSPLLSRC_HSE | RCC_USBHSPLLCLK_25M);
    RCC->CTLR |= RCC_USBHSPLLON;

    while(((RCC->CTLR & RCC_USBHSPLLRDY) == 0U) && (--timeout != 0U))
    {
    }
}

/*********************************************************************
 * @fn      psram_hw_init
 *
 * @brief   按 WCH EVT 4MB/200MHz 参数初始化 PSRAM 控制器。
 *
 * @return  1=成功 0=失败
 */
static uint8_t psram_hw_init(void)
{
    PSRAMInitTypeDef psram = {0};
    PSRAMTimingInitTypeDef timing = {0};

    RCC_PB1PeriphClockCmd(RCC_PB1Periph_PWR, ENABLE);
    PWR_VDD18Cmd(ENABLE);
    PWR_VDD18LevelConfig(PWR_VDD18_Level1);
    Delay_Ms(2);

    RCC_HBPeriphClockCmd(RCC_HBPeriph_PSRAM, ENABLE);
    printf("PSRAM CLK1 HBPCENR=%08x\r\n", (unsigned)RCC->HBPCENR);
    RCC->HBPCENR |= (1U << 4);
    printf("PSRAM CLK2 HBPCENR=%08x\r\n", (unsigned)RCC->HBPCENR);

    /* 对照测试：HBPCENR 其它位能不能写（DMA1 bit0） */
    RCC->HBPCENR |= (1U << 0);
    printf("PSRAM HBPCENR TEST bit0=%08x\r\n", (unsigned)RCC->HBPCENR);
    RCC->HBPCENR &= ~(1U << 0);

    if((RCC->HBPCENR & (1U << 4)) == 0U)
    {
        /* PSRAM 时钟门控没置上：试一下 USBHS PLL（PSRAM 时钟树的上游） */
        psram_enable_usbhs_pll();
        RCC->HBPCENR |= (1U << 4);
        printf("PSRAM CLK3 CTLR=%08x HBPCENR=%08x\r\n",
               (unsigned)RCC->CTLR, (unsigned)RCC->HBPCENR);
    }

    PSRAMDeInit();
    RCC_HBPeriphClockCmd(RCC_HBPeriph_PSRAM, ENABLE);
    RCC->HBPCENR |= (1U << 4);
    Delay_Ms(1);
    printf("PSRAM CLK4 HBPCENR=%08x\r\n", (unsigned)RCC->HBPCENR);

    printf("PSRAM SYS RCC=%08x CFGR0=%08x CFGR2=%08x HBPCENR=%08x HBRSTR=%08x PWR=%08x\r\n",
           (unsigned)RCC->CTLR, (unsigned)RCC->CFGR0, (unsigned)RCC->CFGR2,
           (unsigned)RCC->HBPCENR, (unsigned)RCC->HBRSTR, (unsigned)PWR->CTLR);
    printf("PSRAM PRE ctlr=%08x tim=%08x lat=%08x cmd0=%08x cmd1=%08x\r\n",
           (unsigned)PSRAM->CTLR, (unsigned)PSRAM->TIMING,
           (unsigned)PSRAM->LATENCY, (unsigned)PSRAM->CMD0_CFG,
           (unsigned)PSRAM->CMD1_CFG);

    if((PSRAM->CTLR & 0xFFFF0000U) == 0xA0200000U)
    {
        printf("PSRAM BLOCK DEAD, enable USBHS PLL\r\n");
        psram_enable_usbhs_pll();
        RCC_HBPeriphClockCmd(RCC_HBPeriph_PSRAM, ENABLE);
        RCC->HBPCENR |= (1U << 4);
        Delay_Ms(1);
        printf("PSRAM PROBE1 RCC=%08x HBPCENR=%08x ctlr=%08x tim=%08x\r\n",
               (unsigned)RCC->CTLR, (unsigned)RCC->HBPCENR,
               (unsigned)PSRAM->CTLR, (unsigned)PSRAM->TIMING);
    }

    timing.PSRAM_trc   = 0x14;
    timing.PSRAM_tcph  = 0x0C;
    timing.PSRAM_txlpd = 0x07;

    psram.PSRAM_cfifo     = PSRAM_CFIFO_BTWWRRD;
    psram.PSRAM_cap_cfg   = PSRAM_CAPCFG_32M;      /* RET6: 4MB */
    psram.PSRAM_exti_lpmd = PSRAM_EXIT_LPMD;
    psram.PSRAMTimingStruct = &timing;

    PSRAMInit(&psram);
    Delay_Ms(1);
    printf("PSRAM POST ctlr=%08x tim=%08x\r\n",
           (unsigned)PSRAM->CTLR, (unsigned)PSRAM->TIMING);

    if(!psram_set_wr_latency())
    {
        return 0U;
    }
    if(!psram_set_rd_latency())
    {
        return 0U;
    }

    printf("PSRAM REG ctlr=%08x tim=%08x lat=%08x cmd1=%08x\r\n",
           (unsigned)PSRAM->CTLR, (unsigned)PSRAM->TIMING,
           (unsigned)PSRAM->LATENCY, (unsigned)PSRAM->CMD1_CFG);
    printf("PSRAM MR0=%04x MR4=%04x\r\n",
           (unsigned)psram_read_reg(0x00), (unsigned)psram_read_reg(0x04));
    return 1U;
}

/*********************************************************************
 * @fn      psram_test_region
 *
 * @brief   对一段 PSRAM 做两轮写读比对。
 *
 * @param[in] base  起始地址
 * @param[in] words 32 位字数
 *
 * @return  1=通过 0=失败
 */
static uint8_t psram_test_region(uint32_t base, uint32_t words)
{
    volatile uint32_t *p = (volatile uint32_t *)base;
    uint32_t i;
    uint32_t expect;

    for(i = 0U; i < words; i++)
    {
        expect = (base + i * 4U) ^ 0x5A5AA5A5U;
        p[i] = expect;
    }
    __asm volatile("fence" ::: "memory");
    psram_wait_idle();

    for(i = 0U; i < words; i++)
    {
        expect = (base + i * 4U) ^ 0x5A5AA5A5U;
        if(p[i] != expect)
        {
            printf("PSRAM MISMATCH base=%08x i=%u exp=%08x got=%08x\r\n",
                   (unsigned)base, (unsigned)i, (unsigned)expect,
                   (unsigned)p[i]);
            return 0U;
        }
    }

    for(i = 0U; i < words; i++)
    {
        expect = ~((base + i * 4U) ^ 0xA5A55A5AU);
        p[i] = expect;
    }
    __asm volatile("fence" ::: "memory");
    psram_wait_idle();

    for(i = 0U; i < words; i++)
    {
        expect = ~((base + i * 4U) ^ 0xA5A55A5AU);
        if(p[i] != expect)
        {
            printf("PSRAM MISMATCH2 base=%08x i=%u exp=%08x got=%08x\r\n",
                   (unsigned)base, (unsigned)i, (unsigned)expect,
                   (unsigned)p[i]);
            return 0U;
        }
    }

    return 1U;
}

/*********************************************************************
 * @fn      PSRAM_InitAndTest
 *
 * @brief   初始化 PSRAM，并在 0/1MB/2MB/4MB 尾部做读写自检。
 *
 * @return  1=可用 0=失败
 */
uint8_t PSRAM_InitAndTest(void)
{
    printf("PSRAM init 4MB...\r\n");

    if(!psram_hw_init())
    {
        printf("PSRAM INIT FAIL\r\n");
        return 0U;
    }

    if(!psram_test_region(PSRAM_BASE_ADDR, PSRAM_POOL_TEST_BYTES / 4U) ||
       !psram_test_region(PSRAM_BASE_ADDR + 0x00100000U, 256U) ||
       !psram_test_region(PSRAM_BASE_ADDR + 0x00200000U, 256U) ||
       !psram_test_region(PSRAM_BASE_ADDR + PSRAM_TOTAL_BYTES - 0x400U, 256U))
    {
        printf("PSRAM TEST FAIL\r\n");
        return 0U;
    }

    printf("PSRAM OK 4MB\r\n");
    return 1U;
}
