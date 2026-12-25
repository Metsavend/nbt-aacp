// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
/* libnbt_aa_guard.so: the tiny global library srm.cfg puts into HmiMain3D's LD_PRELOAD through <EnvSpec>.
 *
 * It runs before HmiMain3D's main() and decides whether the chosen slot's hook may be loaded:
 *   - with NbtAndroidAutoRT/disabled or a USB stick carrying disable_aacp.txt it does nothing;
 *   - it reads NbtAndroidAutoRT/slot and takes that slot when it is valid, else the other one when valid;
 *     valid means slot-<x>/libNbtAndroidAutoMain.so exists and slot-<x>/unproven is absent (as aa_loader.c);
 *   - with no valid slot it does nothing, normal loader behaviour is untouched;
 *   - if the chosen slot has no `proven` mark it creates `unproven` before loading anything, so a crash in
 *     the hook or plugin leaves the mark and the slot is not tried again; a proven slot is not marked (it
 *     stays proven);
 *   - first it applies a pending install/uninstall request through the shared aa_service.h (the same service
 *     aa_loader.c runs in normal coded mode);
 *   - it writes /fs/ram3/nbt-aa-srm (slot=<x>, tells the loader and the plugin that SRM is running; an early 2012
 *     unit, NBT_C12341I, mounts /fs/ram3 only 3 s after HmiMain3D's start: the hook writes it then),
 *     dlopens the slot's own libnbt_aa_hook.so and calls its nbt_aa_hook_start(slot, slot_dir) entry.
 * If the hook cannot be loaded or its entry fails, the SRM marker is removed; an unproven mark made here
 * stays. The real plugin's 2-minute proof removes unproven and writes proven (aa_entry_plugin.cpp).
 *
 * The hook lives in the slot, so a slot's plugin and its matching hook are versioned and proven together.
 * No crash counter, no other state. Built with qcc (scripts/build_qnx.py); links only libc.
 */
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <dlfcn.h>
#include "aa_service.h"

#define RT "/var/opt/hmi/data/rw/NbtAndroidAutoRT/"
#define MARK "/fs/ram3/nbt-aa-srm"
#define HOOK_NAME "libnbt_aa_hook.so"
#define MAIN "libNbtAndroidAutoMain.so"

static int exists(const char *path) { return access(path, F_OK) == 0; }

static int read_small(const char *path, char *buf, int size)
{
    int fd = open(path, O_RDONLY), n;
    if (fd < 0) return -1;
    n = (int)read(fd, buf, (unsigned)(size - 1));
    close(fd);
    if (n < 0) return -1;
    buf[n] = 0;
    return n;
}

static char selected_slot(void)
{
    char buf[32];
    int i, n = read_small(RT "slot", buf, sizeof(buf));
    for (i = 0; i < n; ++i) {
        if (buf[i] == 'b' || buf[i] == 'B') return 'b';
        if (buf[i] == 'a' || buf[i] == 'A') return 'a';
    }
    return 'a';
}

static void slot_path(char *out, char slot, const char *name)
{
    snprintf(out, 160, RT "slot-%c/%s", slot, name);
}

static int valid(char slot)
{
    char path[160];
    slot_path(path, slot, MAIN);
    if (!exists(path)) return 0;
    slot_path(path, slot, "unproven");
    return !exists(path);
}

static void write_marker(char slot)
{
    char text[24], tmp[64];
    int fd, n, ok;
    snprintf(text, sizeof(text), "slot=%c\n", slot);
    snprintf(tmp, sizeof(tmp), MARK ".tmp");
    fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return;
    n = (int)strlen(text);
    ok = write(fd, text, (unsigned)n) == n;
    close(fd);
    if (ok && rename(tmp, MARK) == 0) return;
    unlink(tmp);
    unlink(MARK);
}

__attribute__((constructor)) static void nbt_aa_srm_guard_init(void)
{
    typedef int (*start_fn)(char, const char *);
    char sel, run, slotdir[160], unproven[160], proven[160], hookpath[200];
    int had_proven, fd, svc;
    void *hook;
    start_fn start;

    unlink(MARK);
    svc = aa_service_process();
    if (svc == AA_SVC_UNINSTALLED || svc == AA_SVC_ERROR) return;
    if (exists(RT "disabled") || exists("/fs/usb0/disable_aacp.txt") || exists("/fs/usb1/disable_aacp.txt"))
        return;

    sel = selected_slot();
    if (valid(sel)) run = sel;
    else if (valid(sel == 'a' ? 'b' : 'a')) run = sel == 'a' ? 'b' : 'a';
    else return;

    snprintf(slotdir, sizeof(slotdir), RT "slot-%c/", run);
    snprintf(unproven, sizeof(unproven), "%sunproven", slotdir);
    snprintf(proven, sizeof(proven), "%sproven", slotdir);
    had_proven = exists(proven);

    /* A proven slot stays proven; only an unproven/new slot gets the crash mark. Flush immediately so a hard
     * watchdog reboot before QNX6's periodic metadata commit cannot lose the mark. */
    if (!had_proven) {
        fd = open(unproven, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd < 0) return;
        (void)fsync(fd);
        close(fd);
        sync();
    }
    write_marker(run);

    snprintf(hookpath, sizeof(hookpath), "%s%s", slotdir, HOOK_NAME);
    hook = dlopen(hookpath, RTLD_NOW | RTLD_LOCAL);
    if (!hook) { unlink(MARK); return; }
    start = (start_fn)dlsym(hook, "nbt_aa_hook_start");
    if (!start) { unlink(MARK); return; }
    if (!start(run, slotdir)) {
        unlink(MARK);
        /* A clean refusal (e.g. build scanner mismatch) is not a crash: undo an unproven mark made here so
         * switching srm-mode or falling back to the coded loader can still use this slot. */
        if (!had_proven) unlink(unproven);
        return;
    }
}
