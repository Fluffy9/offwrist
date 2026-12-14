#ifndef BAND_PACKET_H
#define BAND_PACKET_H
#include <stddef.h>
#include <stdint.h>

/*
 * Real-time packet from the Jstyle 2208 band (notify characteristic FFF7), 25 bytes,
 * little endian. Layout confirmed against 2,278 captured packets (every field
 * matched the vendor jar's decoding of the same bytes):
 *
 *   0       0x09          packet id
 *   1..4    steps (u32)
 *   5..8    value 1 (u32)  not identified
 *   9..12   value 2 (u32)  not identified
 *   13..16  value 3 (u32)  not identified
 *   17..20  value 4 (u32)  not identified
 *   21      heart rate, bpm (0 = no valid measurement)
 *   22..23  skin temperature, tenths of a degree C (u16)
 *   24      0x00          not identified
 */
#define BP_REALTIME_LEN 25
#define BP_REALTIME_ID 0x09

typedef struct {
    uint32_t steps;
    uint32_t unidentified[4];
    uint8_t heart_rate;
    int temp_c10; /* tenths of a degree C, e.g. 362 = 36.2 */
} bp_realtime_t;

/* Returns 0 on success, -1 if the buffer is not a real-time packet. */
int bp_parse_realtime(const uint8_t *buf, size_t len, bp_realtime_t *out);

/* Hex text to bytes. Returns the byte count, or -1 on bad input or overflow. */
int bp_hex_decode(const char *hex, uint8_t *out, size_t cap);

#endif
