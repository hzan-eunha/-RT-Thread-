#include "potsensor.h"
#include "potconfig.h"
#include <rtdevice.h>
#include <board.h>

static sensor_value_t g_sensor;
static struct rt_i2c_bus_device *g_aht_bus = RT_NULL;
static struct rt_i2c_bus_device *g_ap3216c_bus = RT_NULL;
static rt_bool_t g_aht_inited = RT_FALSE;
static rt_bool_t g_ap3216c_inited = RT_FALSE;
static rt_tick_t g_last_aht_retry_tick = 0;
static rt_tick_t g_last_ap3216c_retry_tick = 0;
static rt_bool_t g_aht_value_ready = RT_FALSE;
static rt_bool_t g_light_value_ready = RT_FALSE;
static int g_aht_fail_count = 0;
static rt_adc_device_t g_adc_dev = RT_NULL;

/* ---------- 辅助函数 ---------- */
static int clamp_int(int v, int min, int max) {
    if (v < min) return min;
    if (v > max) return max;
    return v;
}

static int smooth_limited_value(int old, int new, int max_step) {
    int diff = new - old;
    if (diff == 0) return old;
    if (diff > max_step) return old + max_step;
    if (diff < -max_step) return old - max_step;
    return old + (diff > 0 ? (diff + 1) / 2 : (diff - 1) / 2);
}

static rt_bool_t tick_elapsed(rt_tick_t now, rt_tick_t last, rt_uint32_t ms) {
    return (rt_int32_t)(now - last) >= (rt_int32_t)rt_tick_from_millisecond(ms);
}

/* ---------- I2C 底层 ---------- */
static rt_err_t i2c_write_bytes(struct rt_i2c_bus_device *bus, rt_uint8_t addr,
                                const rt_uint8_t *buf, rt_uint16_t len) {
    struct rt_i2c_msg msg = {addr, RT_I2C_WR, len, (rt_uint8_t*)buf};
    return (rt_i2c_transfer(bus, &msg, 1) == 1) ? RT_EOK : -RT_ERROR;
}

static rt_err_t i2c_read_bytes(struct rt_i2c_bus_device *bus, rt_uint8_t addr,
                               rt_uint8_t *buf, rt_uint16_t len) {
    struct rt_i2c_msg msg = {addr, RT_I2C_RD, len, buf};
    return (rt_i2c_transfer(bus, &msg, 1) == 1) ? RT_EOK : -RT_ERROR;
}

static rt_err_t i2c_read_reg(struct rt_i2c_bus_device *bus, rt_uint8_t addr,
                             rt_uint8_t reg, rt_uint8_t *buf, rt_uint16_t len) {
    struct rt_i2c_msg msgs[2];
    msgs[0].addr = addr; msgs[0].flags = RT_I2C_WR; msgs[0].len = 1; msgs[0].buf = &reg;
    msgs[1].addr = addr; msgs[1].flags = RT_I2C_RD; msgs[1].len = len; msgs[1].buf = buf;
    return (rt_i2c_transfer(bus, msgs, 2) == 2) ? RT_EOK : -RT_ERROR;
}

static rt_err_t i2c_write_reg(struct rt_i2c_bus_device *bus, rt_uint8_t addr,
                              rt_uint8_t reg, rt_uint8_t value) {
    rt_uint8_t buf[2] = {reg, value};
    return i2c_write_bytes(bus, addr, buf, 2);
}

static rt_bool_t i2c_device_probe(struct rt_i2c_bus_device *bus, rt_uint8_t addr) {
    rt_uint8_t val = 0;
    if (!bus) return RT_FALSE;
    if (addr == AP3216C_ADDR)
        return (i2c_read_reg(bus, addr, 0x00, &val, 1) == RT_EOK) ? RT_TRUE : RT_FALSE;
    return (i2c_read_bytes(bus, addr, &val, 1) == RT_EOK) ? RT_TRUE : RT_FALSE;
}

static struct rt_i2c_bus_device* find_sensor_i2c_bus(const char *pref, rt_uint8_t addr) {
    static const char *cands[] = {"i2c2", "i2c3", "i2c1", "i2c4"};
    struct rt_i2c_bus_device *bus;
    if (pref) {
        bus = rt_i2c_bus_device_find(pref);
        if (i2c_device_probe(bus, addr)) return bus;
    }
    for (rt_size_t i = 0; i < sizeof(cands)/sizeof(cands[0]); i++) {
        if (pref && rt_strcmp(pref, cands[i]) == 0) continue;
        bus = rt_i2c_bus_device_find(cands[i]);
        if (i2c_device_probe(bus, addr)) {
            rt_kprintf("sensor: 0x%02x found on %s\n", addr, cands[i]);
            return bus;
        }
    }
    if (pref) {
        bus = rt_i2c_bus_device_find(pref);
        rt_kprintf("sensor: 0x%02x no ACK on %s, keep trying\n", addr, pref);
        return bus;
    }
    return RT_NULL;
}

static void i2c_sensor_bus_unlock(rt_base_t scl, rt_base_t sda) {
    rt_pin_mode(scl, PIN_MODE_OUTPUT_OD);
    rt_pin_mode(sda, PIN_MODE_OUTPUT_OD);
    rt_pin_write(scl, PIN_HIGH); rt_pin_write(sda, PIN_HIGH);
    rt_thread_mdelay(1);
    for (int i = 0; i < 9; i++) {
        rt_pin_write(scl, PIN_LOW); rt_thread_mdelay(1);
        rt_pin_write(scl, PIN_HIGH); rt_thread_mdelay(1);
    }
    rt_pin_write(sda, PIN_HIGH);
}

static void i2c_sensor_bus_unlock_all(void) {
#ifdef BSP_USING_I2C2
    i2c_sensor_bus_unlock(BSP_I2C2_SCL_PIN, BSP_I2C2_SDA_PIN);
#endif
#ifdef BSP_USING_I2C3
    i2c_sensor_bus_unlock(BSP_I2C3_SCL_PIN, BSP_I2C3_SDA_PIN);
#endif
}

/* ---------- AHT21 ---------- */
static rt_err_t aht21_init(void) {
    rt_uint8_t status = 0, reset_cmd = 0xBA;
    rt_uint8_t normal_cmd[3] = {0xA8, 0x00, 0x00};
    rt_uint8_t init_aht21[3] = {0xBE, 0x08, 0x00};
    rt_uint8_t init_aht10[3] = {0xE1, 0x08, 0x00};
    if (!g_aht_bus) return -RT_ERROR;
    rt_thread_mdelay(120);
    for (int retry = 0; retry < 3; retry++) {
        if (i2c_read_bytes(g_aht_bus, AHT21_ADDR, &status, 1) == RT_EOK && (status & 0x08))
            return RT_EOK;
        i2c_write_bytes(g_aht_bus, AHT21_ADDR, normal_cmd, 3);
        rt_thread_mdelay(300);
        if (i2c_write_bytes(g_aht_bus, AHT21_ADDR, init_aht21, 3) == RT_EOK) {
            rt_thread_mdelay(80);
            if (i2c_read_bytes(g_aht_bus, AHT21_ADDR, &status, 1) == RT_EOK && (status & 0x08))
                return RT_EOK;
        }
        if (i2c_write_bytes(g_aht_bus, AHT21_ADDR, init_aht10, 3) == RT_EOK) {
            rt_thread_mdelay(450);
            if (i2c_read_bytes(g_aht_bus, AHT21_ADDR, &status, 1) == RT_EOK && (status & 0x08))
                return RT_EOK;
        }
        i2c_write_bytes(g_aht_bus, AHT21_ADDR, &reset_cmd, 1);
        rt_thread_mdelay(80);
    }
    return -RT_ERROR;
}

static rt_uint8_t aht21_crc8(const rt_uint8_t *data, rt_uint8_t len) {
    rt_uint8_t crc = 0xFF;
    for (rt_uint8_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (rt_uint8_t bit = 0; bit < 8; bit++) {
            if (crc & 0x80) crc = (crc << 1) ^ 0x31;
            else crc <<= 1;
        }
    }
    return crc;
}

static int median3_int(int a, int b, int c) {
    if ((a >= b && a <= c) || (a >= c && a <= b)) return a;
    if ((b >= a && b <= c) || (b >= c && b <= a)) return b;
    return c;
}

static rt_err_t aht21_read_once(int *temp, int *humi) {
    rt_uint8_t cmd[3] = {0xAC, 0x33, 0x00};
    rt_uint8_t data[7];
    if (!g_aht_bus) return -RT_ERROR;
    if (i2c_write_bytes(g_aht_bus, AHT21_ADDR, cmd, 3) != RT_EOK) return -RT_ERROR;
    rt_thread_mdelay(AHT21_MEASURE_WAIT_MS);
    for (int retry = 0; retry < AHT21_READ_RETRY; retry++) {
        rt_bool_t crc_ok = RT_FALSE;
        if (i2c_read_bytes(g_aht_bus, AHT21_ADDR, data, 7) == RT_EOK) {
            crc_ok = RT_TRUE;
            if (aht21_crc8(data, 6) != data[6]) { rt_thread_mdelay(10); continue; }
        } else if (i2c_read_bytes(g_aht_bus, AHT21_ADDR, data, 6) != RT_EOK) {
            rt_thread_mdelay(10); continue;
        }
        if (data[0] & 0x80) { rt_thread_mdelay(10); continue; }
        rt_uint32_t humi_raw = ((rt_uint32_t)data[1] << 12) | ((rt_uint32_t)data[2] << 4) | (data[3] >> 4);
        rt_uint32_t temp_raw = (((rt_uint32_t)data[3] & 0x0F) << 16) | ((rt_uint32_t)data[4] << 8) | data[5];
        int h = (int)((humi_raw * 1000U) >> 20);
        int t = (int)((temp_raw * 2000U) >> 20) - 500;
        if (h >= 0 && h <= 1000 && t >= AHT21_TEMP_MIN_X10 && t <= AHT21_TEMP_MAX_X10) {
            if (!crc_ok && g_aht_value_ready &&
                (t > g_sensor.temp_x10 + 80 || t < g_sensor.temp_x10 - 80)) {
                rt_thread_mdelay(10); continue;
            }
            *humi = h; *temp = t;
            return RT_EOK;
        }
        rt_thread_mdelay(10);
    }
    return -RT_ETIMEOUT;
}

static rt_err_t aht21_read(int *temp, int *humi) {
    int t[AHT21_SAMPLE_COUNT], h[AHT21_SAMPLE_COUNT], valid = 0;
    for (int i = 0; i < AHT21_SAMPLE_COUNT; i++) {
        if (aht21_read_once(&t[valid], &h[valid]) == RT_EOK) valid++;
        if (i + 1 < AHT21_SAMPLE_COUNT) rt_thread_mdelay(AHT21_SAMPLE_INTERVAL_MS);
    }
    if (valid == 0) return -RT_ETIMEOUT;
    if (valid == 1) { *temp = t[0]; *humi = h[0]; }
    else if (valid == 2) { *temp = (t[0]+t[1])/2; *humi = (h[0]+h[1])/2; }
    else { *temp = median3_int(t[0], t[1], t[2]); *humi = median3_int(h[0], h[1], h[2]); }
    return RT_EOK;
}

/* ---------- AP3216C ---------- */
static rt_err_t ap3216c_init(void) {
    if (!g_ap3216c_bus) return -RT_ERROR;
    if (i2c_write_reg(g_ap3216c_bus, AP3216C_ADDR, 0x00, 0x04) != RT_EOK) return -RT_ERROR;
    rt_thread_mdelay(120);
    if (i2c_write_reg(g_ap3216c_bus, AP3216C_ADDR, AP3216C_ALS_CONFIG_REG, 0x10) != RT_EOK) return -RT_ERROR;
    if (i2c_write_reg(g_ap3216c_bus, AP3216C_ADDR, 0x00, 0x03) != RT_EOK) return -RT_ERROR;
    rt_thread_mdelay(200);
    return RT_EOK;
}

static rt_err_t ap3216c_read_light(int *lux) {
    rt_uint8_t low, high;
    if (!g_ap3216c_bus) return -RT_ERROR;
    if (i2c_read_reg(g_ap3216c_bus, AP3216C_ADDR, AP3216C_ALS_DATA_L_REG, &low, 1) != RT_EOK) return -RT_ERROR;
    if (i2c_read_reg(g_ap3216c_bus, AP3216C_ADDR, AP3216C_ALS_DATA_L_REG + 1, &high, 1) != RT_EOK) return -RT_ERROR;
    rt_uint16_t raw = ((rt_uint16_t)high << 8) | low;
#if AP3216C_LIGHT_INVERTED
    raw = AP3216C_ALS_RAW_MAX - raw;
#endif
    *lux = clamp_int((int)((rt_uint32_t)raw * 788U / 10000U), 0, LIGHT_LUX_MAX_DISPLAY);
    return RT_EOK;
}

/* ---------- 土壤湿度 ADC ---------- */
static void soil_adc_gpio_init(void) {
    GPIO_InitTypeDef gpio = {0};
    __HAL_RCC_GPIOA_CLK_ENABLE();
    gpio.Pin = GPIO_PIN_0; gpio.Mode = GPIO_MODE_ANALOG; gpio.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(GPIOA, &gpio);
}

static int read_soil_adc_raw(void) {
    if (!g_adc_dev) return 0;
    int sum = 0, valid = 0;
    for (int i = 0; i < 8; i++) {
        int v = rt_adc_read(g_adc_dev, SOIL_ADC_CHANNEL);
        if (v >= 0) { sum += v; valid++; }
        rt_thread_mdelay(2);
    }
    return valid ? sum / valid : 0;
}

static int soil_adc_to_percent(int raw) {
    if (SOIL_ADC_WET_VALUE == SOIL_ADC_DRY_VALUE) return 0;
    int p;
    if (SOIL_ADC_WET_VALUE > SOIL_ADC_DRY_VALUE)
        p = (raw - SOIL_ADC_DRY_VALUE) * 100 / (SOIL_ADC_WET_VALUE - SOIL_ADC_DRY_VALUE);
    else
        p = (SOIL_ADC_DRY_VALUE - raw) * 100 / (SOIL_ADC_DRY_VALUE - SOIL_ADC_WET_VALUE);
    return clamp_int(p, 0, 100);
}

/* ---------- 传感器重试 ---------- */
static void sensors_try_init(rt_bool_t force) {
    rt_tick_t now = rt_tick_get();
    if ((force || !g_aht_inited) && (force || tick_elapsed(now, g_last_aht_retry_tick, SENSOR_REINIT_MS))) {
        g_last_aht_retry_tick = now;
        g_aht_bus = find_sensor_i2c_bus(AHT21_I2C_BUS_NAME, AHT21_ADDR);
        g_aht_inited = (aht21_init() == RT_EOK) ? RT_TRUE : RT_FALSE;
    }
    if ((force || !g_ap3216c_inited) && (force || tick_elapsed(now, g_last_ap3216c_retry_tick, SENSOR_REINIT_MS))) {
        g_last_ap3216c_retry_tick = now;
        g_ap3216c_bus = find_sensor_i2c_bus(AP3216C_I2C_BUS_NAME, AP3216C_ADDR);
        g_ap3216c_inited = (ap3216c_init() == RT_EOK) ? RT_TRUE : RT_FALSE;
    }
}

/* ---------- 对外接口 ---------- */
void sensor_init(void) {
#if SMART_POT_USE_SIM_DATA
    rt_kprintf("sensor: simulated data mode\n");
#if SMART_POT_TRY_REAL_LIGHT_IN_SIM
    g_ap3216c_bus = find_sensor_i2c_bus(AP3216C_I2C_BUS_NAME, AP3216C_ADDR);
    if (ap3216c_init() == RT_EOK)
        rt_kprintf("sensor: real AP3216C light enabled\n");
    else
        rt_kprintf("sensor: AP3216C unavailable, light falls back to demo\n");
#endif
#else
#if SMART_POT_USE_REAL_SOIL_ADC
    soil_adc_gpio_init();
    g_adc_dev = (rt_adc_device_t)rt_device_find(SOIL_ADC_DEV_NAME);
    if (g_adc_dev) rt_adc_enable(g_adc_dev, SOIL_ADC_CHANNEL);
    else rt_kprintf("sensor: ADC1 not found, enable BSP_USING_ADC1\n");
#endif
    i2c_sensor_bus_unlock_all();
    sensors_try_init(RT_TRUE);
    if (!g_aht_inited) rt_kprintf("sensor: AHT21 init failed\n");
    if (!g_ap3216c_inited) rt_kprintf("sensor: AP3216C init failed\n");
#endif
}

void sensor_read_all(void) {
#if SMART_POT_USE_SIM_DATA
    int real_light;
#if SIM_DYNAMIC_RANGE
    rt_uint32_t sec = rt_tick_get() / RT_TICK_PER_SECOND;
    int wave = (int)(sec % 20); if (wave > 10) wave = 20 - wave;
    g_sensor.temp_x10 = 240 + wave * 2;
    g_sensor.air_humi_x10 = 480 + wave * 4;
    g_sensor.light_lux = 450 + wave * 10;
    g_sensor.soil_percent = 58 + wave / 2;
    g_sensor.soil_adc_raw = 1900 + wave * 30;
#else
    g_sensor.temp_x10 = SIM_TEMP_X10;
    g_sensor.air_humi_x10 = SIM_AIR_HUMI_X10;
    g_sensor.light_lux = SIM_LIGHT_LUX;
    g_sensor.soil_percent = SIM_SOIL_PERCENT;
    g_sensor.soil_adc_raw = SIM_SOIL_ADC_RAW;
#endif
    g_sensor.aht_ok = RT_TRUE;
    g_sensor.adc_ok = RT_TRUE;
#if SMART_POT_TRY_REAL_LIGHT_IN_SIM
    if (ap3216c_read_light(&real_light) == RT_EOK)
        g_sensor.light_lux = real_light;
#endif
    g_sensor.light_ok = RT_TRUE;
#else
    int v1, v2, raw;
    sensors_try_init(RT_FALSE);
    if (g_aht_inited && aht21_read(&v1, &v2) == RT_EOK) {
        if (!g_aht_value_ready) {
            g_sensor.temp_x10 = v1; g_sensor.air_humi_x10 = v2;
            g_aht_value_ready = RT_TRUE;
        } else {
            g_sensor.temp_x10 = smooth_limited_value(g_sensor.temp_x10, v1, AHT21_TEMP_MAX_STEP_X10);
            g_sensor.air_humi_x10 = smooth_limited_value(g_sensor.air_humi_x10, v2, AHT21_HUMI_MAX_STEP_X10);
        }
        g_sensor.aht_ok = RT_TRUE;
        g_aht_fail_count = 0;
    } else {
        g_aht_fail_count++;
        if (g_aht_fail_count >= AHT21_FAIL_REINIT_COUNT) {
            g_aht_inited = RT_FALSE; g_aht_value_ready = RT_FALSE; g_sensor.aht_ok = RT_FALSE;
        }
    }
    if (g_ap3216c_inited && ap3216c_read_light(&v1) == RT_EOK) {
        if (!g_light_value_ready) {
            g_sensor.light_lux = v1; g_light_value_ready = RT_TRUE;
        } else {
            g_sensor.light_lux = smooth_limited_value(g_sensor.light_lux, v1, LIGHT_MAX_STEP_LUX);
        }
        g_sensor.light_ok = RT_TRUE;
    } else {
        g_ap3216c_inited = RT_FALSE; g_light_value_ready = RT_FALSE; g_sensor.light_ok = RT_FALSE;
    }
    if (g_adc_dev) {
        raw = read_soil_adc_raw();
        g_sensor.soil_adc_raw = raw;
        g_sensor.soil_percent = soil_adc_to_percent(raw);
        g_sensor.adc_ok = RT_TRUE;
    } else {
        g_sensor.adc_ok = RT_FALSE;
    }
#endif
}

const sensor_value_t* sensor_get_values(void) {
    return &g_sensor;
}

/* ========== 线程入口函数（由 main.c 创建线程时调用） ========== */
void sensor_thread_entry(void *param)
{
    while (1)
    {
        sensor_read_all();
        rt_thread_mdelay(SENSOR_PERIOD_MS);
    }
}
