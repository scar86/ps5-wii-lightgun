/* Non-blocking, single-threaded HTTP for one page and its server-sent events. */
#include "web.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#define CLIENTS 8
#define MIN_GAP_S 0.016
#define KEEPALIVE_S 0.5

static const char PAGE[] =
#include "page_html.h"
    ;

typedef struct {
    int fd;
    int events; /* subscribed to /events */
} client_t;

static int g_listen = -1;
static client_t g_clients[CLIENTS];
static char g_last[320];
static double g_sent_at;

static double seconds(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

static void drop(client_t *c)
{
    if (c->fd >= 0) close(c->fd);
    c->fd = -1;
    c->events = 0;
}

/* Sends all of it, waiting at most ~100 ms for a slow reader. */
static int send_all(int fd, const char *data, size_t len)
{
    for (int tries = 0; len && tries < 100;) {
        ssize_t n = send(fd, data, len, 0);
        if (n > 0) {
            data += n;
            len -= (size_t)n;
        } else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            usleep(1000);
            tries++;
        } else {
            return -1;
        }
    }
    return len ? -1 : 0;
}

int web_open(int port)
{
    for (int i = 0; i < CLIENTS; i++) g_clients[i].fd = -1;
    g_listen = socket(AF_INET, SOCK_STREAM, 0);
    if (g_listen < 0) return -1;
    int on = 1;
    setsockopt(g_listen, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
    struct sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = htons((uint16_t)port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(g_listen, (struct sockaddr *)&a, sizeof(a)) != 0 || listen(g_listen, CLIENTS) != 0 ||
        fcntl(g_listen, F_SETFL, O_NONBLOCK) != 0) {
        close(g_listen);
        g_listen = -1;
        return -1;
    }
    return 0;
}

static void accept_clients(void)
{
    for (;;) {
        int fd = accept(g_listen, NULL, NULL);
        if (fd < 0) return;
        fcntl(fd, F_SETFL, O_NONBLOCK);
        client_t *slot = &g_clients[0]; /* all busy: the first one makes room */
        for (int i = 0; i < CLIENTS; i++)
            if (g_clients[i].fd < 0) {
                slot = &g_clients[i];
                break;
            }
        drop(slot);
        slot->fd = fd;
    }
}

static void serve(client_t *c)
{
    char req[1024];
    ssize_t n = recv(c->fd, req, sizeof(req) - 1, 0);
    if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return;
    if (n <= 0) {
        drop(c);
        return;
    }
    if (c->events) return; /* nothing more is expected from a subscriber */
    req[n] = 0;

    char head[200];
    if (!strncmp(req, "GET /events", 11)) {
        static const char ev[] = "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\n"
                                 "Cache-Control: no-store\r\n\r\n";
        if (send_all(c->fd, ev, sizeof(ev) - 1) != 0) {
            drop(c);
            return;
        }
        c->events = 1;
        g_last[0] = 0; /* the new page gets the state at once */
        return;
    }
    if (!strncmp(req, "GET / ", 6)) {
        int len = snprintf(head, sizeof(head),
                           "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\n"
                           "Content-Length: %zu\r\nCache-Control: no-store\r\n"
                           "Connection: close\r\n\r\n", sizeof(PAGE) - 1);
        if (send_all(c->fd, head, (size_t)len) == 0) send_all(c->fd, PAGE, sizeof(PAGE) - 1);
    } else {
        static const char no[] = "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n"
                                 "Connection: close\r\n\r\n";
        send_all(c->fd, no, sizeof(no) - 1);
    }
    drop(c);
}

void web_poll(const char *json)
{
    if (g_listen < 0) return;
    accept_clients();
    for (int i = 0; i < CLIENTS; i++)
        if (g_clients[i].fd >= 0) serve(&g_clients[i]);

    double t = seconds();
    if (t - g_sent_at < MIN_GAP_S) return;
    if (!strcmp(json, g_last) && t - g_sent_at < KEEPALIVE_S) return;
    g_sent_at = t;
    snprintf(g_last, sizeof(g_last), "%s", json);

    char msg[360];
    int len = snprintf(msg, sizeof(msg), "data: %s\n\n", g_last);
    for (int i = 0; i < CLIENTS; i++) {
        client_t *c = &g_clients[i];
        /* A frame that does not go out whole would corrupt the stream: drop the page. */
        if (c->fd >= 0 && c->events && send(c->fd, msg, (size_t)len, 0) != len) drop(c);
    }
}

void web_close(void)
{
    for (int i = 0; i < CLIENTS; i++) drop(&g_clients[i]);
    if (g_listen >= 0) close(g_listen);
    g_listen = -1;
}
