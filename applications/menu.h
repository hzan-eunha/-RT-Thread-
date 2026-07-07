#ifndef __MENU_H__
#define __MENU_H__

#include <rtthread.h>
#include "key.h"   // key_code_t 在此定义

void menu_init(void);
void menu_update(void);
void menu_key_event(key_code_t key);

/* 线程入口函数（由 main.c 创建线程时调用） */
void menu_thread_entry(void *param);

#endif
