#ifndef __PARAM_STORAGE_H__
#define __PARAM_STORAGE_H__

#include <rtthread.h>

typedef struct {
    int soil_min_percent;
    int light_threshold_lux;
    int plant_index;
} saved_params_t;

void param_storage_init(void);
rt_bool_t param_storage_load(saved_params_t *params);
void param_storage_save(const saved_params_t *params);

#endif
