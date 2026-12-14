#include "band_packet.h"

static uint32_t u32le(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

int bp_parse_realtime(const uint8_t *buf, size_t len, bp_realtime_t *out) {
    if (!buf || !out || len != BP_REALTIME_LEN || buf[0] != BP_REALTIME_ID) return -1;
    out->steps = u32le(buf + 1);
    for (int i = 0; i < 4; i++) out->unidentified[i] = u32le(buf + 5 + 4 * i);
    out->heart_rate = buf[21];
    out->temp_c10 = (int)((unsigned)buf[22] | (unsigned)buf[23] << 8);
    return 0;
}

static int nib(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

int bp_hex_decode(const char *hex, uint8_t *out, size_t cap) {
    size_t n = 0;
    if (!hex) return -1;
    while (hex[0] && hex[1]) {
        int hi = nib(hex[0]), lo = nib(hex[1]);
        if (hi < 0 || lo < 0 || n >= cap) return -1;
        out[n++] = (uint8_t)(hi << 4 | lo);
        hex += 2;
    }
    return hex[0] ? -1 : (int)n;
}
