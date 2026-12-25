// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
// Host test of src/srm/aa_guard.c: the hook is started although /fs/ram3 is not mounted yet. An early 2012 unit
// (NBT_C12341I, discussion 278) starts HmiMain3D at 5 s and mounts /fs/ram3 at 8 s: the guard gave up there.
//   gcc -std=gnu99 -Wall -Wextra src/srm/test_aa_guard_host.c -o /tmp/tguard && /tmp/tguard
#include <dlfcn.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define ROOT "/tmp/nbt-aa-guard-host-test"
static const char *in_root(const char *path)
{
    static char out[4][400];
    static int k;
    k = (k + 1) & 3;
    snprintf(out[k], sizeof(out[k]), ROOT "%s", path);
    return out[k];
}
static char g_started;
static int hook_start(char slot, const char *dir) { (void)dir; g_started = slot; return 1; }

/* the guard's own calls, in ROOT */
#define open(path, ...) open(in_root(path), __VA_ARGS__)
#define access(path, mode) access(in_root(path), mode)
#define unlink(path) unlink(in_root(path))
#define rename(from, to) rename(in_root(from), in_root(to))
#define dlopen(path, flags) ((void *)1)
#define dlsym(lib, name) ((void *)hook_start)
#define constructor unused   /* called below, not before main() */
#include "aa_guard.c"
#undef open
#undef access

#define SLOT ROOT "/var/opt/hmi/data/rw/NbtAndroidAutoRT/slot-a"

static int run(const char *what, const char *setup, const char *marker)
{
    char text[32] = "";
    int fd, ok;
    if (system("rm -rf " ROOT " && mkdir -p " SLOT " && touch " SLOT "/libNbtAndroidAutoMain.so") || system(setup)) return 1;
    g_started = 0;
    nbt_aa_srm_guard_init();
    fd = open(ROOT MARK, O_RDONLY);
    if (fd >= 0) { if (read(fd, text, sizeof(text) - 1) < 0) text[0] = 0; close(fd); }
    ok = g_started == 'a' && strcmp(text, marker) == 0 && access(SLOT "/unproven", F_OK) == 0;
    printf("%s %s: hook %s, marker \"%.6s\"\n", ok ? "ok  " : "FAIL", what, g_started ? "started" : "not started", text);
    return !ok;
}

int main(void)
{
    int fail = run("/fs/ram3 mounted", "mkdir -p " ROOT "/fs/ram3", "slot=a\n");
    fail += run("/fs/ram3 not mounted yet", "true", "");   /* the hook writes it later */
    return fail != 0;
}
