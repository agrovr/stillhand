#ifndef WS_H
#define WS_H
#include <stddef.h>
#define WS_TEXT_MAX 125
/* Writes the Sec-WebSocket-Accept value for a client key. out needs 29 bytes. */
void ws_accept(const char *key, char out[29]);
/* Parses one client frame. Returns bytes used, 0 if more are needed, -1 if the client must be dropped.
   *text_len is -1 for a control frame that can be ignored. text is NUL terminated. */
int ws_parse(const unsigned char *in, size_t n, char text[WS_TEXT_MAX + 1], int *text_len);
#endif
