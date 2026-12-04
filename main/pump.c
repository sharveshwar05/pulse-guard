
#include "pump.h"

#include "driver/gpio.h"
#include "driver/ledc.h"

#define PUMP_GPIO       GPIO_NUM_25
#define PWM_FREQUENCY   20000
#define PWM_MAX_DUTY    1023

void pump_init(void)
{
    // Configure PWM timer
    ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .timer_num = LEDC_TIMER_0,
        .duty_resolution = LEDC_TIMER_10_BIT,
        .freq_hz = PWM_FREQUENCY,
        .clk_cfg = LEDC_AUTO_CLK
    };

    ledc_timer_config(&timer);

    // Configure PWM output channel
    ledc_channel_config_t channel = {
        .gpio_num = PUMP_GPIO,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0,
        .intr_type = LEDC_INTR_DISABLE,
        .timer_sel = LEDC_TIMER_0,
        .duty = 0,
        .hpoint = 0
    };

    ledc_channel_config(&channel);

    pump_stop();
}

void pump_set_duty(int duty)
{
    if (duty < 0) {
        duty = 0;
    }

    if (duty > PWM_MAX_DUTY) {
        duty = PWM_MAX_DUTY;
    }

    ledc_set_duty(
        LEDC_LOW_SPEED_MODE,
        LEDC_CHANNEL_0,
        duty
    );

    ledc_update_duty(
        LEDC_LOW_SPEED_MODE,
        LEDC_CHANNEL_0
    );
}

void pump_stop(void)
{
    pump_set_duty(0);
}
