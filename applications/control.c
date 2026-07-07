#include "control.h"
#include "potconfig.h"
#include "potsensor.h"
#include <rtdevice.h>
#include <board.h>

static int g_soil_min = 45;
static int g_light_threshold = DEFAULT_LIGHT_THRESHOLD;
static rt_bool_t g_pump_on = RT_FALSE;
static rt_bool_t g_has_watered = RT_FALSE;
static rt_tick_t g_pump_start = 0;
static rt_tick_t g_last_pump_stop = 0;
static rt_bool_t g_lamp_on = RT_FALSE;

/* ---------- 水泵/补光灯硬件操作 ---------- */
static void pump_set(rt_bool_t on) {
    g_pump_on = on;
    rt_pin_write(PUMP_PIN, on ? PUMP_ON_LEVEL : PUMP_OFF_LEVEL);
}

static void lamp_set(rt_bool_t on) {
    g_lamp_on = on;
    rt_pin_write(LIGHT_LAMP_PIN, on ? LAMP_ON_LEVEL : LAMP_OFF_LEVEL);
}

/* ---------- 外部设置阈值 ---------- */
void control_set_thresholds(int soil_min, int light_lux) {
    g_soil_min = soil_min;
    g_light_threshold = light_lux;
}

/* ---------- 控制更新 ---------- */
void control_update(void) {
    const sensor_value_t *s = sensor_get_values();
    rt_tick_t now = rt_tick_get();

    // 补光灯控制
    if (s->light_ok) {
        if (s->light_lux < g_light_threshold && !g_lamp_on) {
            lamp_set(RT_TRUE);
            rt_kprintf("control: light low (%d lux), lamp ON\n", s->light_lux);
        } else if (s->light_lux >= (g_light_threshold + LIGHT_CONTROL_HYSTERESIS) && g_lamp_on) {
            lamp_set(RT_FALSE);
            rt_kprintf("control: light sufficient (%d lux), lamp OFF\n", s->light_lux);
        }
    }

    // 水泵控制（演示模式下不动作）
#if SMART_POT_USE_SIM_DATA
    RT_UNUSED(now);
    return;
#else
    if (g_pump_on) {
        if ((rt_int32_t)(now - g_pump_start) >= rt_tick_from_millisecond(WATER_TIME_MS)) {
            pump_set(RT_FALSE);
            g_has_watered = RT_TRUE;
            g_last_pump_stop = now;
        }
        return;
    }
    if (s->adc_ok && s->soil_percent < g_soil_min &&
        (!g_has_watered || (rt_int32_t)(now - g_last_pump_stop) >= rt_tick_from_millisecond(WATER_COOLDOWN_MS))) {
        g_pump_start = now;
        pump_set(RT_TRUE);
        rt_kprintf("control: soil dry (%d%%), pump ON\n", s->soil_percent);
    }
#endif
}

/* ---------- 对外状态查询接口 ---------- */
rt_bool_t control_is_pump_on(void) {
    return g_pump_on;
}

rt_bool_t control_is_lamp_on(void) {
    return g_lamp_on;
}

/* ---------- 初始化 ---------- */
void control_init(void) {
    rt_pin_mode(PUMP_PIN, PIN_MODE_OUTPUT);
    pump_set(RT_FALSE);
    rt_pin_mode(LIGHT_LAMP_PIN, PIN_MODE_OUTPUT);
    lamp_set(RT_FALSE);
    rt_kprintf("control: initialized\n");
}

/* ========== 线程入口函数（由 main.c 创建线程时调用） ========== */
void control_thread_entry(void *param)
{
    while (1)
    {
        control_update();
        rt_thread_mdelay(CONTROL_PERIOD_MS);
    }
}
