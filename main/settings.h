
#ifndef SETTINGS_H
#define SETTINGS_H

#include <stdbool.h>

typedef struct {
    int pressure_limit;
    int max_pwm_duty;
    int operating_preset;
} pulseguard_settings_t;

void settings_init(void);
void settings_load(pulseguard_settings_t *settings);
bool settings_save(const pulseguard_settings_t *settings);

#endif
