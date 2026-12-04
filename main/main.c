
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include <ctype.h>
#include <stdint.h>
#include <math.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_err.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"

#include "driver/gptimer.h"

#include "hardware.h"
#include "pump.h"
#include "safety.h"
#include "settings.h"

/* =========================================================
   CONFIGURATION
   ========================================================= */

#define LED_COUNT                       4
#define PWM_MAX_DUTY                    1023

#define SAMPLE_RATE_HZ                  200
#define SAMPLE_PERIOD_US                5000

#define BUTTON_DEBOUNCE_SAMPLES         6

#define LOW_PRESET_PERCENT              25
#define MEDIUM_PRESET_PERCENT           50
#define HIGH_PRESET_PERCENT             75

#define MAX_PRESSURE_MMHG              300.0f
#define DEFAULT_PRESSURE_LIMIT_MMHG    250.0f

#define ADC_MAX_VALUE                  4095

#define MOVING_AVERAGE_SIZE             10

#define CSV_OUTPUT_RATE_HZ              5
#define CSV_SAMPLE_INTERVAL             \
    (SAMPLE_RATE_HZ / CSV_OUTPUT_RATE_HZ)

/* Beat detection settings */
#define BEAT_MIN_INTERVAL_MS            300
#define BEAT_MAX_INTERVAL_MS            2500

/* =========================================================
   PRESETS
   ========================================================= */

typedef enum
{
    PRESET_LOW = 0,
    PRESET_MEDIUM = 1,
    PRESET_HIGH = 2

} operating_preset_t;

/* =========================================================
   GLOBAL VARIABLES
   ========================================================= */

static volatile bool running = false;
static volatile bool reset_requested = false;

static volatile operating_preset_t current_preset =
    PRESET_MEDIUM;

static pulseguard_settings_t current_settings;

static TaskHandle_t control_task_handle = NULL;

/* Pressure measurements */
static float pressure_mmhg = 0.0f;
static float filtered_pressure_mmhg = 0.0f;

static float systolic_mmhg = 0.0f;
static float diastolic_mmhg = 0.0f;

/* Moving average */
static float pressure_buffer[MOVING_AVERAGE_SIZE] = {0};

static int pressure_buffer_index = 0;
static int pressure_buffer_count = 0;

static float pressure_buffer_sum = 0.0f;

/* Beat tracking */
static float beat_peak = 0.0f;
static float beat_minimum = 1000.0f;

static bool rising_edge_seen = false;

static int64_t last_beat_time_ms = 0;

/* =========================================================
   ADC TO PRESSURE CONVERSION
   ========================================================= */

static float adc_to_mmhg(int adc_value)
{
    if (adc_value < 0)
        adc_value = 0;

    if (adc_value > ADC_MAX_VALUE)
        adc_value = ADC_MAX_VALUE;

    return ((float)adc_value / ADC_MAX_VALUE) *
           MAX_PRESSURE_MMHG;
}

/* =========================================================
   PRESSURE LIMIT CONVERSION
   ========================================================= */

static int pressure_limit_to_adc(float pressure_limit)
{
    if (pressure_limit < 0.0f)
        pressure_limit = 0.0f;

    if (pressure_limit > MAX_PRESSURE_MMHG)
        pressure_limit = MAX_PRESSURE_MMHG;

    return (int)(
        (pressure_limit / MAX_PRESSURE_MMHG) *
        ADC_MAX_VALUE + 0.5f
    );
}

/* =========================================================
   MOVING AVERAGE FILTER
   ========================================================= */

static float pressure_filter(float new_pressure)
{
    pressure_buffer_sum -=
        pressure_buffer[pressure_buffer_index];

    pressure_buffer[pressure_buffer_index] =
        new_pressure;

    pressure_buffer_sum += new_pressure;

    pressure_buffer_index++;

    if (pressure_buffer_index >= MOVING_AVERAGE_SIZE)
    {
        pressure_buffer_index = 0;
    }

    if (pressure_buffer_count < MOVING_AVERAGE_SIZE)
    {
        pressure_buffer_count++;
    }

    return pressure_buffer_sum /
           pressure_buffer_count;
}

/* =========================================================
   SYSTOLIC / DIASTOLIC BEAT TRACKING
   ========================================================= */

static void update_beat_measurements(float pressure)
{
    static float previous_pressure = 0.0f;

    int64_t now_ms = esp_timer_get_time() / 1000;

    if (pressure > beat_peak)
    {
        beat_peak = pressure;
    }

    if (pressure < beat_minimum)
    {
        beat_minimum = pressure;
    }

    /* Detect a local maximum using signal direction */
    if (pressure < previous_pressure)
    {
        if (rising_edge_seen)
        {
            int64_t interval =
                now_ms - last_beat_time_ms;

            if (last_beat_time_ms == 0 ||
                (interval >= BEAT_MIN_INTERVAL_MS &&
                 interval <= BEAT_MAX_INTERVAL_MS))
            {
                systolic_mmhg = beat_peak;
                diastolic_mmhg = beat_minimum;

                last_beat_time_ms = now_ms;

                beat_peak = pressure;
                beat_minimum = pressure;
            }
        }

        rising_edge_seen = false;
    }
    else if (pressure > previous_pressure)
    {
        rising_edge_seen = true;
    }

    previous_pressure = pressure;
}

/* =========================================================
   PRESET MANAGEMENT
   ========================================================= */

static void save_selected_preset(operating_preset_t preset)
{
    current_settings.operating_preset = (int)preset;

    if (settings_save(&current_settings))
    {
        printf("Preset saved successfully.\n");
    }
    else
    {
        printf("ERROR: Could not save preset.\n");
    }
}

static int get_preset_max_duty(void)
{
    int percentage = MEDIUM_PRESET_PERCENT;

    switch (current_preset)
    {
        case PRESET_LOW:
            percentage = LOW_PRESET_PERCENT;
            break;

        case PRESET_MEDIUM:
            percentage = MEDIUM_PRESET_PERCENT;
            break;

        case PRESET_HIGH:
            percentage = HIGH_PRESET_PERCENT;
            break;

        default:
            percentage = MEDIUM_PRESET_PERCENT;
            break;
    }

    return (PWM_MAX_DUTY * percentage) / 100;
}

static void print_preset(void)
{
    switch (current_preset)
    {
        case PRESET_LOW:
            printf("Preset: LOW (25%%)\n");
            break;

        case PRESET_MEDIUM:
            printf("Preset: MEDIUM (50%%)\n");
            break;

        case PRESET_HIGH:
            printf("Preset: HIGH (75%%)\n");
            break;

        default:
            printf("Preset: UNKNOWN\n");
            break;
    }
}

/* =========================================================
   GPTIMER CALLBACK
   ========================================================= */

static bool IRAM_ATTR sampling_timer_callback(
    gptimer_handle_t timer,
    const gptimer_alarm_event_data_t *event_data,
    void *user_ctx)
{
    BaseType_t higher_priority_task_woken = pdFALSE;

    vTaskNotifyGiveFromISR(
        control_task_handle,
        &higher_priority_task_woken
    );

    return higher_priority_task_woken == pdTRUE;
}

/* =========================================================
   TIMER INITIALIZATION
   ========================================================= */

static void sampling_timer_init(void)
{
    gptimer_handle_t timer = NULL;

    gptimer_config_t timer_config = {
        .clk_src = GPTIMER_CLK_SRC_DEFAULT,
        .direction = GPTIMER_COUNT_UP,
        .resolution_hz = 1000000
    };

    ESP_ERROR_CHECK(
        gptimer_new_timer(&timer_config, &timer)
    );

    gptimer_event_callbacks_t callbacks = {
        .on_alarm = sampling_timer_callback
    };

    ESP_ERROR_CHECK(
        gptimer_register_event_callbacks(
            timer,
            &callbacks,
            NULL
        )
    );

    gptimer_alarm_config_t alarm_config = {
        .alarm_count = SAMPLE_PERIOD_US,
        .reload_count = 0,
        .flags.auto_reload_on_alarm = true
    };

    ESP_ERROR_CHECK(
        gptimer_set_alarm_action(timer, &alarm_config)
    );

    ESP_ERROR_CHECK(gptimer_enable(timer));
    ESP_ERROR_CHECK(gptimer_start(timer));

    printf("Sampling timer started: %d Hz\n",
           SAMPLE_RATE_HZ);
}

/* =========================================================
   UART COMMAND PROCESSING
   ========================================================= */

static void process_command(char *command)
{
    if (strcmp(command, "START") == 0)
    {
        if (safety_is_tripped())
        {
            printf("Cannot START: Safety trip active.\n");
        }
        else
        {
            running = true;
            printf("System started.\n");
        }
    }
    else if (strcmp(command, "STOP") == 0)
    {
        running = false;

        pump_stop();
        hardware_all_leds_off();

        printf("System stopped. PWM = 0.\n");
    }
    else if (strcmp(command, "STATUS") == 0)
    {
        printf("Mode: %s\n",
               running ? "RUN" : "STOP");

        printf("Safety: %s\n",
               safety_is_tripped() ? "TRIPPED" : "NORMAL");

        printf("Pressure: %.2f mmHg\n",
               pressure_mmhg);

        printf("Filtered pressure: %.2f mmHg\n",
               filtered_pressure_mmhg);

        printf("Systolic: %.2f mmHg\n",
               systolic_mmhg);

        printf("Diastolic: %.2f mmHg\n",
               diastolic_mmhg);

        print_preset();
    }
    else if (strcmp(command, "RESET") == 0)
    {
        reset_requested = true;
        printf("Safety reset requested.\n");
    }
    else if (strcmp(command, "LOW") == 0)
    {
        current_preset = PRESET_LOW;
        save_selected_preset(PRESET_LOW);
    }
    else if (strcmp(command, "MEDIUM") == 0)
    {
        current_preset = PRESET_MEDIUM;
        save_selected_preset(PRESET_MEDIUM);
    }
    else if (strcmp(command, "HIGH") == 0)
    {
        current_preset = PRESET_HIGH;
        save_selected_preset(PRESET_HIGH);
    }
    else if (strcmp(command, "PRESET") == 0)
    {
        print_preset();
    }
    else if (strcmp(command, "HELP") == 0)
    {
        printf("\nCommands:\n");
        printf("START  - Start system\n");
        printf("STOP   - Stop system\n");
        printf("STATUS - Show status and pressure\n");
        printf("RESET  - Reset safety trip\n");
        printf("LOW    - LOW preset\n");
        printf("MEDIUM - MEDIUM preset\n");
        printf("HIGH   - HIGH preset\n");
        printf("PRESET - Show preset\n");
        printf("HELP   - Show commands\n");
    }
    else if (strlen(command) > 0)
    {
        printf("Unknown command: %s\n", command);
    }
}

/* =========================================================
   UART TASK
   ========================================================= */

static void uart_task(void *arg)
{
    char command[64];
    int index = 0;

    printf("UART command interface ready. Type HELP.\n");

    while (1)
    {
        int ch = getchar();

        if (ch == EOF)
        {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }

        if (ch == '\r' || ch == '\n')
        {
            if (index > 0)
            {
                command[index] = '\0';

                int start = 0;

                while (command[start] == ' ' ||
                       command[start] == '\t')
                {
                    start++;
                }

                int end = (int)strlen(command) - 1;

                while (end >= start &&
                       (command[end] == ' ' ||
                        command[end] == '\t'))
                {
                    command[end] = '\0';
                    end--;
                }

                if (start > 0)
                {
                    memmove(
                        command,
                        command + start,
                        strlen(command + start) + 1
                    );
                }

                for (int i = 0; command[i] != '\0'; i++)
                {
                    command[i] =
                        (char)toupper(
                            (unsigned char)command[i]
                        );
                }

                if (strlen(command) > 0)
                {
                    process_command(command);
                }

                index = 0;
            }
        }
        else if (ch == 8 || ch == 127)
        {
            if (index > 0)
                index--;
        }
        else if (ch >= 32 && ch <= 126)
        {
            if (index < (int)sizeof(command) - 1)
            {
                command[index++] = (char)ch;
            }
            else
            {
                printf("ERROR: Command too long.\n");
                index = 0;
            }
        }
    }
}

/* =========================================================
   MAIN APPLICATION
   ========================================================= */

void app_main(void)
{
    /* Initialize and load persistent settings */
    settings_init();

    settings_load(&current_settings);

    /* Use 250 mmHg as the default pressure limit */
    current_settings.pressure_limit =
        pressure_limit_to_adc(DEFAULT_PRESSURE_LIMIT_MMHG);

    if (current_settings.operating_preset >= PRESET_LOW &&
        current_settings.operating_preset <= PRESET_HIGH)
    {
        current_preset =
            (operating_preset_t)current_settings.operating_preset;
    }
    else
    {
        current_preset = PRESET_MEDIUM;
    }

    printf("\n========== PulseGuard ==========\n");
    printf("ASSESSMENT PROTOTYPE - NOT FOR MEDICAL USE\n");
    printf("Pressure range: 0-300 mmHg\n");
    printf("Default pressure limit: %.1f mmHg\n",
           DEFAULT_PRESSURE_LIMIT_MMHG);
    printf("Sampling target: %d Hz\n", SAMPLE_RATE_HZ);
    printf("CSV output target: %d Hz\n", CSV_OUTPUT_RATE_HZ);
    printf("================================\n");

    /* Initialize hardware */
    hardware_init();

    pump_init();
    pump_stop();

    hardware_all_leds_off();

    /* Watchdog subscription */
    esp_err_t wdt_add_result = esp_task_wdt_add(NULL);

    bool watchdog_subscribed = false;

    if (wdt_add_result == ESP_OK)
    {
        watchdog_subscribed = true;
    }
    else if (wdt_add_result == ESP_ERR_INVALID_STATE)
    {
        printf("Watchdog subscription already exists.\n");
    }
    else
    {
        printf("Watchdog error: %s\n",
               esp_err_to_name(wdt_add_result));
    }

    /* UART task */
    if (xTaskCreate(
            uart_task,
            "uart_task",
            4096,
            NULL,
            5,
            NULL) != pdPASS)
    {
        printf("ERROR: UART task creation failed.\n");
    }

    control_task_handle = xTaskGetCurrentTaskHandle();

    sampling_timer_init();

    /* Button debounce */
    int stable_button_state = 1;
    int last_button_reading = 1;
    int button_debounce_counter = 0;

    /* Output tracking */
    int previous_pressure_tenths = -1;
    int previous_level = -1;
    int previous_pwm = -1;
    int previous_preset = -1;

    bool previous_running = false;
    bool previous_safety = false;

    bool alert_printed = false;

    int csv_sample_counter = 0;

    printf("\n");
    printf("CSV_HEADER,timestamp_ms,adc,pressure_mmhg,filtered_mmhg,systolic_mmhg,diastolic_mmhg,level,pwm_percent,mode,safety,preset\n");

    while (1)
    {
        /* Wait for sampling timer */
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

        int64_t sample_start_us = esp_timer_get_time();

        int adc_value = hardware_read_potentiometer();

        bool adc_valid =
            (adc_value >= 0 && adc_value <= ADC_MAX_VALUE);

        /* Convert raw ADC directly to pressure */
        pressure_mmhg = adc_to_mmhg(adc_value);

        /*
         * FAST SAFETY PATH:
         * Check raw pressure before filtering or telemetry.
         */
        bool pressure_safe =
            safety_check_pressure(
                adc_value,
                current_settings.pressure_limit
            );

        if (!pressure_safe)
        {
            running = false;

            pump_stop();

            if (!alert_printed)
            {
                printf(
                    "SAFETY ALERT: Pressure above %.1f mmHg. Pump stopped.\n",
                    DEFAULT_PRESSURE_LIMIT_MMHG
                );

                alert_printed = true;
            }
        }

        /* Filter pressure for display and beat tracking */
        filtered_pressure_mmhg =
            pressure_filter(pressure_mmhg);

        update_beat_measurements(filtered_pressure_mmhg);

        /* Safety reset */
        if (reset_requested)
        {
            reset_requested = false;

            running = false;
            pump_stop();
            hardware_all_leds_off();

            if (safety_reset(
                    adc_value,
                    current_settings.pressure_limit))
            {
                alert_printed = false;

                printf("Safety reset successful.\n");
                printf("System remains STOPPED.\n");
            }
            else
            {
                printf(
                    "RESET DENIED: Pressure must be below %.1f mmHg.\n",
                    DEFAULT_PRESSURE_LIMIT_MMHG
                );
            }
        }

        /* Button debounce */
        int button_reading = hardware_read_button();

        if (button_reading != last_button_reading)
        {
            last_button_reading = button_reading;
            button_debounce_counter = 0;
        }
        else if (button_debounce_counter <
                 BUTTON_DEBOUNCE_SAMPLES)
        {
            button_debounce_counter++;
        }

        if (button_debounce_counter >=
                BUTTON_DEBOUNCE_SAMPLES &&
            stable_button_state != button_reading)
        {
            stable_button_state = button_reading;

            if (stable_button_state == 0)
            {
                if (!safety_is_tripped())
                {
                    running = !running;

                    if (!running)
                    {
                        pump_stop();
                    }

                    printf("Button: %s\n",
                           running ? "RUNNING" : "STOPPED");
                }
                else
                {
                    printf("Button ignored: Safety trip active.\n");
                }
            }
        }

        /* Calculate pressure level and requested PWM */
        int level = 0;
        int duty = 0;

        if (adc_valid)
        {
            level =
                (adc_value * LED_COUNT) / ADC_MAX_VALUE;

            if (level > LED_COUNT)
                level = LED_COUNT;

            duty =
                (adc_value * PWM_MAX_DUTY) / ADC_MAX_VALUE;
        }

        /* Preset limit */
        int preset_max_duty = get_preset_max_duty();

        /* Configured PWM limit */
        int configured_max_duty =
            current_settings.max_pwm_duty;

        if (configured_max_duty < 0)
            configured_max_duty = 0;

        if (configured_max_duty > PWM_MAX_DUTY)
            configured_max_duty = PWM_MAX_DUTY;

        int effective_max_duty = preset_max_duty;

        if (configured_max_duty < effective_max_duty)
        {
            effective_max_duty = configured_max_duty;
        }

        if (duty > effective_max_duty)
        {
            duty = effective_max_duty;
        }

        bool tripped = safety_is_tripped();

        /* Apply operating state and safety */
        if (!adc_valid || !running || tripped)
        {
            duty = 0;

            pump_stop();
            hardware_all_leds_off();

            if (tripped)
            {
                hardware_set_status_leds(false, true);
            }
        }
        else
        {
            hardware_set_pressure_leds(level);

            if (level >= 3)
            {
                hardware_set_status_leds(false, true);
            }
            else
            {
                hardware_set_status_leds(true, false);
            }
        }

        pump_set_duty(duty);

        int pwm_percent =
            (duty * 100) / PWM_MAX_DUTY;

        /* Print compact pressure status only when a displayed value changes */
        int pressure_tenths = (int)(pressure_mmhg * 10.0f + 0.5f);
        int preset_value = (int)current_preset;

        if (pressure_tenths != previous_pressure_tenths ||
            level != previous_level ||
            pwm_percent != previous_pwm ||
            tripped != previous_safety ||
            running != previous_running ||
            preset_value != previous_preset)
        {
            printf(
                "Pressure: %.1f mmHg | Level: %d/4 | PWM: %d%% | Mode: %s | Safety: %s | Preset: %s\n",
                pressure_mmhg,
                level,
                pwm_percent,
                running ? "RUN" : "STOP",
                tripped ? "TRIPPED" : "NORMAL",
                current_preset == PRESET_LOW ? "LOW" :
                current_preset == PRESET_MEDIUM ? "MEDIUM" : "HIGH"
            );

            previous_pressure_tenths = pressure_tenths;
            previous_level = level;
            previous_pwm = pwm_percent;
            previous_safety = tripped;
            previous_running = running;
            previous_preset = preset_value;
        }

        /* CSV streaming at nominal 5 Hz */
        csv_sample_counter++;

        if (csv_sample_counter >= CSV_SAMPLE_INTERVAL)
        {
            csv_sample_counter = 0;

            printf(
                "CSV,%lld,%d,%.2f,%.2f,%.2f,%.2f,%d,%d,%s,%s,%s\n",
                (long long)(esp_timer_get_time() / 1000),
                adc_value,
                pressure_mmhg,
                filtered_pressure_mmhg,
                systolic_mmhg,
                diastolic_mmhg,
                level,
                pwm_percent,
                running ? "RUN" : "STOP",
                tripped ? "TRIPPED" : "NORMAL",
                current_preset == PRESET_LOW ? "LOW" :
                current_preset == PRESET_MEDIUM ? "MEDIUM" : "HIGH"
            );
        }

        /* Feed watchdog */
        if (watchdog_subscribed)
        {
            esp_task_wdt_reset();
        }

        /*
         * Note: sample_start_us can be used to measure
         * execution duration during performance testing.
         */
        (void)sample_start_us;
    }
}
