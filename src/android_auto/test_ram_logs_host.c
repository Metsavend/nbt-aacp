/* Host test of native_service's logs in RAM (2026-12-21): log_ram_keep (the newest 3 session logs of a kind stay),
 * log_cut / log_cap (a log past 256 KB is cut back to its "===" line, and an O_APPEND writer goes on at the new end)
 * and spawn with logs off (/dev/null, but switch.log stays). Linux or the VM only, never on the car:
 *   gcc -std=gnu99 -O1 -w src/android_auto/test_ram_logs_host.c -o /tmp/test_ram_logs && /tmp/test_ram_logs */
#define main native_service_main
#include "nbt_native_service.c"
#undef main
#include <assert.h>

static void make(const char* name, long size, int age_s)
{
    struct timespec ts[2];
    FILE* f = fopen(name, "w");
    long i;
    assert(f);
    fprintf(f, "=== %s header\n", name);
    for (i = 0; i < size; ++i)
        fputc('x', f);
    fclose(f);
    clock_gettime(CLOCK_REALTIME, &ts[0]);
    ts[0].tv_sec -= age_s;
    ts[1] = ts[0];
    utimensat(AT_FDCWD, name, ts, 0);
}

static int exists(const char* name) { return access(name, F_OK) == 0; }

static long size_of(const char* name)
{
    struct stat st;
    return stat(name, &st) ? -1 : (long)st.st_size;
}

int main(void)
{
    char dir[] = "/tmp/nbt-ram-logs-XXXXXX", line[200];
    char* echo[] = {"/bin/echo", "AOA_PROTOCOL_OK", 0};
    FILE* f;
    Child c;
    int fd, i;
    assert(mkdtemp(dir) && !chdir(dir));

    /* the oldest of a kind goes, other kinds stay */
    make("carplay-1.log", 10, 50);
    make("carplay-2.log", 10, 40);
    make("carplay-3.log", 10, 30);
    make("capture-1.log", 10, 60);
    log_ram_keep(log_kind("carplay-4.log"));
    assert(!exists("carplay-1.log") && exists("carplay-2.log") && exists("carplay-3.log") && exists("capture-1.log"));

    /* past the limit: cut back to the first line and a line saying so; a small log stays */
    make("knob.log", 300000, 0);
    make("small.log", 100, 0);
    log_cap();
    assert(size_of("knob.log") < 200 && size_of("small.log") > 100);
    f = fopen("knob.log", "r");
    assert(f && fgets(line, sizeof(line), f) && !strncmp(line, "=== knob.log", 12));
    assert(fgets(line, sizeof(line), f) && strstr(line, "log cut at"));
    fclose(f);

    /* a writer with O_APPEND goes on at the new end (no hole where the cut part was) */
    make("app.log", 10, 0);
    fd = open("app.log", O_WRONLY | O_APPEND);
    for (i = 0; i < 3000; ++i)
        assert(write(fd, "0123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789\n",
                     101) == 101);
    log_cut("app.log");
    assert(write(fd, "after\n", 6) == 6);
    close(fd);
    assert(size_of("app.log") < 200);

    /* logs off: /dev/null, but switch.log is still written (native_service reads it) */
    g_logs_off = 1;
    c = spawn(echo, 0, "knob2.log");
    waitpid(c.pid, 0, 0);
    assert(!exists("knob2.log"));
    c = spawn(echo, 0, "switch.log");
    waitpid(c.pid, 0, 0);
    assert(log_has("switch.log", "AOA_PROTOCOL_OK"));

    printf("test_ram_logs_host: all passed (%s)\n", dir);
    return 0;
}
