#ifndef __CONTROL_H__
#define __CONTROL_H__

#include <rtthread.h>

void control_init(void);
void control_update(void);
void control_set_thresholds(int soil_min, int light_lux);
rt_bool_t control_is_pump_on(void);
rt_bool_t control_is_lamp_on(void);

/* 线程入口函数（由 main.c 创建线程时调用） */
void control_thread_entry(void *param);

#endif
