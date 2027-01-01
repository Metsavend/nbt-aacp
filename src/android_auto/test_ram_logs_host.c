/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 *
 * Host test of native_service's log limits (log_limit), through spawn and report as the service uses them:
 *   gcc -std=gnu99 -O1 -w src/android_auto/test_ram_logs_host.c -o /tmp/test_ram_logs && /tmp/test_ram_logs
 * (exit 0 = every check passed; it writes into /tmp/nbt-tests/ram_logs) */
#include <sys/statvfs.h>
static int g_free = 0;   /* per cent of the RAM disk */
static int test_statvfs(struct statvfs* v)
{
    v->f_blocks = 100;
    v->f_bavail = g_free;
    return 0;
}
#define statvfs(path, v) test_statvfs(v)
#define main native_service_main
#include "nbt_native_service.c"
#undef main

static int g_failed;
static void check(int ok, const char* what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    g_failed += !ok;
}

static long kb(const char* name)
{
    struct stat st;
    return stat(name, &st) ? -1 : (long)st.st_size / 1024;
}

static void add(const char* name, int size_kb)
{
    FILE* f = fopen(name, "a");
    while (size_kb--)
        fprintf(f, "%-1023d\n", size_kb);
    fclose(f);
}

static int has(const char* name, const char* text)
{
    char cmd[200];
    snprintf(cmd, sizeof(cmd), "grep -q '%s' %s", text, name);
    return !system(cmd);
}

int main(void)
{
    char* writer[] = {"/bin/sh", "-c", "echo first; seq 1 2000000; touch one; while ! test -e go; do sleep 0.02; done; echo last", 0};
    char* session[] = {"/bin/sh", "-c", "seq 1 100000", 0};
    char* quiet[] = {"/bin/true", 0};
    char name[60];
    int i, n, left, most = 0;
    Child c;
    setvbuf(stdout, 0, _IOLBF, 0);
    if (system("rm -rf /tmp/nbt-tests/ram_logs && mkdir -p /tmp/nbt-tests/ram_logs/run /tmp/nbt-tests/ram_logs/kept") ||
        chdir("/tmp/nbt-tests/ram_logs/run"))
        return 2;

    /* five hours as on the car, and files that are not our logs */
    add("carplay-1.log", 1900);
    add("nbt_decoder-1.log", 1000);
    add("knob.log", 900);
    add("../nbt-aa-plugin.log", 300);
    add("nbt_carplay", 9000);
    add("../hmi.log", 9000);
    report("running", 1);
    check(kb("carplay-1.log") == 1900 && kb("nbt_decoder-1.log") == 1000 && kb("knob.log") == 900, "a long normal drive: no log is touched");

    /* a program repeats an error, 14 MB, and goes on */
    c = spawn(writer, 0, "wifi.log");
    while (access("one", F_OK))
        usleep(10000);
    i = kb("wifi.log");
    g_free = 50;
    report("running", 1);
    check(kb("wifi.log") == i, "nothing is cut while half of the RAM disk is free");
    g_free = 49;
    report("running", 1);
    check(i > 14000 && kb("wifi.log") == 1536 + 16, "its log keeps its first 16 KB and its newest 1.5 MB");
    close(open("go", O_CREAT | O_WRONLY, 0600));
    waitpid(c.pid, 0, 0);
    check(has("wifi.log", "^=== wifi.log ") && has("wifi.log", "^first$") && has("wifi.log", "KB cut out here$") &&
          has("wifi.log", "^2000000$") && has("wifi.log", "^last$") && kb("wifi.log") == 1536 + 16, "the program goes on at the new end");
    check(kb("carplay-1.log") == 1900 && kb("knob.log") == 900, "the other logs are whole");

    add("../nbt-cluster.log", 26000);
    report("running", 1);
    check(kb("../nbt-cluster.log") == 512 + 16 && kb("../nbt-aa-plugin.log") == 300, "the same outside our folder, a full RAM disk");
    check(kb("nbt_carplay") == 9000 && kb("../hmi.log") == 9000, "programs and iDrive's files stay as they are");

    /* a phone that connects over and over: 200 sessions of 6 s and 575 KB, 112 MB */
    for (i = 2; i <= 200; ++i) {
        snprintf(name, sizeof(name), "carplay-%u.log", i % LOG_SESSIONS);
        c = spawn(session, 0, name);
        waitpid(c.pid, 0, 0);
        for (n = 0; n < 3; ++n)
            report("running", i);
        for (left = n = 0; n < LOG_SESSIONS; ++n) {
            snprintf(name, sizeof(name), "carplay-%d.log", n);
            left += kb(name);
        }
        most = left > most ? left : most;
    }
    check(most > 2 * 1024 && most < 6 * 1024 && has("carplay-0.log", "^100000$") && has("knob.log", "KB cut out here$"), "200 sessions stay under the limit");

    g_log_dir = "../kept";
    c = spawn(quiet, 0, "carplay-1.log");
    waitpid(c.pid, 0, 0);
    check(has("../kept/carplay-1.log", ", persistent:"), "persistent logging: a session's log goes there");
    add("../kept/carplay-1.log", 10000);
    report("running", 1);
    i = kb("../kept/carplay-1.log");
    add("../kept/carplay-1.log", 1000);
    report("running", 1);
    check(i == 10000 && kb("../kept/carplay-1.log") == 2560 + 16, "10 MB there");
    c = spawn(quiet, 0, "btlink.log");
    waitpid(c.pid, 0, 0);
    check(has("../kept/btlink.log", ", persistent:"), "the phones' Bluetooth log too");
    c = spawn(quiet, 0, "btlink.log");
    waitpid(c.pid, 0, 0);
    check(!system("test `grep -c '^=== btlink.log' ../kept/btlink.log` = 2"), "it keeps the runs before: how the last one ended");
    printf(g_failed ? "%d checks failed\n" : "all checks passed\n", g_failed);
    return g_failed != 0;
}
