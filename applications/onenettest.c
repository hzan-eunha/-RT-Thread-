#include "onenettest.h"
#include "potconfig.h"
#include "potsensor.h"

/* OneNET 软件包 API */
#include <onenet.h>

/* lwIP netif API（用于获取 IP 地址） */
#include <lwip/netif.h>
#include <lwip/ip_addr.h>

/* ========== 配置宏 ========== */
#ifndef ONENET_UPLOAD_PERIOD_MS
#define ONENET_UPLOAD_PERIOD_MS     5000   /* 上传周期：5秒 */
#endif

#ifndef ONENET_RECONNECT_INTERVAL_MS
#define ONENET_RECONNECT_INTERVAL_MS 10000 /* 重连尝试间隔：10秒 */
#endif

/* ========== 数据流名称（需与 OneNET 平台一致） ========== */
#define DATASTREAM_TEMP     "EnvironmentTemperature"
#define DATASTREAM_HUMI     "EnvironmentHumidity"
#define DATASTREAM_LIGHT    "LightLux"
#define DATASTREAM_SOIL     "SoilMoisture"

/* ========== 静态变量 ========== */
static rt_bool_t g_onenet_ready = RT_FALSE;      /* OneNET MQTT 是否就绪 */
static rt_tick_t g_last_upload_tick = 0;         /* 上次上传时间 */
static rt_tick_t g_last_reconnect_tick = 0;      /* 上次重连尝试时间 */
static rt_bool_t g_wifi_ready = RT_FALSE;        /* WiFi 是否就绪 */

/* ========== 内部函数声明 ========== */
static void onenet_upload_sensor_data(void);
static void onenet_check_wifi_and_connect(void);

/* ========== 辅助函数：检查是否获得有效 IP ========== */
static rt_bool_t is_network_ready(void)
{
    struct netif *netif = netif_default;
    if (netif == NULL) {
        return RT_FALSE;
    }
    /* 检查 IP 地址是否非零且非回环地址 */
    if (ip_addr_isany(&netif->ip_addr)) {
        return RT_FALSE;
    }
    /* 检查是否连接（netif 是否 up） */
    if (!netif_is_up(netif)) {
        return RT_FALSE;
    }
    return RT_TRUE;
}

/* ========== 核心功能函数 ========== */

/**
 * @brief 上传传感器数据到 OneNET
 */
static void onenet_upload_sensor_data(void)
{
    const sensor_value_t *s = sensor_get_values();
    int ret;

    /* 检查 OneNET 是否就绪 */
    if (!g_onenet_ready) {
        rt_kprintf("onenet: not ready, skip upload\n");
        return;
    }

    /* 检查传感器数据是否有效 */
    if (!s->aht_ok && !s->light_ok && !s->adc_ok) {
        rt_kprintf("onenet: sensor data invalid, skip upload\n");
        return;
    }

    /* ====== 上传温度（数值型） ====== */
    if (s->aht_ok) {
        double temp = s->temp_x10 / 10.0;
        ret = onenet_mqtt_upload_digit(DATASTREAM_TEMP, temp);
        if (ret < 0) {
            rt_kprintf("onenet: upload temp fail (%d)\n", ret);
        } else {
            rt_kprintf("onenet: temp=%.1f\n", temp);
        }
    }

    /* ====== 上传湿度（数值型） ====== */
    if (s->aht_ok) {
        double humi = s->air_humi_x10 / 10.0;
        ret = onenet_mqtt_upload_digit(DATASTREAM_HUMI, humi);
        if (ret < 0) {
            rt_kprintf("onenet: upload humi fail (%d)\n", ret);
        } else {
            rt_kprintf("onenet: humi=%.1f\n", humi);
        }
    }

    /* ====== 上传光照（数值型） ====== */
    if (s->light_ok) {
        ret = onenet_mqtt_upload_digit(DATASTREAM_LIGHT, s->light_lux);
        if (ret < 0) {
            rt_kprintf("onenet: upload light fail (%d)\n", ret);
        } else {
            rt_kprintf("onenet: light=%d\n", s->light_lux);
        }
    }

    /* ====== 上传土壤湿度（数值型） ====== */
    if (s->adc_ok) {
        ret = onenet_mqtt_upload_digit(DATASTREAM_SOIL, s->soil_percent);
        if (ret < 0) {
            rt_kprintf("onenet: upload soil fail (%d)\n", ret);
        } else {
            rt_kprintf("onenet: soil=%d\n", s->soil_percent);
        }
    }

    rt_kprintf("onenet: upload cycle completed\n");
}

/**
 * @brief 检查 WiFi 状态并尝试连接 OneNET
 */
static void onenet_check_wifi_and_connect(void)
{
    rt_tick_t now = rt_tick_get();
    rt_bool_t wifi_connected = is_network_ready();

    /* ====== 1. WiFi 状态变化处理 ====== */
    if (wifi_connected && !g_wifi_ready) {
        g_wifi_ready = RT_TRUE;
        g_last_reconnect_tick = 0;
        rt_kprintf("onenet: WiFi connected\n");
    } else if (!wifi_connected && g_wifi_ready) {
        g_wifi_ready = RT_FALSE;
        g_onenet_ready = RT_FALSE;
        rt_kprintf("onenet: WiFi disconnected\n");
    }

    /* ====== 2. 尝试连接 OneNET ====== */
    if (g_wifi_ready && !g_onenet_ready) {
        if ((rt_int32_t)(now - g_last_reconnect_tick) >=
            rt_tick_from_millisecond(ONENET_RECONNECT_INTERVAL_MS)) {
            g_last_reconnect_tick = now;
            rt_kprintf("onenet: connecting to OneNET...\n");
            if (onenet_mqtt_init() == 0) {
                g_onenet_ready = RT_TRUE;
                g_last_upload_tick = now;
                rt_kprintf("onenet: MQTT connected successfully\n");
            } else {
                rt_kprintf("onenet: MQTT connection failed\n");
            }
        }
    }
}

/* ========== 线程入口函数 ========== */

/**
 * @brief OneNET 线程入口
 */
void onenet_thread_entry(void *param)
{
    rt_tick_t now;

    rt_kprintf("onenet: thread started\n");

    while (1)
    {
        now = rt_tick_get();

        /* ====== 1. 检查 WiFi 并维护 MQTT 连接 ====== */
        onenet_check_wifi_and_connect();

        /* ====== 2. 上传传感器数据 ====== */
        if (g_onenet_ready) {
            if ((rt_int32_t)(now - g_last_upload_tick) >=
                rt_tick_from_millisecond(ONENET_UPLOAD_PERIOD_MS)) {
                g_last_upload_tick = now;
                onenet_upload_sensor_data();
            }
        }

        /* ====== 3. 延时 ====== */
        rt_thread_mdelay(1000);
    }
}

/* ========== 模块初始化 ========== */

void onenet_init(void)
{
    rt_kprintf("onenet: module initialized\n");
}

/* ========== 调试命令（MSH） ========== */

static void cmd_onenet_status(void)
{
    struct netif *netif = netif_default;
    char ip_str[16] = {0};

    rt_kprintf("========== OneNET Status ==========\n");
    rt_kprintf("  WiFi: %s\n", g_wifi_ready ? "Connected" : "Disconnected");

    if (netif != NULL && !ip_addr_isany(&netif->ip_addr)) {
        ipaddr_ntoa_r(&netif->ip_addr, ip_str, sizeof(ip_str));
        rt_kprintf("  IP: %s\n", ip_str);
    } else {
        rt_kprintf("  IP: Not obtained\n");
    }

    rt_kprintf("  OneNET MQTT: %s\n", g_onenet_ready ? "Connected" : "Disconnected");
    rt_kprintf("  Last upload: %d ms ago\n",
               g_last_upload_tick ? ((rt_tick_get() - g_last_upload_tick) * 1000 / RT_TICK_PER_SECOND) : 0);
    rt_kprintf("==================================\n");
}
MSH_CMD_EXPORT(cmd_onenet_status, show onenet connection and upload status);

static void cmd_onenet_upload_now(void)
{
    rt_kprintf("onenet: manual upload triggered\n");
    onenet_upload_sensor_data();
}
MSH_CMD_EXPORT(cmd_onenet_upload_now, manually upload sensor data to OneNET);

static void cmd_onenet_reconnect(void)
{
    rt_kprintf("onenet: force reconnect...\n");
    g_onenet_ready = RT_FALSE;
    g_last_reconnect_tick = 0;
    onenet_check_wifi_and_connect();
}
MSH_CMD_EXPORT(cmd_onenet_reconnect, force reconnect to OneNET MQTT server);
