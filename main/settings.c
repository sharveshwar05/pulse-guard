
#include "settings.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "esp_err.h"

#define SETTINGS_NAMESPACE "pulseguard"

#define DEFAULT_PRESSURE_LIMIT 3500
#define DEFAULT_MAX_PWM_DUTY 1023
#define DEFAULT_OPERATING_PRESET 1

void settings_init(void)
{
    esp_err_t err = nvs_flash_init();

    if (err == ESP_ERR_NVS_NO_FREE_PAGES ||
        err == ESP_ERR_NVS_NEW_VERSION_FOUND)
    {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }

    ESP_ERROR_CHECK(err);
}

void settings_load(pulseguard_settings_t *settings)
{
    if (settings == NULL) return;

    settings->pressure_limit = DEFAULT_PRESSURE_LIMIT;
    settings->max_pwm_duty = DEFAULT_MAX_PWM_DUTY;
    settings->operating_preset = DEFAULT_OPERATING_PRESET;

    nvs_handle_t handle;

    if (nvs_open(SETTINGS_NAMESPACE, NVS_READONLY, &handle) != ESP_OK)
    {
        return;
    }

    int32_t pressure_limit;
    int32_t max_pwm_duty;
    int32_t operating_preset;

    if (nvs_get_i32(handle, "pressure_limit", &pressure_limit) == ESP_OK &&
        pressure_limit > 0 && pressure_limit <= 4095)
    {
        settings->pressure_limit = pressure_limit;
    }

    if (nvs_get_i32(handle, "max_pwm", &max_pwm_duty) == ESP_OK &&
        max_pwm_duty >= 0 && max_pwm_duty <= DEFAULT_MAX_PWM_DUTY)
    {
        settings->max_pwm_duty = max_pwm_duty;
    }

    if (nvs_get_i32(handle, "preset", &operating_preset) == ESP_OK &&
        operating_preset >= 0 && operating_preset <= 2)
    {
        settings->operating_preset = operating_preset;
    }

    nvs_close(handle);
}

bool settings_save(const pulseguard_settings_t *settings)
{
    if (settings == NULL ||
        settings->pressure_limit <= 0 ||
        settings->pressure_limit > 4095 ||
        settings->max_pwm_duty < 0 ||
        settings->max_pwm_duty > DEFAULT_MAX_PWM_DUTY ||
        settings->operating_preset < 0 ||
        settings->operating_preset > 2)
    {
        return false;
    }

    nvs_handle_t handle;

    if (nvs_open(SETTINGS_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK)
    {
        return false;
    }

    esp_err_t err = nvs_set_i32(
        handle, "pressure_limit", settings->pressure_limit);

    if (err == ESP_OK)
    {
        err = nvs_set_i32(handle, "max_pwm", settings->max_pwm_duty);
    }

    if (err == ESP_OK)
    {
        err = nvs_set_i32(handle, "preset", settings->operating_preset);
    }

    if (err == ESP_OK)
    {
        err = nvs_commit(handle);
    }

    nvs_close(handle);

    return err == ESP_OK;
}
