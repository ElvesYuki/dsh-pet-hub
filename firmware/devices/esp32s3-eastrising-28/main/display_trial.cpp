#include "trial_touch.h"
#include "LCD.h"
#include "SSD2828.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_log.h"
#include "esp_timer.h"
#include <cstdio>

namespace {
constexpr gpio_num_t next_key = GPIO_NUM_11;
constexpr gpio_num_t brightness_key = GPIO_NUM_10;
constexpr int brightness_pct[] = {30, 60, 100};

void button(gpio_num_t pin) {
    ESP_ERROR_CHECK(gpio_set_direction(pin, GPIO_MODE_INPUT));
    ESP_ERROR_CHECK(gpio_set_pull_mode(pin, GPIO_PULLUP_ONLY));
}

void set_brightness(unsigned index) {
    ESP_ERROR_CHECK(ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, brightness_pct[index] * 1023 / 100));
    ESP_ERROR_CHECK(ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0));
    ESP_LOGI("display", "Backlight duty %d%%", brightness_pct[index]);
}

void backlight_init() {
    ledc_timer_config_t timer{};
    timer.speed_mode = LEDC_LOW_SPEED_MODE;
    timer.timer_num = LEDC_TIMER_0;
    timer.duty_resolution = LEDC_TIMER_10_BIT;
    timer.freq_hz = 5000;
    timer.clk_cfg = LEDC_AUTO_CLK;
    ESP_ERROR_CHECK(ledc_timer_config(&timer));
    ledc_channel_config_t channel{};
    channel.gpio_num = 14;
    channel.speed_mode = LEDC_LOW_SPEED_MODE;
    channel.channel = LEDC_CHANNEL_0;
    channel.timer_sel = LEDC_TIMER_0;
    ESP_ERROR_CHECK(ledc_channel_config(&channel));
}

void rectangle(int x, int y, int w, int h, unsigned color) {
    ER5517.Foreground_color_65k(color);
    ER5517.Line_Start_XY(x, y);
    ER5517.Line_End_XY(x + w - 1, y + h - 1);
    ER5517.Start_Square_Fill();
}

void text_at(int x, int y, const char *text, unsigned color = White) {
    ER5517.Foreground_color_65k(color);
    ER5517.Goto_Text_XY(x, y);
    char copy[64];
    snprintf(copy, sizeof(copy), "%s", text);
    ER5517.Show_String(copy);
}

void page(bool captions) {
    rectangle(0, 0, 480, 480, Black);
    ER5517.Background_color_65k(Black);
    ER5517.CGROM_Select_Internal_CGROM();
    ER5517.Font_Select_12x24_24x24();
    ER5517.Font_Width_X1();
    ER5517.Font_Height_X1();
    text_at(162, 65, "DISPLAY TRIAL");
    if (captions) {
        // Local raster of the fixed Chinese sample. Each run is a white horizontal strip.
        static const uint8_t runs[][3] = {
#include "caption_runs.inc"
        };
        for (const auto &run : runs) rectangle(144 + run[1], 188 + run[0], run[2], 1, White);
        text_at(138, 250, "Meeting at 10 AM.");
    } else {
        text_at(150, 298, "CH1 CH2 CH3 CH4");
    }
    text_at(144, 367, "SIMULATED INPUT", Cyan);
}

void meters(unsigned tick) {
    char timer[16];
    snprintf(timer, sizeof(timer), "%02u:%02u", (tick / 60) % 100, tick % 60);
    ER5517.Font_Width_X2();
    ER5517.Font_Height_X2();
    text_at(180, 135, timer);
    ER5517.Font_Width_X1();
    ER5517.Font_Height_X1();
    for (unsigned ch = 0; ch < 4; ++ch) {
        int level = 6 + int((tick * (7 + ch) + ch * 17) % 62);
        int x = 160 + int(ch) * 48;
        rectangle(x, 222, 22, 70 - level, Black);
        rectangle(x, 292 - level, 22, level, Green);
    }
}

void lcd_init() {
    gpio_set_level(GPIO_NUM_13, HIGH);
    pinMode(13, OUTPUT);
    gpio_set_level(GPIO_NUM_6, HIGH);
    SSD2828_Initial();
    ER5517.Parallel_Init();
    ER5517.HW_Reset();
    ER5517.System_Check_Temp();
    ER5517.initial();
    ER5517.Display_ON();
    ER5517.Select_Main_Window_16bpp();
    ER5517.Main_Image_Start_Address(0);
    ER5517.Main_Image_Width(480);
    ER5517.Main_Window_Start_XY(0, 0);
    ER5517.Canvas_Image_Start_address(0);
    ER5517.Canvas_image_width(480);
    ER5517.Active_Window_XY(0, 0);
    ER5517.Active_Window_WH(480, 480);
}
} // namespace

extern "C" void app_main() {
    button(next_key);
    button(brightness_key);
    // Explicit hardware opt-in after confirming the touch-version connector.
    delay(40);
    const bool request_touch = !gpio_get_level(next_key) && !gpio_get_level(brightness_key);
    backlight_init();
    trial_set_io_timeout(10000);
    lcd_init();
    unsigned brightness = 1;
    set_brightness(brightness);
    bool captions = false;
    const bool touch = request_touch && trial_touch_start();
    bool prev_next = !gpio_get_level(next_key);
    bool prev_brightness = !gpio_get_level(brightness_key);
    unsigned last_second = UINT32_MAX;
    page(captions);
    while (true) {
        trial_set_io_timeout(4000);
        bool next = gpio_get_level(next_key) == 0;
        bool change = gpio_get_level(brightness_key) == 0;
        if ((touch && trial_touch_press()) || (next && !prev_next)) {
            captions = !captions;
            page(captions);
            last_second = UINT32_MAX;
        }
        if (change && !prev_brightness) {
            brightness = (brightness + 1) % 3;
            set_brightness(brightness);
        }
        prev_next = next;
        prev_brightness = change;
        unsigned sec = unsigned(esp_timer_get_time() / 1000000);
        if (!captions && sec != last_second) meters(sec);
        last_second = sec;
        delay(40);
    }
}
