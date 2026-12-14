#ifndef DISPLAY_CORE_H
#define DISPLAY_CORE_H
#include "http_core.h"
#include <stddef.h>
#include <stdint.h>

/*
 * Draws the hub's status screen into a pixel buffer: a big banner (colour = alarm level), four tiles
 * (heart rate, skin temperature, band, phone link) and the last few events. Pure code, no graphics
 * library, so it can be tested and previewed on any computer. Layout follows the buffer size.
 * Pixels are 0xAARRGGBB; with swap_rb they are 0xAABBGGRR for displays that want the other order.
 */
void dc_render(uint32_t *px, int w, int h, int stride_px, const hc_state_t *s, const hc_log_t *log,
               unsigned long long now_ms, int swap_rb);

/* Plain-words text for an alarm level and reason, e.g. "BAND TAKEN OFF (SKIN TEMPERATURE DROPPED)". */
const char *dc_reason_text(const char *level, const char *reason);
/* "12 S AGO", "3 MIN AGO", "2 H AGO" */
void dc_format_ago(char *out, size_t cap, unsigned long long ms);

#endif
