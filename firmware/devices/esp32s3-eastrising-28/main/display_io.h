// ESP-IDF bindings for the pinned manufacturer display driver.
#pragma once

#include <stdint.h>

#define PROGMEM
#define pgm_read_byte(address) (*(const uint8_t *)(address))
enum { LOW = 0, HIGH = 1, OUTPUT = 1 };
void pinMode(int pin, int mode);
void digitalWrite(int pin, int value);
void delay(unsigned ms);
void delayMicroseconds(unsigned us);
void trial_display_bus_init();
uint8_t trial_display_transfer(uint8_t value);
void trial_set_io_timeout(unsigned ms);
