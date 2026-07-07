#include "param_storage.h"
#include <rtthread.h>
#include <board.h>   // board.h 已包含芯片头文件和 HAL 库，无需再包含 stm32f4xx.h

#define BKP_DR_SOIL_MIN      0
#define BKP_DR_LIGHT_THRESH  1
#define BKP_DR_PLANT_INDEX   2
#define BKP_DR_MAGIC         3
#define PARAM_MAGIC          0x5A5A5A5A
#define BKP_REG_BASE         (&RTC->BKP0R)

static void bkp_enable(void)
{
    RCC->APB1ENR |= RCC_APB1ENR_PWREN;
    PWR->CR |= PWR_CR_DBP;
    __NOP();
}

static uint32_t bkp_read_dr(uint32_t index)
{
    if (index > 19) return 0;
    return BKP_REG_BASE[index];
}

static void bkp_write_dr(uint32_t index, uint32_t data)
{
    if (index > 19) return;
    BKP_REG_BASE[index] = data;
}

void param_storage_init(void)
{
    bkp_enable();
    rt_kprintf("param: backup register storage ready\n");
}

rt_bool_t param_storage_load(saved_params_t *params)
{
    if (params == RT_NULL) return RT_FALSE;
    bkp_enable();
    if (bkp_read_dr(BKP_DR_MAGIC) != PARAM_MAGIC) {
        rt_kprintf("param: no valid saved data\n");
        return RT_FALSE;
    }
    params->soil_min_percent    = (int)bkp_read_dr(BKP_DR_SOIL_MIN);
    params->light_threshold_lux = (int)bkp_read_dr(BKP_DR_LIGHT_THRESH);
    params->plant_index         = (int)bkp_read_dr(BKP_DR_PLANT_INDEX);
    rt_kprintf("param: loaded (soil=%d%%, light=%d lux, plant=%d)\n",
               params->soil_min_percent, params->light_threshold_lux, params->plant_index);
    return RT_TRUE;
}

void param_storage_save(const saved_params_t *params)
{
    if (params == RT_NULL) return;
    bkp_enable();
    bkp_write_dr(BKP_DR_SOIL_MIN,      (uint32_t)params->soil_min_percent);
    bkp_write_dr(BKP_DR_LIGHT_THRESH,  (uint32_t)params->light_threshold_lux);
    bkp_write_dr(BKP_DR_PLANT_INDEX,   (uint32_t)params->plant_index);
    bkp_write_dr(BKP_DR_MAGIC,         PARAM_MAGIC);
    rt_kprintf("param: saved (soil=%d%%, light=%d lux, plant=%d)\n",
               params->soil_min_percent, params->light_threshold_lux, params->plant_index);
}
