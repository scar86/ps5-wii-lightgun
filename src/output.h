/* Where the results go: notifications, the mouse stream and the virtual pad. */
#ifndef GM_OUTPUT_H
#define GM_OUTPUT_H

#include "engine.h"

/* Shows a message on screen (PS5) or prints it (PC), and logs it. */
void out_notify(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/* Opens the UDP mouse stream; returns 0 on success. */
int out_stream_open(const char *host, int port);

/* Sends one "GM1 x y buttons on_screen" datagram. */
void out_stream_send(const mouse_state_t *m);

/* Registers the virtual DualSense; returns 0 on success, -1 where unsupported. */
int out_pad_open(void);

/* Submits one pad frame; does nothing while no pad is registered. */
void out_pad_send(const pad_state_t *p);

/* Removes the virtual pad, if any. */
void out_pad_close(void);

/* Opens a page in the console's browser (prints it on a PC). */
void out_open_browser(const char *url);

/* Removes the virtual pad and closes the stream. */
void out_close(void);

#endif
