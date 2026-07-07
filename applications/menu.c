#include "menu.h"
#include "potconfig.h"
#include "potsensor.h"
#include "control.h"
#include "param_storage.h"
#include "drv_lcd.h"
#include <stdio.h>
#include <string.h>

/* ---------- 植物预设 ---------- */
typedef struct {
    const char *name;
    int soil_min;
} plant_t;
static const plant_t g_plants[] = {
    {"绿萝", 45},
    {"多肉", 25},
    {"薄荷", 55},
    {"番茄", 60}
};

/* ---------- 菜单状态 ---------- */
typedef enum {
    PAGE_HOME,
    PAGE_OPTIONS,
    PAGE_PLANTS,
    PAGE_THRESHOLDS
} page_t;

static page_t g_page = PAGE_HOME;
static rt_uint8_t g_option_idx = 0;
static rt_uint8_t g_plant_sel = 0;
static rt_uint8_t g_cur_plant_idx = 0;
static int g_soil_threshold = 45;
static int g_light_threshold = DEFAULT_LIGHT_THRESHOLD;
static int g_edit_soil = 45;
static int g_edit_light = DEFAULT_LIGHT_THRESHOLD;
static rt_uint8_t g_threshold_idx = 0;
static rt_bool_t g_threshold_editing = RT_FALSE;
static page_t g_rendered_page = 0xFF;

/* ---------- LCD 行缓存 ---------- */
typedef struct {
    int y;
    rt_bool_t valid;
    char text[LCD_LINE_TEXT_LEN];
} line_cache_t;
static line_cache_t g_cache[LCD_LINE_CACHE_COUNT];

static void cache_reset(void) {
    for (int i = 0; i < LCD_LINE_CACHE_COUNT; i++) {
        g_cache[i].valid = RT_FALSE;
        g_cache[i].y = -1;
        g_cache[i].text[0] = '\0';
    }
}

static int cache_index(int y) {
    int empty = -1;
    for (int i = 0; i < LCD_LINE_CACHE_COUNT; i++) {
        if (g_cache[i].valid && g_cache[i].y == y) return i;
        if (!g_cache[i].valid && empty < 0) empty = i;
    }
    return (empty >= 0) ? empty : 0;
}

static void lcd_print(int y, const char *text) {
    int idx = cache_index(y);
    int y_end = y + LCD_LINE_HEIGHT - 1;
    if (y_end >= LCD_H) y_end = LCD_H - 1;
    if (g_cache[idx].valid && g_cache[idx].y == y &&
        rt_strcmp(g_cache[idx].text, text) == 0) return;
    lcd_set_color(BLACK, WHITE);
    lcd_fill(0, y, LCD_W - 1, y_end, BLACK);
    lcd_show_string(0, y, 20, "%s", text);
    g_cache[idx].valid = RT_TRUE;
    g_cache[idx].y = y;
    rt_strncpy(g_cache[idx].text, text, LCD_LINE_TEXT_LEN - 1);
    g_cache[idx].text[LCD_LINE_TEXT_LEN - 1] = '\0';
}

/* ---------- 各页面渲染 ---------- */
static void render_home(void) {
    const sensor_value_t *s = sensor_get_values();
    char line[48];
    const char *pname = (g_cur_plant_idx == PLANT_CUSTOM_INDEX) ? "自定义" :
                        (g_cur_plant_idx < 4 ? g_plants[g_cur_plant_idx].name : "未知");

    lcd_print(0,  "智能花盆");
    lcd_print(20, "--------------------");

    if (s->aht_ok) {
        rt_snprintf(line, sizeof(line), "温度:%d.%d摄氏度", s->temp_x10/10, s->temp_x10%10);
        lcd_print(40, line);
        rt_snprintf(line, sizeof(line), "空气湿度:%d.%d%%", s->air_humi_x10/10, s->air_humi_x10%10);
        lcd_print(60, line);
    } else {
        lcd_print(40, "温度:传感器错误");
        lcd_print(60, "空气湿度:传感器错误");
    }

    if (s->adc_ok) {
        rt_snprintf(line, sizeof(line), "土壤湿度:%d%% 原始%d", s->soil_percent, s->soil_adc_raw);
        lcd_print(80, line);
    } else {
        lcd_print(80, "土壤湿度:ADC错误");
    }

    if (s->light_ok) {
        rt_snprintf(line, sizeof(line), "光照:%d勒克斯", s->light_lux);
        lcd_print(120, line);
    } else {
        lcd_print(120, "光照:传感器错误");
    }

    rt_snprintf(line, sizeof(line), "植物:%s", pname);
    lcd_print(140, line);
    rt_snprintf(line, sizeof(line), "阈值:土%d%% 光%d", g_soil_threshold, g_light_threshold);
    lcd_print(160, line);

    if (control_is_pump_on()) lcd_print(180, "水泵状态:开");
    else if (s->adc_ok && s->soil_percent < g_soil_threshold) lcd_print(180, "水泵状态:等待");
    else lcd_print(180, "水泵状态:关");

    lcd_print(100, control_is_lamp_on() ? "补光灯:开" : "补光灯:关");
    lcd_print(200, "右键:设置");
    lcd_print(220, "");
}

static void render_options(void) {
    lcd_print(0,  "设置");
    lcd_print(20, "--------------------");
    lcd_print(50, g_option_idx == 0 ? "> 植物类型" : "  植物类型");
    lcd_print(75, g_option_idx == 1 ? "> 阈值设置" : "  阈值设置");
    lcd_print(200, "上/下 选择");
    lcd_print(220, "右键进入 左键返回");
}

static void render_plants(void) {
    char line[48];
    lcd_print(0,  "植物类型");
    lcd_print(20, "--------------------");
    for (int i = 0; i < 4; i++) {
        rt_snprintf(line, sizeof(line), "%c %s 土%d%%",
                    g_plant_sel == i ? '>' : ' ',
                    g_plants[i].name, g_plants[i].soil_min);
        lcd_print(45 + i * 25, line);
    }
    lcd_print(200, "右键应用");
    lcd_print(220, "左键返回");
}

static void render_thresholds(void) {
    char line[48];
    lcd_print(0,  "自定义阈值");
    lcd_print(20, "--------------------");
    rt_snprintf(line, sizeof(line), "%c 土壤下限:%d%%",
                g_threshold_idx == 0 ? '>' : ' ', g_edit_soil);
    lcd_print(50, line);
    rt_snprintf(line, sizeof(line), "%c 光照下限:%d勒克斯",
                g_threshold_idx == 1 ? '>' : ' ', g_edit_light);
    lcd_print(75, line);
    lcd_print(100, g_threshold_idx == 2 ? "> 保存应用" : "  保存应用");
    if (g_threshold_editing) {
        lcd_print(175, "编辑中...");
        lcd_print(200, "上/下 +/-");
        lcd_print(220, "右键确定 左键取消");
    } else {
        lcd_print(175, "");
        lcd_print(200, "上/下 选择");
        lcd_print(220, "右键进入 左键返回");
    }
}

static void render_ui(void) {
    if (g_rendered_page != g_page) {
        lcd_clear(BLACK);
        cache_reset();
        g_rendered_page = g_page;
    }
    switch (g_page) {
        case PAGE_HOME:       render_home(); break;
        case PAGE_OPTIONS:    render_options(); break;
        case PAGE_PLANTS:     render_plants(); break;
        case PAGE_THRESHOLDS: render_thresholds(); break;
        default: g_page = PAGE_HOME; g_rendered_page = 0xFF; render_home(); break;
    }
}

/* ---------- 按键处理 ---------- */
void menu_key_event(key_code_t key) {
    if (key == KEY_NONE) return;

    switch (g_page) {
    case PAGE_HOME:
        if (key == KEY_RIGHT) g_page = PAGE_OPTIONS;
        break;

    case PAGE_OPTIONS:
        if (key == KEY_UP || key == KEY_DOWN) g_option_idx = 1 - g_option_idx;
        else if (key == KEY_RIGHT) {
            if (g_option_idx == 0) g_page = PAGE_PLANTS;
            else { g_edit_soil = g_soil_threshold; g_edit_light = g_light_threshold; g_threshold_idx = 0; g_threshold_editing = RT_FALSE; g_page = PAGE_THRESHOLDS; }
        } else if (key == KEY_LEFT) g_page = PAGE_HOME;
        break;

    case PAGE_PLANTS:
        if (key == KEY_UP) g_plant_sel = (g_plant_sel == 0) ? 3 : g_plant_sel - 1;
        else if (key == KEY_DOWN) g_plant_sel = (g_plant_sel + 1) % 4;
        else if (key == KEY_RIGHT) {
            g_cur_plant_idx = g_plant_sel;
            g_soil_threshold = g_plants[g_plant_sel].soil_min;
            control_set_thresholds(g_soil_threshold, g_light_threshold);
            saved_params_t sp = {g_soil_threshold, g_light_threshold, g_cur_plant_idx};
            param_storage_save(&sp);
            g_page = PAGE_HOME;
        } else if (key == KEY_LEFT) g_page = PAGE_OPTIONS;
        break;

    case PAGE_THRESHOLDS:
        if (g_threshold_editing) {
            if (key == KEY_UP) {
                if (g_threshold_idx == 0) g_edit_soil = (g_edit_soil + 1 > 100) ? 100 : g_edit_soil + 1;
                else if (g_threshold_idx == 1) g_edit_light = (g_edit_light + LIGHT_THRESHOLD_STEP > LIGHT_THRESHOLD_MAX) ? LIGHT_THRESHOLD_MAX : g_edit_light + LIGHT_THRESHOLD_STEP;
            } else if (key == KEY_DOWN) {
                if (g_threshold_idx == 0) g_edit_soil = (g_edit_soil - 1 < 0) ? 0 : g_edit_soil - 1;
                else if (g_threshold_idx == 1) g_edit_light = (g_edit_light - LIGHT_THRESHOLD_STEP < LIGHT_THRESHOLD_MIN) ? LIGHT_THRESHOLD_MIN : g_edit_light - LIGHT_THRESHOLD_STEP;
            } else if (key == KEY_RIGHT) {
                g_threshold_editing = RT_FALSE;
            } else if (key == KEY_LEFT) {
                g_edit_soil = g_soil_threshold;
                g_edit_light = g_light_threshold;
                g_threshold_editing = RT_FALSE;
            }
            return;
        } else {
            if (key == KEY_UP) g_threshold_idx = (g_threshold_idx == 0) ? 2 : g_threshold_idx - 1;
            else if (key == KEY_DOWN) g_threshold_idx = (g_threshold_idx + 1) % 3;
            else if (key == KEY_RIGHT) {
                if (g_threshold_idx == 0 || g_threshold_idx == 1) {
                    g_threshold_editing = RT_TRUE;
                } else {
                    g_soil_threshold = g_edit_soil;
                    g_light_threshold = g_edit_light;
                    g_cur_plant_idx = PLANT_CUSTOM_INDEX;
                    control_set_thresholds(g_soil_threshold, g_light_threshold);
                    saved_params_t sp = {g_soil_threshold, g_light_threshold, g_cur_plant_idx};
                    param_storage_save(&sp);
                    g_page = PAGE_HOME;
                }
            } else if (key == KEY_LEFT) {
                g_page = PAGE_OPTIONS;
            }
        }
        break;

    default:
        g_page = PAGE_HOME;
        break;
    }
}

/* ---------- 初始化 ---------- */
void menu_init(void) {
    saved_params_t sp;
    if (param_storage_load(&sp)) {
        g_soil_threshold = sp.soil_min_percent;
        g_light_threshold = sp.light_threshold_lux;
        g_cur_plant_idx = (rt_uint8_t)sp.plant_index;
        if (g_cur_plant_idx < 4) {
            g_soil_threshold = g_plants[g_cur_plant_idx].soil_min;
        } else {
            g_cur_plant_idx = PLANT_CUSTOM_INDEX;
        }
        control_set_thresholds(g_soil_threshold, g_light_threshold);
        rt_kprintf("menu: loaded from backup\n");
    } else {
        g_cur_plant_idx = 0;
        g_soil_threshold = g_plants[0].soil_min;
        g_light_threshold = DEFAULT_LIGHT_THRESHOLD;
        control_set_thresholds(g_soil_threshold, g_light_threshold);
        rt_kprintf("menu: default parameters\n");
    }
    g_edit_soil = g_soil_threshold;
    g_edit_light = g_light_threshold;
    g_plant_sel = (g_cur_plant_idx < 4) ? g_cur_plant_idx : 0;

    lcd_set_color(BLACK, WHITE);
    lcd_clear(BLACK);
    cache_reset();
    g_rendered_page = 0xFF;
    render_ui();
    rt_kprintf("menu: initialized\n");
}

/* menu_update 保留为空函数，以防其他地方调用 */
void menu_update(void) {
    render_ui();
}

/* ========== 线程入口函数（由 main.c 创建线程时调用） ========== */
void menu_thread_entry(void *param)
{
    // 等待其他模块初始化完成
    rt_thread_mdelay(500);

    lcd_set_color(BLACK, WHITE);
    lcd_clear(BLACK);
    cache_reset();
    g_rendered_page = 0xFF;

    while (1)
    {
        // 处理按键事件
        key_code_t key = key_event_pop();
        if (key != KEY_NONE) {
            menu_key_event(key);
        }

        // 刷新 LCD
        render_ui();

        rt_thread_mdelay(LCD_REFRESH_MS);
    }
}
