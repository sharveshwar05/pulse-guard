#ifndef HARDWARE_H
#define HARDWARE_H

#include <stdbool.h>

void hardware_init(void);
int hardware_read_potentiometer(void);
int hardware_read_button(void);
void hardware_set_pressure_leds(int level);
void hardware_set_status_leds(bool green, bool red);
void hardware_all_leds_off(void);

#endif