#ifndef __POTSENSOR_H__
#define __POTSENSOR_H__

#include <rtthread.h>
#include <rtdevice.h>

typedef struct {
    int temp_x10;
    int air_humi_x10;
    int light_lux;
    int soil_percent;
    int soil_adc_raw;
    rt_bool_t aht_ok;
    rt_bool_t light_ok;
    rt_bool_t adc_ok;
} sensor_value_t;

void sensor_init(void);
void sensor_read_all(void);
const sensor_value_t* sensor_get_values(void);

/* 线程入口函数（由 main.c 创建线程时调用） */
void sensor_thread_entry(void *param);

#endif
