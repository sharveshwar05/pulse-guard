#include "safety.h"

#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"

static bool safety_tripped = false;

static portMUX_TYPE safety_mux = portMUX_INITIALIZER_UNLOCKED;

bool safety_check_pressure(int adc_value, int pressure_limit)
{
    portENTER_CRITICAL(&safety_mux);

    if (adc_value < 0 ||
        adc_value > 4095 ||
        pressure_limit <= 0 ||
        pressure_limit > 4095 ||
        adc_value >= pressure_limit)
    {
        safety_tripped = true;
    }

    bool safe = !safety_tripped;

    portEXIT_CRITICAL(&safety_mux);

    return safe;
}

bool safety_is_tripped(void)
{
    portENTER_CRITICAL(&safety_mux);

    bool tripped = safety_tripped;

    portEXIT_CRITICAL(&safety_mux);

    return tripped;
}

bool safety_reset(int adc_value, int pressure_limit)
{
    portENTER_CRITICAL(&safety_mux);

    bool reset_allowed =
        adc_value >= 0 &&
        adc_value < pressure_limit &&
        pressure_limit > 0 &&
        pressure_limit <= 4095;

    if (reset_allowed)
    {
        safety_tripped = false;
    }

    portEXIT_CRITICAL(&safety_mux);

    return reset_allowed;
}