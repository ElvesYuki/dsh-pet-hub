#include "display_io.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static constexpr gpio_num_t clock_pin = GPIO_NUM_12;
static constexpr gpio_num_t mosi_pin = GPIO_NUM_4;
static constexpr gpio_num_t miso_pin = GPIO_NUM_5;
static int64_t deadline_us;

void trial_set_io_timeout(unsigned ms) {
    deadline_us = esp_timer_get_time() + int64_t(ms) * 1000;
}
void pinMode(int pin, int) {
    auto gpio = static_cast<gpio_num_t>(pin);
    // LT7683 reset is a bidirectional open-collector net.
    ESP_ERROR_CHECK(gpio_set_direction(gpio, gpio == GPIO_NUM_1 ? GPIO_MODE_OUTPUT_OD : GPIO_MODE_OUTPUT));
}
void digitalWrite(int pin, int value) {
    gpio_set_level(static_cast<gpio_num_t>(pin), value);
}
void delay(unsigned ms) {
    vTaskDelay(pdMS_TO_TICKS(ms) + 1);
}
void delayMicroseconds(unsigned us) {
    esp_rom_delay_us(us);
}
void trial_display_bus_init() {
    pinMode(clock_pin, OUTPUT);
    pinMode(mosi_pin, OUTPUT);
    digitalWrite(clock_pin, LOW);
    digitalWrite(GPIO_NUM_13, HIGH);
    ESP_ERROR_CHECK(gpio_set_direction(miso_pin, GPIO_MODE_INPUT));
}
uint8_t trial_display_transfer(uint8_t value) {
    if (esp_timer_get_time() > deadline_us) {
        ESP_LOGE("display", "Controller timeout. Check CON1, 3.3 V, SPI straps and reset. Press EN to retry.");
        gpio_set_level(GPIO_NUM_13, HIGH);
        gpio_set_level(GPIO_NUM_6, HIGH);
        vTaskSuspend(nullptr);
    }
    // Slow mode 0 for short breakout wires. Both controllers share MOSI and CLK.
    uint8_t result = 0;
    for (int bit = 7; bit >= 0; --bit) {
        gpio_set_level(mosi_pin, (value >> bit) & 1);
        esp_rom_delay_us(1);
        gpio_set_level(clock_pin, HIGH);
        esp_rom_delay_us(1);
        result = uint8_t((result << 1) | gpio_get_level(miso_pin));
        gpio_set_level(clock_pin, LOW);
    }
    return result;
}
