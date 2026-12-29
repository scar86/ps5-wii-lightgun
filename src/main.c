/* ps5-wii-lightgun: DolphinBar + Wiimote as a pointer on a jailbroken PS5 (or a Linux PC). */
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "output.h"
#include "usb.h"
#include "web.h"

#ifdef __PROSPERO__
#define DATA_DIR "/data/ps5-wii-lightgun"
#define OLD_DATA_DIR "/data/gunmote-ps5"
#else
#define DATA_DIR "."
#endif
#define CONFIG_FILE DATA_DIR "/config.ini"
#define CAL_FILE DATA_DIR "/calibration2.txt"
#define CONTROL_PORT 5567

static volatile sig_atomic_t g_quit;

static void on_signal(int sig) { (void)sig; g_quit = 1; }

static double now(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

static void send_sequence(usb_bar_t *bar, int slot, const wm_output_t *seq, size_t count)
{
    for (size_t i = 0; i < count; i++) {
        if (usb_bar_write(bar, slot, seq[i].data, seq[i].len) != 0)
            printf("ps5-wii-lightgun: slot %d write of report 0x%02x failed\n", slot, seq[i].data[0]);
        if (seq[i].wait_ms) usleep(seq[i].wait_ms * 1000);
    }
}

static void send_init(usb_bar_t *bar, int slot)
{
    size_t count;
    const wm_output_t *seq = wm_init_sequence(&count);
    send_sequence(bar, slot, seq, count);
}

#ifndef GM_PROBE
static void send_sleep(usb_bar_t *bar, int slot)
{
    size_t count;
    const wm_output_t *seq = wm_sleep_sequence(&count);
    send_sequence(bar, slot, seq, count);
}

static const char *const CORNERS[4] = { "TOP LEFT", "TOP RIGHT", "BOTTOM RIGHT", "BOTTOM LEFT" };

/* Binds the loopback control port; a running copy is told to quit first. */
static int control_open(void)
{
    struct sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = htons(CONTROL_PORT);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) return -1;
    /* Never send from s: that would give it a port of its own and bind would fail. */
    int out = socket(AF_INET, SOCK_DGRAM, 0);
    /* The old copy can take several seconds to let go of the bar and the pad. */
    for (int i = 0; i <= 150; i++) {
        if (bind(s, (struct sockaddr *)&a, sizeof(a)) == 0) {
            if (i) printf("ps5-wii-lightgun: the old copy quit after %.1f s\n", i / 10.0);
            if (out >= 0) close(out);
            return s;
        }
        if (i < 150) {
            sendto(out, "quit", 4, 0, (struct sockaddr *)&a, sizeof(a));
            usleep(100000);
        }
    }
    if (out >= 0) close(out);
    close(s);
    return -1;
}

static int control_quit(int s)
{
    char buf[8];
    return s >= 0 && recv(s, buf, sizeof(buf), MSG_DONTWAIT) == 4 && !memcmp(buf, "quit", 4);
}

static void cal_load(homography_t *h)
{
    FILE *f = fopen(CAL_FILE, "r");
    if (!f) return;
    int n = 0;
    while (n < 9 && fscanf(f, "%lf", &h->h[n]) == 1) n++;
    h->valid = n == 9;
    fclose(f);
}

static void cal_save(const homography_t *h)
{
    FILE *f = fopen(CAL_FILE, "w");
    if (!f) {
        out_notify("could not save " CAL_FILE);
        return;
    }
    for (int i = 0; i < 9; i++) fprintf(f, "%.17g\n", h->h[i]);
    fclose(f);
}

/* What the calibration page should be showing. */
static const char *g_mode = "idle";

static void open_page(const engine_t *e)
{
    char url[64];
    snprintf(url, sizeof(url), "http://127.0.0.1:%d/", e->cfg.web_port);
    out_open_browser(url);
}

/* Plugs or unplugs the virtual controller to match engine.pad_on. */
static void apply_pad(engine_t *e)
{
    static int open;
    if (e->pad_on && !open) {
        if (out_pad_open() != 0) {
            e->pad_on = 0;
            out_notify("no virtual controller");
            return;
        }
        open = 1;
        out_notify("virtual controller connected (Home + A removes it)");
    } else if (!e->pad_on && open) {
        pad_state_t idle = { .left_x = 128, .left_y = 128, .right_x = 128, .right_y = 128 };
        out_pad_send(&idle);
        out_pad_close();
        open = 0;
        out_notify("virtual controller removed");
    }
}

static void publish(const engine_t *e)
{
    char json[320];
    snprintf(json, sizeof(json),
             "{\"mode\":\"%s\",\"corner\":%d,\"x\":%.4f,\"y\":%.4f,\"on\":%d,"
             "\"shots\":%u,\"pad\":%d,"
             "\"tgt\":[%.3f,%.3f,%.3f,%.3f],\"page\":[%.4f,%.4f,%.4f,%.4f]}",
             g_mode, e->cal_corner, e->mouse.x, e->mouse.y, e->mouse.on_screen, e->shots,
             e->pad_on, e->target[0], e->target[1], e->target[2], e->target[3],
             e->page[0], e->page[1], e->page[2], e->page[3]);
    web_poll(json);
}

static void handle_event(engine_t *e, int ev)
{
    switch (ev) {
    case GM_EVENT_CAL_START:
        /* A redo keeps the page that is already open. */
        if (e->cfg.calibration_page && strcmp(g_mode, "verify")) open_page(e);
        g_mode = "corners";
        out_notify("calibration: aim at the %s target and press B (A cancels)", CORNERS[0]);
        break;
    case GM_EVENT_CAL_CORNER:
        out_notify("aim at the %s target and press B", CORNERS[e->cal_corner]);
        break;
    case GM_EVENT_CAL_VERIFY:
        g_mode = "verify";
        out_notify("try it: B shoots, + saves, - redoes, A discards");
        break;
    case GM_EVENT_CAL_DONE:
        cal_save(&e->cal);
        g_mode = "saved";
        out_notify("calibration saved");
        break;
    case GM_EVENT_CAL_FAILED:
        g_mode = "failed";
        out_notify("calibration failed: corners too close together, try again");
        break;
    case GM_EVENT_CAL_CANCEL:
        g_mode = "cancelled";
        out_notify("calibration cancelled");
        break;
    case GM_EVENT_PAD_TOGGLE:
        apply_pad(e);
        break;
    case GM_EVENT_PROFILE:
        out_notify("profile: %s", e->cfg.active == GM_PROFILE_MEDIA ? "media" : "gun");
        break;
    default:
        break;
    }
}

static int run(void)
{
    gm_config_t cfg;
    config_defaults(&cfg);
    mkdir(DATA_DIR, 0777);
    config_load(&cfg, CONFIG_FILE);

    int ctl = control_open();
    if (ctl < 0) { /* two copies would share the DolphinBar and both drive the console */
        out_notify("another copy is still running: quit it with + - Home, then send this again");
        return 1;
    }
    if (out_stream_open(cfg.udp_host, cfg.udp_port) != 0)
        out_notify("mouse stream off: bad udp_host %s", cfg.udp_host);

    static engine_t engine;
    engine_init(&engine, &cfg);
    cal_load(&engine.cal);

    if (web_open(cfg.web_port) != 0) out_notify("calibration page off: port %d busy", cfg.web_port);
    engine.pad_on = cfg.vpad && cfg.vpad_start;
    apply_pad(&engine);

    usb_bar_t *bar = NULL;
    int player = -1, waiting_told = 0, asleep = 0;
    double last_active = 0;
    double last_report = 0, last_init[GM_SLOTS] = { 0 };

    out_notify("running (%s). + - calibrate, Home + A controller, + - Home quit",
               engine.cal.valid ? "calibrated" : "not calibrated");

    int replaced = 0;
    while (!g_quit && !(replaced = control_quit(ctl))) {
        publish(&engine);
        if (!bar) {
            bar = usb_bar_open(0);
            if (!bar) {
                if (!waiting_told++) out_notify("waiting for the DolphinBar (mode 4)");
                for (int i = 0; i < 20 && !g_quit; i++) {
                    usleep(50000);
                    publish(&engine);
                }
                continue;
            }
            waiting_told = 0;
            out_notify("DolphinBar connected");
        }

        uint8_t buf[64];
        int slot = 0;
        int n = usb_bar_read(bar, &slot, buf, sizeof(buf), 20);
        double t = now();
        if (n < 0) {
            out_notify("DolphinBar disconnected");
            usb_bar_close(bar);
            bar = NULL;
            player = -1;
            asleep = 0;
            engine_neutral(&engine);
            engine.pad_on = 0;
            apply_pad(&engine);
            continue;
        }
        if (!asleep && player >= 0 && t - last_report > 2.0) { /* Wiimote went quiet: let go of everything */
            player = -1;
            engine_neutral(&engine);
            engine.pad_on = 0; /* the DualSense is free again */
            apply_pad(&engine);
            out_stream_send(&engine.mouse);
        }
        /* Idle: stop the camera to save batteries. The controller stays plugged in. */
        if (!asleep && player >= 0 && cfg.idle_minutes > 0 && t - last_active > cfg.idle_minutes * 60) {
            send_sleep(bar, player);
            asleep = 1;
            engine_neutral(&engine);
            out_pad_send(&engine.pad);
            out_stream_send(&engine.mouse);
            out_notify("sleeping to save battery: press a button");
            continue;
        }
        if (n == 0) continue;

        if (asleep) { /* wake on a button, or on the same Wiimote reconnecting */
            if (n < 3 || (buf[0] != WM_REPORT_STATUS && buf[0] < 0x30)) continue;
            wm_report_t press = { .buttons = (uint16_t)(((buf[1] << 8) | buf[2]) & WM_BUTTON_MASK) };
            if (!press.buttons && !(buf[0] == WM_REPORT_STATUS && slot == player)) continue;
            asleep = 0;
            player = slot;
            if (engine.cfg.active == GM_PROFILE_MEDIA) { /* a remote should act on the first press */
                handle_event(&engine, engine_step(&engine, &press, t));
                out_pad_send(&engine.pad);
            } else { /* never let the waking press fire a shot */
                engine.prev_buttons = engine.swallow = press.buttons;
            }
            send_init(bar, slot);
            last_init[slot] = last_report = last_active = now();
            out_notify("awake");
            continue;
        }

        /* A Wiimote that just connected, or lost its mode, is not sending 0x33 yet. */
        if (buf[0] == WM_REPORT_STATUS || (buf[0] >= 0x30 && buf[0] != WM_REPORT_EXT_IR)) {
            if (t - last_init[slot] > 1.0) {
                send_init(bar, slot);
                last_init[slot] = now();
            }
            continue;
        }

        wm_report_t report;
        if (wm_parse(buf, (size_t)n, &report) != 0) continue;
        if (player < 0) {
            player = slot;
            last_active = t;
            out_notify("Wiimote %d ready", slot + 1);
        }
        if (slot != player) continue; /* one player for now */
        last_report = t;
        if (report.buttons) last_active = t;

        int ev = engine_step(&engine, &report, t);
        if (ev == GM_EVENT_QUIT) break;
        handle_event(&engine, ev);
        out_pad_send(&engine.pad);
        out_stream_send(&engine.mouse);
    }

    if (replaced) out_notify("a newer copy is taking over");
    engine_neutral(&engine);
    out_pad_send(&engine.pad);
    /* A newer copy carries on with the Wiimote as it is. */
    if (bar && player >= 0 && !asleep && !replaced) send_sleep(bar, player);
    usb_bar_close(bar);
    web_close();
    out_close();
    if (ctl >= 0) close(ctl);
    out_notify("stopped");
    return 0;
}
#else
/* Probe: logs what the console exposes and what the Wiimote sends, for 40 seconds. */
static int run(void)
{
    out_notify("probe: scanning USB");
    usb_bar_t *bar = usb_bar_open(1);
    if (!bar) {
        out_notify("probe: DolphinBar not found (is it in mode 4?)");
        return 1;
    }
    out_notify("probe: press 1+2 on the Wiimote, then move it (40 s)");

    bar_t tracked = { 0 };
    double start = now(), last_init[GM_SLOTS] = { 0 }, last_print = 0;
    unsigned seen[GM_SLOTS] = { 0 }, ir = 0, total = 0;
    while (!g_quit && now() - start < 40) {
        uint8_t buf[64];
        int slot = 0;
        int n = usb_bar_read(bar, &slot, buf, sizeof(buf), 100);
        if (n < 0) {
            out_notify("probe: read failed");
            break;
        }
        if (n == 0) continue;
        double t = now();
        total++;
        if (seen[slot]++ < 8) {
            printf("slot %d len %d:", slot, n);
            for (int i = 0; i < n && i < 22; i++) printf(" %02x", buf[i]);
            printf("\n");
            fflush(stdout);
        }
        if (buf[0] != WM_REPORT_EXT_IR && t - last_init[slot] > 2.0) {
            printf("slot %d: sending IR setup\n", slot);
            send_init(bar, slot);
            last_init[slot] = now();
        }
        wm_report_t r;
        if (wm_parse(buf, (size_t)n, &r) != 0) continue;
        double x, y;
        int have = pointer_bar(&tracked, r.ir, &x, &y) == 0;
        ir += have;
        if (t - last_print > 0.5) {
            last_print = t;
            printf("slot %d buttons %04x", slot, r.buttons);
            for (int i = 0; i < 4; i++)
                if (r.ir[i].visible) printf(" ir%d=(%d,%d)", i, r.ir[i].x, r.ir[i].y);
            printf("\n");
            fflush(stdout);
        }
    }
    usb_bar_close(bar);
    out_notify("probe done: %u reports, %u with two IR points", total, ir);
    return 0;
}
#endif

#ifdef GM_PROBE
#define LOG_FILE DATA_DIR "/probe.log"

/* Runs the probe with its output in LOG_FILE, then replays it to the sender. */
static int run_logged(void)
{
    mkdir(DATA_DIR, 0777);
    int sender = dup(STDOUT_FILENO);
    int log = open(LOG_FILE, O_RDWR | O_CREAT | O_TRUNC, 0666);
    if (log < 0 || sender < 0) return run();
    dup2(log, STDOUT_FILENO);
    int rc = run();
    fflush(stdout);
    char buf[512];
    ssize_t n;
    lseek(log, 0, SEEK_SET);
    while ((n = read(log, buf, sizeof(buf))) > 0)
        if (write(sender, buf, (size_t)n) != n) break;
    dup2(sender, STDOUT_FILENO);
    close(log);
    close(sender);
    return rc;
}
#define run run_logged
#endif

int main(void)
{
    signal(SIGPIPE, SIG_IGN); /* the loader's socket may close while we keep running */
    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    setvbuf(stdout, NULL, _IOLBF, 0);
#ifdef __PROSPERO__
    /* Keep the settings and calibration of the builds that used the old name. */
    if (access(DATA_DIR, F_OK) != 0 && rename(OLD_DATA_DIR, DATA_DIR) == 0)
        printf("ps5-wii-lightgun: moved " OLD_DATA_DIR " to " DATA_DIR "\n");
#endif
    return run();
}
