#ifndef __ONENETTEST_H__
#define __ONENETTEST_H__

#include <rtthread.h>

/**
 * @brief OneNET 模块初始化
 *
 * 初始化 OneNET 模块，注册 WiFi 事件回调，创建 OneNET 线程。
 * 必须在 WiFi 连接之前调用。
 */
void onenet_init(void);

/**
 * @brief OneNET 线程入口函数
 *
 * 此函数由 main.c 中创建的线程调用。
 * 功能：检测 WiFi 状态，管理 MQTT 连接，周期性上传传感器数据。
 *
 * @param param 线程入口参数（未使用）
 */
void onenet_thread_entry(void *param);

#endif /* __ONENET_H__ */
