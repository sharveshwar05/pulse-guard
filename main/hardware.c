
#include "hardware.h"

#include "driver/gpio.h"
#include "driver/adc.h"

#define LED_COUNT 4

// GPIO pin assignments
#define BUTTON_PIN GPIO_NUM_4
#define GREEN_LED  GPIO_NUM_26
#define RED_LED    GPIO_NUM_27

// Potentiometer is connected to GPIO34 (ADC1_CHANNEL_6)
#define POT_ADC_CHANNEL ADC1_CHANNEL_6

// Pressure bar LED pins
static const gpio_num_t pressure_leds[LED_COUNT] = {
    GPIO_NUM_18,
    GPIO_NUM_19,
    GPIO_NUM_21,
    GPIO_NUM_22
};

// Turn all LEDs off
void hardware_all_leds_off(void)
{
    gpio_set_level(GREEN_LED, 0);
    gpio_set_level(RED_LED, 0);

    for (int i = 0; i < LED_COUNT; i++) {
        gpio_set_level(pressure_leds[i], 0);
    }
}

// Initialize hardware
void hardware_init(void)
{
    // Configure potentiometer ADC
    adc1_config_width(ADC_WIDTH_BIT_12);

    adc1_config_channel_atten(
        POT_ADC_CHANNEL,
        ADC_ATTEN_DB_12
    );

    // Configure button
    gpio_reset_pin(BUTTON_PIN);
    gpio_set_direction(BUTTON_PIN, GPIO_MODE_INPUT);
    gpio_set_pull_mode(BUTTON_PIN, GPIO_PULLUP_ONLY);

    // Configure green status LED
    gpio_reset_pin(GREEN_LED);
    gpio_set_direction(GREEN_LED, GPIO_MODE_OUTPUT);

    // Configure red status LED
    gpio_reset_pin(RED_LED);
    gpio_set_direction(RED_LED, GPIO_MODE_OUTPUT);

    // Configure pressure bar LEDs
    for (int i = 0; i < LED_COUNT; i++) {
        gpio_reset_pin(pressure_leds[i]);
        gpio_set_direction(pressure_leds[i], GPIO_MODE_OUTPUT);
    }

    // Start with every LED off
    hardware_all_leds_off();
}

// Read potentiometer value (0 to 4095)
int hardware_read_potentiometer(void)
{
    return adc1_get_raw(POT_ADC_CHANNEL);
}

// Read button state
// 0 = pressed
// 1 = released
int hardware_read_button(void)
{
    return gpio_get_level(BUTTON_PIN);
}

// Set pressure bar LED level (0 to 4)
void hardware_set_pressure_leds(int level)
{
    if (level < 0) {
        level = 0;
    }

    if (level > LED_COUNT) {
        level = LED_COUNT;
    }

    for (int i = 0; i < LED_COUNT; i++) {
        gpio_set_level(pressure_leds[i], i < level ? 1 : 0);
    }
}

// Set green and red status LEDs
void hardware_set_status_leds(bool green, bool red)
{
    gpio_set_level(GREEN_LED, green ? 1 : 0);
    gpio_set_level(RED_LED, red ? 1 : 0);
}
