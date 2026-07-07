#include <rtthread.h>
#include <rtdevice.h>
#include <board.h>
#include "drv_lcd.h"
#include "potconfig.h"
#include "param_storage.h"
#include "potsensor.h"
#include "key.h"
#include "control.h"
#include "menu.h"
#include "onenet.h"
#include "onenettest.h"

int main(void)
{
    rt_thread_t tid;

    //  初始化 LCD 硬件
    rt_device_t lcd = rt_device_find("lcd");
    if (lcd) rt_device_init(lcd);

    // 初始化各个模块
    param_storage_init();  // 备份寄存器使能
    key_init();            // 按键 GPIO 初始化
    sensor_init();         // 传感器硬件初始化
    control_init();        // 控制引脚初始化
    menu_init();           // 菜单参数加载
    onenet_init();


    //  传感器线程（优先级最高，保证数据及时更新）
    tid = rt_thread_create("sensor",
                           sensor_thread_entry,
                           RT_NULL,
                           SENSOR_THREAD_STACK_SIZE,
                           SENSOR_THREAD_PRIORITY,
                           10);
    if (tid) rt_thread_startup(tid);
    else rt_kprintf("ERROR: create sensor thread failed!\n");

    // 控制线程（次高优先级，快速响应传感器变化）
    tid = rt_thread_create("control",
                           control_thread_entry,
                           RT_NULL,
                           CONTROL_THREAD_STACK_SIZE,
                           CONTROL_THREAD_PRIORITY,
                           10);
    if (tid) rt_thread_startup(tid);
    else rt_kprintf("ERROR: create control thread failed!\n");

    //  UI 菜单线程（中等优先级，界面刷新）
    tid = rt_thread_create("menu",
                           menu_thread_entry,
                           RT_NULL,
                           MENU_THREAD_STACK_SIZE,
                           MENU_THREAD_PRIORITY,
                           10);
    if (tid) rt_thread_startup(tid);
    else rt_kprintf("ERROR: create menu thread failed!\n");

    // 按键扫描线程（最低优先级，按键不紧急）
    tid = rt_thread_create("keyscan",
                           key_thread_entry,
                           RT_NULL,
                           KEY_THREAD_STACK_SIZE,
                           KEY_THREAD_PRIORITY,
                           10);
    if (tid) rt_thread_startup(tid);
    else rt_kprintf("ERROR: create key thread failed!\n");

    tid = rt_thread_create("onenet", onenet_thread_entry, RT_NULL,
                               ONENET_THREAD_STACK_SIZE, ONENET_THREAD_PRIORITY, 10);
        if (tid) {
            rt_thread_startup(tid);
            rt_kprintf("smartpot: onenet thread created\n");
        }
        else
        {
            rt_kprintf("ERROR: create onenet thread failed!\n");
        }

    rt_kprintf("smartpot: all threads created, main exits.\n");


    return 0;
}
