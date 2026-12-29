/* Host test: the calibration page and its event stream over loopback. */
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "../src/web.h"

#define PORT 18377

static int request(const char *req)
{
    struct sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = htons(PORT);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0 || connect(fd, (struct sockaddr *)&a, sizeof(a)) != 0) return -1;
    if (send(fd, req, strlen(req), 0) < 0) return -1;
    return fd;
}

/* Reads for a moment, polling the server, until want shows up. */
static int expect(int fd, const char *json, const char *want)
{
    static char buf[65536];
    size_t len = 0;
    for (int i = 0; i < 200; i++) {
        web_poll(json);
        usleep(5000);
        ssize_t n = recv(fd, buf + len, sizeof(buf) - 1 - len, MSG_DONTWAIT);
        if (n > 0) len += (size_t)n;
        buf[len] = 0;
        if (strstr(buf, want)) return 1;
    }
    printf("missing %s in: %.300s\n", want, buf);
    return 0;
}

int main(void)
{
    if (web_open(PORT) != 0) return 1;
    int page = request("GET / HTTP/1.1\r\n\r\n");
    int events = request("GET /events HTTP/1.1\r\n\r\n");
    int other = request("GET /nope HTTP/1.1\r\n\r\n");
    int ok = expect(page, "{}", "</script>") && expect(other, "{}", "404") &&
             expect(events, "{\"mode\":\"a\"}", "data: {\"mode\":\"a\"}") &&
             expect(events, "{\"mode\":\"b\"}", "data: {\"mode\":\"b\"}");
    close(events);
    for (int i = 0; i < 100; i++) { /* a page that went away must not stop the server */
        web_poll(i % 2 ? "{\"n\":1}" : "{\"n\":2}");
        usleep(20000);
    }
    web_close();
    printf("web test %s\n", ok ? "OK" : "FAILED");
    return !ok;
}
