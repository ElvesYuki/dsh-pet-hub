#pragma once
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"

// Isolated local playback measurement without the LVGL display owner.
esp_err_t round_display_probe_init(esp_lcd_panel_io_handle_t *, esp_lcd_panel_handle_t *);

struct RoundScanEdge { int64_t at; int period_us; };
void round_spinner_scan(bool enabled);
RoundScanEdge round_scan_edge();
