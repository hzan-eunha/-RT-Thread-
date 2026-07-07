#ifndef __KEY_H__
#define __KEY_H__

#include <rtthread.h>

typedef enum {
    KEY_NONE = 0,
    KEY_UP,
    KEY_DOWN,
    KEY_LEFT,
    KEY_RIGHT
} key_code_t;

void key_init(void);
key_code_t key_event_pop(void);

/* 线程入口函数（由 main.c 创建线程时调用） */
void key_thread_entry(void *param);

#endif
