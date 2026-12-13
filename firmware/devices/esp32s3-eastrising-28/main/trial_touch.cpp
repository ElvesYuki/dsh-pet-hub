#include "trial_touch.h"
#include "display_io.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_log.h"
#include <cstring>

namespace {
constexpr gpio_num_t reset = GPIO_NUM_2;
constexpr gpio_num_t interrupt = GPIO_NUM_21;
i2c_master_dev_handle_t gt911;
bool held;

bool read_reg(uint16_t reg, uint8_t *data, size_t length) {
    const uint8_t addr[] = {uint8_t(reg >> 8), uint8_t(reg)};
    return i2c_master_transmit_receive(gt911, addr, sizeof(addr), data, length, 25) == ESP_OK;
}
} // namespace

bool trial_touch_start() {
    pinMode(reset, OUTPUT);
    pinMode(interrupt, OUTPUT);
    digitalWrite(reset, LOW);
    digitalWrite(interrupt, LOW);
    delay(20);
    digitalWrite(reset, HIGH);
    delay(50);
    ESP_ERROR_CHECK(gpio_set_direction(interrupt, GPIO_MODE_INPUT));
    delay(100);

    i2c_master_bus_config_t cfg{};
    cfg.i2c_port = I2C_NUM_0;
    cfg.sda_io_num = GPIO_NUM_8;
    cfg.scl_io_num = GPIO_NUM_9;
    cfg.clk_source = I2C_CLK_SRC_DEFAULT;
    cfg.glitch_ignore_cnt = 7;
    i2c_master_bus_handle_t bus;
    ESP_ERROR_CHECK(i2c_new_master_bus(&cfg, &bus));
    const uint8_t addresses[] = {0x5d, 0x14};
    for (const auto address : addresses) {
        if (i2c_master_probe(bus, address, 25) != ESP_OK) continue;
        i2c_device_config_t device{};
        device.dev_addr_length = I2C_ADDR_BIT_LEN_7;
        device.device_address = address;
        device.scl_speed_hz = 100000;
        ESP_ERROR_CHECK(i2c_master_bus_add_device(bus, &device, &gt911));
        uint8_t id[4] = {};
        if (read_reg(0x8140, id, sizeof(id)) && memcmp(id, "911", 3) == 0) {
            ESP_LOGI("display", "GT911 identified at 0x%02x; tap to change page", address);
            return true;
        }
        ESP_ERROR_CHECK(i2c_master_bus_rm_device(gt911));
    }
    ESP_ERROR_CHECK(i2c_del_master_bus(bus));
    ESP_LOGW("display", "GT911 identification failed; continuing with buttons");
    return false;
}

bool trial_touch_press() {
    uint8_t status;
    if (!read_reg(0x814e, &status, 1) || !(status & 0x80)) return false;
    const uint8_t count = status & 0x0f;
    uint8_t point[4];
    if (count && count <= 5 && !read_reg(0x8150, point, sizeof(point))) return false;
    const uint8_t clear[] = {0x81, 0x4e, 0};
    if (i2c_master_transmit(gt911, clear, sizeof(clear), 25) != ESP_OK) return false;
    bool pressed = count > 0 && count <= 5;
    bool first = pressed && !held;
    held = pressed;
    if (first) {
        ESP_LOGI("display", "Touch raw x=%u y=%u", point[0] + 256U * point[1], point[2] + 256U * point[3]);
    }
    return first;
}
