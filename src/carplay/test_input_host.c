/* nbt_carplay host test: the key lines of input.fifo as knob HID reports (cp_input.c's line()).
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Kammelleon
 * Copyright (C) 2026 Valentin Radu (the turns read together, held while the iPhone is behind, 2026-12-19)
 *
 *   gcc -std=gnu99 -Wall -Wextra -Isrc/carplay src/carplay/test_input_host.c -lpthread -o test_input
 *   ./test_input        (exit 0 = every check passed)
 *
 * Checks what a tilt sends (the end of the axis in its direction, the rest report TILT_MS later, nothing on the
 * release), and that turns, the push and BACK send what they did. Turns go out at the end of what one read of
 * input.fifo gave (wheel_flush, as input_thread does): added up into one report (at most 127 a report) and one rest,
 * a key after turns sending the turns first, inverted with --knob-invert.
 */
#include "cp_input.c"

struct cp_options g_opt;
volatile int g_stop;
volatile int g_call_status;
volatile long long audio_key_ms;
volatile int audio_playing;

static struct { unsigned uid, n; unsigned char r[4]; long long at; } g_sent[32];
static unsigned g_count;
static int g_bad;

long long ms_now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

void airplay_hid(unsigned uid, const unsigned char* report, unsigned n)
{
    if (g_count < 32 && n <= 4) {
        g_sent[g_count].uid = uid;
        g_sent[g_count].n = n;
        memcpy(g_sent[g_count].r, report, n);
        g_sent[g_count].at = ms_now();
        g_count++;
    }
}

void say(const char* f, ...) { (void)f; }
void audio_media_pause(void) {}
void audio_media_resume(void) {}
void audio_media_skip(void) {}
void airplay_siri(void) {}
void airplay_request_ui(const char* url) { (void)url; }
int airplay_connected(void) { return 1; }
static int g_backlog;   /* the iPhone's unanswered event messages, as the test sets them */
int airplay_event_backlog(void) { return g_backlog; }
int file_read(const char* path, void* buf, unsigned max) { (void)path; (void)buf; (void)max; return -1; }

static void check(const char* what, int ok)
{
    printf("%-58s %s\n", what, ok ? "ok" : "WRONG");
    g_bad += !ok;
}

static int knob_is(unsigned i, int buttons, int x, int y, int wheel)
{
    return i < g_count && g_sent[i].uid == HID_KNOB && g_sent[i].n == 4 && g_sent[i].r[0] == buttons &&
           (signed char)g_sent[i].r[1] == x && (signed char)g_sent[i].r[2] == y && (signed char)g_sent[i].r[3] == wheel;
}

int main(void)
{
    static const struct { const char *down, *up, *name; int x, y; } tilt[] = {
        {"K 19 1", "K 19 0", "tilt up: y -127, then rest", 0, -127},
        {"K 20 1", "K 20 0", "tilt down: y 127, then rest", 0, 127},
        {"K 21 1", "K 21 0", "tilt left: x -127, then rest", -127, 0},
        {"K 22 1", "K 22 0", "tilt right: x 127, then rest", 127, 0}};
    unsigned i;
    for (i = 0; i < 4; i++) {
        long long held;
        g_count = 0;
        line(tilt[i].down);
        check(tilt[i].name, g_count == 2 && knob_is(0, 0, tilt[i].x, tilt[i].y, 0) && knob_is(1, 0, 0, 0, 0));
        held = g_count == 2 ? g_sent[1].at - g_sent[0].at : -1;
        printf("    held %lld ms\n", held);
        check("    the rest report comes 80 ms later (70..200 on this PC)", held >= 70 && held <= 200);
        g_count = 0;
        line(tilt[i].up);
        check("    nothing on the release", g_count == 0);
    }
    g_count = 0;
    line("R 65536 2");
    wheel_flush(0);
    check("turn 2: one report with wheel 2, then rest",
          g_count == 2 && knob_is(0, 0, 0, 0, 2) && knob_is(1, 0, 0, 0, 0));
    g_count = 0;
    line("R 65536 -1");
    wheel_flush(0);
    check("turn -1: wheel -1, then rest", g_count == 2 && knob_is(0, 0, 0, 0, -1) && knob_is(1, 0, 0, 0, 0));
    g_count = 0;
    line("K 23 1");
    line("K 21 1");
    line("K 23 0");
    check("push held over a tilt: select stays in the tilt's reports",
          g_count == 4 && knob_is(0, 1, 0, 0, 0) && knob_is(1, 1, -127, 0, 0) && knob_is(2, 1, 0, 0, 0) &&
              knob_is(3, 0, 0, 0, 0));
    g_count = 0;
    line("K 4 1");
    line("K 4 0");
    check("BACK: back held, then released", g_count == 2 && knob_is(0, 4, 0, 0, 0) && knob_is(1, 0, 0, 0, 0));
    /* the turns read together (the knob turned fast; car 2026-12-19: two messages a step left the event connection
     * behind) */
    g_count = 0;
    for (i = 0; i < 5; i++)
        line("R 65536 1");
    wheel_flush(0);
    check("five turns in one read: one report of 5, then rest",
          g_count == 2 && knob_is(0, 0, 0, 0, 5) && knob_is(1, 0, 0, 0, 0));
    g_count = 0;
    line("R 65536 1");
    line("R 65536 -1");
    wheel_flush(0);
    check("one up and one down in one read: nothing sent", g_count == 0);
    g_count = 0;
    line("R 65536 1");
    line("R 65536 1");
    line("K 23 1");
    line("R 65536 -1");
    wheel_flush(0);
    line("K 23 0");
    check("turns, a push, a turn: 2 and rest first, then the push, -1 and rest",
          g_count == 6 && knob_is(0, 0, 0, 0, 2) && knob_is(1, 0, 0, 0, 0) && knob_is(2, 1, 0, 0, 0) &&
              knob_is(3, 1, 0, 0, -1) && knob_is(4, 1, 0, 0, 0) && knob_is(5, 0, 0, 0, 0));
    g_count = 0;
    line("R 65536 100");
    line("R 65536 100");
    wheel_flush(0);
    check("200 steps: 127, 73, then rest",
          g_count == 3 && knob_is(0, 0, 0, 0, 127) && knob_is(1, 0, 0, 0, 73) && knob_is(2, 0, 0, 0, 0));
    g_opt.knob_invert = 1;
    g_count = 0;
    for (i = 0; i < 5; i++)
        line("R 65536 1");
    wheel_flush(0);
    check("inverted: one report of -5, then rest", g_count == 2 && knob_is(0, 0, 0, 0, -5) && knob_is(1, 0, 0, 0, 0));
    g_opt.knob_invert = 0;
    g_count = 0;
    wheel_flush(0);
    check("nothing read: nothing sent", g_count == 0);
    /* the iPhone behind (more than WHEEL_BACKLOG unanswered): turns held and added up, sent once it caught up */
    g_backlog = 10;
    g_count = 0;
    line("R 65536 1");
    wheel_flush(0);
    line("R 65536 1");
    line("R 65536 1");
    wheel_flush(0);
    check("iPhone behind: turns held", g_count == 0);
    g_backlog = 2;
    wheel_flush(0);
    check("caught up: one report of 3, then rest", g_count == 2 && knob_is(0, 0, 0, 0, 3) && knob_is(1, 0, 0, 0, 0));
    g_backlog = 10;
    g_count = 0;
    line("R 65536 1");
    wheel_flush(0);
    line("K 23 1");
    check("iPhone behind, a push: the turn first, then the push",
          g_count == 3 && knob_is(0, 0, 0, 0, 1) && knob_is(1, 0, 0, 0, 0) && knob_is(2, 1, 0, 0, 0));
    line("K 23 0");
    g_count = 0;
    line("R 65536 2");
    wheel_flush(0);
    usleep((WHEEL_HOLD_MS + 50) * 1000);
    wheel_flush(0);
    check("iPhone behind for WHEEL_HOLD_MS: sent anyway", g_count == 2 && knob_is(0, 0, 0, 0, 2) && knob_is(1, 0, 0, 0, 0));
    g_backlog = 0;
    printf(g_bad ? "FAILED: %d\n" : "all as intended\n", g_bad);
    return g_bad != 0;
}
