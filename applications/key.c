#include "key.h"
#include "potconfig.h"
#include <rtdevice.h>
#include <board.h>

static volatile key_code_t g_key_queue[KEY_EVENT_QUEUE_SIZE];
static volatile rt_uint8_t g_head = 0, g_tail = 0;
static int g_key_up_idle   = PIN_HIGH;
static int g_key_down_idle = PIN_HIGH;
static int g_key_left_idle = PIN_HIGH;
static int g_key_right_idle= PIN_HIGH;

/* ---------- 底层按键读取 ---------- */
static key_code_t read_key_now(void) {
    if (rt_pin_read(KEY_UP_PIN) != g_key_up_idle)
        return KEY_SWAP_UP_DOWN ? KEY_DOWN : KEY_UP;
    if (rt_pin_read(KEY_DOWN_PIN) != g_key_down_idle)
        return KEY_SWAP_UP_DOWN ? KEY_UP : KEY_DOWN;
    if (rt_pin_read(KEY_LEFT_PIN) != g_key_left_idle)
        return KEY_LEFT;
    if (rt_pin_read(KEY_RIGHT_PIN) != g_key_right_idle)
        return KEY_RIGHT;
    return KEY_NONE;
}

/* ---------- 带消抖的扫描 ---------- */
static key_code_t key_scan(void) {
    static key_code_t last = KEY_NONE;
    static rt_tick_t stable_start = 0;
    static rt_bool_t reported = RT_FALSE;
    key_code_t now = read_key_now();
    rt_tick_t now_tick = rt_tick_get();

    if (now != last) {
        last = now;
        stable_start = now_tick;
        reported = RT_FALSE;
        return KEY_NONE;
    }
    if (now == KEY_NONE) {
        reported = RT_FALSE;
        return KEY_NONE;
    }
    if (!reported && (rt_int32_t)(now_tick - stable_start) >= rt_tick_from_millisecond(KEY_DEBOUNCE_MS)) {
        reported = RT_TRUE;
        rt_kprintf("key: %s\n",
            now==KEY_UP?"UP":now==KEY_DOWN?"DOWN":now==KEY_LEFT?"LEFT":"RIGHT");
        return now;
    }
    return KEY_NONE;
}

/* ---------- 按键事件队列 ---------- */
static void push_key(key_code_t key) {
    if (key == KEY_NONE) return;
    rt_base_t level = rt_hw_interrupt_disable();
    rt_uint8_t next = (g_head + 1) % KEY_EVENT_QUEUE_SIZE;
    if (next != g_tail) {
        g_key_queue[g_head] = key;
        g_head = next;
    }
    rt_hw_interrupt_enable(level);
}

key_code_t key_event_pop(void) {
    rt_base_t level = rt_hw_interrupt_disable();
    key_code_t key = KEY_NONE;
    if (g_tail != g_head) {
        key = g_key_queue[g_tail];
        g_tail = (g_tail + 1) % KEY_EVENT_QUEUE_SIZE;
    }
    rt_hw_interrupt_enable(level);
    return key;
}

/* ---------- 初始化 ---------- */
void key_init(void) {
    rt_pin_mode(KEY_UP_PIN, KEY_INPUT_MODE);
    rt_pin_mode(KEY_DOWN_PIN, KEY_INPUT_MODE);
    rt_pin_mode(KEY_LEFT_PIN, KEY_INPUT_MODE);
    rt_pin_mode(KEY_RIGHT_PIN, KEY_INPUT_MODE);
    rt_thread_mdelay(20);
    g_key_up_idle   = rt_pin_read(KEY_UP_PIN);
    g_key_down_idle = rt_pin_read(KEY_DOWN_PIN);
    g_key_left_idle = rt_pin_read(KEY_LEFT_PIN);
    g_key_right_idle= rt_pin_read(KEY_RIGHT_PIN);
    rt_kprintf("key idle: U%d D%d L%d R%d\n",
               g_key_up_idle, g_key_down_idle, g_key_left_idle, g_key_right_idle);
}

/* ========== 线程入口函数（由 main.c 创建线程时调用） ========== */
void key_thread_entry(void *param)
{
    while (1)
    {
        push_key(key_scan());
        rt_thread_mdelay(KEY_SCAN_PERIOD_MS);
    }
}
