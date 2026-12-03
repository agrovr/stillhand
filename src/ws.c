#include "ws.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static uint32_t rol(uint32_t x, int n) { return x << n | x >> (32 - n); }

static void sha1_block(uint32_t h[5], const unsigned char *p) {
    uint32_t w[80], a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
    for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[i*4] << 24 | p[i*4+1] << 16 | p[i*4+2] << 8 | p[i*4+3];
    for (int i = 16; i < 80; i++) w[i] = rol(w[i-3] ^ w[i-8] ^ w[i-14] ^ w[i-16], 1);
    for (int i = 0; i < 80; i++) {
        uint32_t f = i < 20 ? (b & c) | (~b & d) : i < 40 ? b ^ c ^ d : i < 60 ? (b & c) | (b & d) | (c & d) : b ^ c ^ d;
        static const uint32_t k[4] = { 0x5A827999, 0x6ED9EBA1, 0x8F1BBCDC, 0xCA62C1D6 };
        uint32_t t = rol(a, 5) + f + e + k[i / 20] + w[i];
        e = d; d = c; c = rol(b, 30); b = a; a = t;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
}

void ws_accept(const char *key, char out[29]) {
    unsigned char m[128] = { 0 };
    uint32_t h[5] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 };
    /* 24 character key + 36 character constant = 60 bytes, so always two blocks */
    size_t n = (size_t)snprintf((char *)m, 64, "%.24s258EAFA5-E914-47DA-95CA-C5AB0DC85B11", key);
    m[n] = 0x80;
    m[126] = (unsigned char)(n * 8 >> 8);
    m[127] = (unsigned char)(n * 8);
    sha1_block(h, m);
    sha1_block(h, m + 64);
    unsigned char d[21] = { 0 };
    for (int i = 0; i < 20; i++) d[i] = (unsigned char)(h[i / 4] >> (24 - 8 * (i % 4)));
    static const char b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    for (int i = 0, o = 0; i < 21; i += 3) {
        uint32_t v = d[i] << 16 | d[i+1] << 8 | d[i+2];
        for (int s = 18; s >= 0; s -= 6) out[o++] = b64[v >> s & 63];
    }
    out[27] = '=';
    out[28] = 0;
}

int ws_parse(const unsigned char *in, size_t n, char text[WS_TEXT_MAX + 1], int *text_len) {
    if (n < 2) return 0;
    int op = in[0] & 15, len = in[1] & 127;
    if (!(in[0] & 0x80) || (in[0] & 0x70) || !(in[1] & 0x80) || len > WS_TEXT_MAX) return -1;
    if (op != 1 && op != 9 && op != 10) return -1;           /* text, ping, pong; anything else ends it */
    if (n < (size_t)len + 6) return 0;
    for (int i = 0; i < len; i++) text[i] = (char)(in[6 + i] ^ in[2 + i % 4]);
    text[len] = 0;
    *text_len = op == 1 ? len : -1;
    return len + 6;
}
