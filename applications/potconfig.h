#ifndef __POTCONFIG_H__
#define __POTCONFIG_H__

#include <rtthread.h>
#include <board.h>

/* ========== 按键引脚 ========== */
#define KEY_UP_PIN          GET_PIN(C, 5)
#define KEY_DOWN_PIN        GET_PIN(C, 1)
#define KEY_LEFT_PIN        GET_PIN(C, 0)
#define KEY_RIGHT_PIN       GET_PIN(C, 4)
#define KEY_INPUT_MODE      PIN_MODE_INPUT_PULLUP
#define KEY_SWAP_UP_DOWN    0

/* ========== 水泵引脚 ========== */
#define PUMP_PIN            GET_PIN(B, 7)
#define PUMP_ON_LEVEL       PIN_HIGH
#define PUMP_OFF_LEVEL      PIN_LOW

/* ========== 土壤湿度 ADC ========== */
#define SOIL_ADC_PIN        GET_PIN(A, 0)
#define SOIL_ADC_DEV_NAME   "adc1"
#define SOIL_ADC_CHANNEL    0
#define SOIL_ADC_WET_VALUE  2000
#define SOIL_ADC_DRY_VALUE  500

/* ========== 补光灯引脚 ========== */
#define LIGHT_LAMP_PIN      GET_PIN(A, 8)
#define LAMP_ON_LEVEL       PIN_HIGH
#define LAMP_OFF_LEVEL      PIN_LOW

/* ========== 传感器 I2C 总线 ========== */
#define AHT21_I2C_BUS_NAME  "i2c3"
#define AHT21_ADDR          0x38
#define AP3216C_I2C_BUS_NAME "i2c2"
#define AP3216C_ADDR        0x1E

/* ========== 默认阈值 ========== */
#define DEFAULT_LIGHT_THRESHOLD  300
#define LIGHT_THRESHOLD_MIN      0
#define LIGHT_THRESHOLD_MAX      5000
#define LIGHT_THRESHOLD_STEP     50

/* ========== 演示模式开关 ========== */
#define SMART_POT_USE_SIM_DATA            0
#define SMART_POT_USE_REAL_SOIL_ADC       1
#define SMART_POT_TRY_REAL_LIGHT_IN_SIM   1

/* ========== 模拟数据（演示模式） ========== */
#define SIM_TEMP_X10         250
#define SIM_AIR_HUMI_X10     500
#define SIM_LIGHT_LUX        500
#define SIM_SOIL_PERCENT     60
#define SIM_SOIL_ADC_RAW     2048
#define SIM_DYNAMIC_RANGE    1

/* ========== AP3216C 寄存器 ========== */
#define AP3216C_ALS_CONFIG_REG   0x10
#define AP3216C_ALS_DATA_L_REG   0x0C
#define AP3216C_ALS_RAW_MAX      65535U
#define AP3216C_LIGHT_INVERTED   0
#define LIGHT_LUX_MAX_DISPLAY    5000
#define LIGHT_MAX_STEP_LUX       800
#define LIGHT_CONTROL_HYSTERESIS 50

/* ========== 传感器采样参数 ========== */
#define SENSOR_PERIOD_MS         500
#define AHT21_MEASURE_WAIT_MS    80
#define AHT21_READ_RETRY         3
#define AHT21_SAMPLE_COUNT       1
#define AHT21_SAMPLE_INTERVAL_MS 20
#define AHT21_TEMP_MIN_X10       -100
#define AHT21_TEMP_MAX_X10       600
#define AHT21_TEMP_MAX_STEP_X10  20
#define AHT21_HUMI_MAX_STEP_X10  50
#define AHT21_FAIL_REINIT_COUNT  3
#define SENSOR_REINIT_MS         3000

/* ========== LCD 刷新 ========== */
#define LCD_REFRESH_MS           500
#define LCD_LINE_CACHE_COUNT     16
#define LCD_LINE_TEXT_LEN        48
#define LCD_LINE_HEIGHT          20

/* ========== 按键 ========== */
#define KEY_SCAN_PERIOD_MS       10
#define KEY_DEBOUNCE_MS          20
#define KEY_EVENT_QUEUE_SIZE     8

/* ========== 水泵控制 ========== */
#define WATER_TIME_MS            3000
#define WATER_COOLDOWN_MS        10000

/* ========== 植物预设表 ========== */
#define PLANT_COUNT              4
#define PLANT_CUSTOM_INDEX       0xFF

/* ========== 各模块线程优先级 ========== */
#define SENSOR_THREAD_PRIORITY   10   // 传感器（最高，保证数据及时更新）
#define CONTROL_THREAD_PRIORITY  12   // 控制（次高，快速响应传感器变化）
#define MENU_THREAD_PRIORITY     15   // UI（中等，界面刷新）
#define KEY_THREAD_PRIORITY      20   // 按键扫描（最低，按键不紧急）

/* ========== 各模块线程栈大小 ========== */
#define SENSOR_THREAD_STACK_SIZE  2048
#define CONTROL_THREAD_STACK_SIZE 1024
#define MENU_THREAD_STACK_SIZE    4096  // UI 涉及字符串操作，栈给大一点
#define KEY_THREAD_STACK_SIZE     1024

/* ========== 控制线程周期 ========== */
#define CONTROL_PERIOD_MS         200   // 控制周期比传感器更密集，响应更及时

/* ========== 各模块线程入口函数声明 ========== */
void sensor_thread_entry(void *param);
void control_thread_entry(void *param);
void menu_thread_entry(void *param);
void key_thread_entry(void *param);

/* ========== OneNET 上传配置 ========== */
#define ONENET_THREAD_PRIORITY     14   /* 优先级介于 control(12) 和 menu(15) 之间 */
#define ONENET_THREAD_STACK_SIZE   2048
#define ONENET_UPLOAD_PERIOD_MS    5000 /* 每 5 秒上传一次 */

/* ========== OneNET 线程入口函数声明 ========== */
void onenet_thread_entry(void *param);

#endif /* __CONFIG_H__ */
