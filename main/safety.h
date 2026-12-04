#ifndef SAFETY_H
#define SAFETY_H

#include <stdbool.h>

bool safety_check_pressure(int adc_value, int pressure_limit);
bool safety_is_tripped(void);
bool safety_reset(int adc_value, int pressure_limit);

#endif