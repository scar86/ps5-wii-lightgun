/* A tiny loopback web server for the calibration page: / and a /events stream. */
#ifndef GM_WEB_H
#define GM_WEB_H

/* Listens on 127.0.0.1:port; returns 0 on success. */
int web_open(int port);

/* Serves waiting requests and sends json to /events clients. Never blocks. */
void web_poll(const char *json);

/* Closes every connection and the listener. */
void web_close(void);

#endif
