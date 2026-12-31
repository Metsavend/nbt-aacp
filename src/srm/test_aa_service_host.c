// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
// Host test of src/srm/aa_service.h (boot-time install/update/uninstall service).
//   gcc -O2 -Wall -Wextra -fsanitize=address,undefined src/srm/test_aa_service_host.c -o /tmp/tsvc && /tmp/tsvc
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define ROOT "/tmp/nbt-aa-svc-host-test"
#define AA_SVC_DIR ROOT "/var/opt/hmi/data/rw/NbtAndroidAutoUpdate"
#define AA_SVC_REQUEST AA_SVC_DIR "/request"
#define AA_SVC_RT ROOT "/var/opt/hmi/data/rw/NbtAndroidAutoRT"
#define AA_SVC_PLUGIN ROOT "/var/opt/hmi/data/rw/Plugins/NbtAndroidAuto"
#define AA_SVC_PLUGINS_PARENT ROOT "/var/opt/hmi/data/rw/Plugins"
#define AA_SVC_SRM ROOT "/var/opt/sys"

#include "aa_service.h"

#define OUR_CFG "<SRM-config><EnvSpec><Value>/var/opt/sys/libnbt_aa_guard.so</Value></EnvSpec></SRM-config>"
#define SSH_CFG "<SRM-config><ToolSpec><Name>/../var/opt/sys/libsrm</Name></ToolSpec></SRM-config>"

static int g_n = 0, g_fail = 0;

static void check(const char *what, int ok)
{
    ++g_n;
    if (!ok) {
        ++g_fail;
        printf("FAIL %s\n", what);
    }
}

static void write_str(const char *path, const char *s, mode_t mode)
{
    char dir[512];
    const char *slash = strrchr(path, '/');
    int fd;
    if (slash && (size_t)(slash - path) < sizeof(dir)) {
        memcpy(dir, path, (size_t)(slash - path));
        dir[slash - path] = 0;
        (void)aa_svc_mkdir_p(dir);
    }
    fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, mode);
    if (fd >= 0) {
        (void)write(fd, s, strlen(s));
        close(fd);
        (void)chmod(path, mode);
    }
}

static int file_eq(const char *path, const char *want)
{
    char buf[256];
    int fd = open(path, O_RDONLY), n;
    if (fd < 0) return 0;
    n = (int)read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n < 0) return 0;
    buf[n] = 0;
    return strcmp(buf, want) == 0;
}

static mode_t file_mode(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 ? (st.st_mode & 0777) : 0;
}

static void reset_root(void)
{
    aa_svc_rm_rf(ROOT);
    (void)aa_svc_mkdir_p(ROOT "/var/opt/hmi/data/rw");
}

static void stage_package(const char *ver, int with_srm)
{
    write_str(AA_SVC_DIR "/slot/libNbtAndroidAutoMain.so", ver, 0755);
    write_str(AA_SVC_DIR "/slot/boot.sh", ver, 0700);
    write_str(AA_SVC_DIR "/slot/version", ver, 0644);
    write_str(AA_SVC_DIR "/plugin/libNbtAndroidAuto.so", "loader", 0755);
    write_str(AA_SVC_DIR "/plugin/NbtAndroidAuto.manifest", "manifest", 0644);
    write_str(AA_SVC_DIR "/rt/wifi.conf.default", "wifi", 0644);
    write_str(AA_SVC_DIR "/rt/wifi-firmware/fw.bin", "fwdata", 0644);
    if (with_srm) {
        write_str(AA_SVC_DIR "/sys/libnbt_aa_guard.so", "guard", 0755);
        write_str(AA_SVC_DIR "/sys/srm.cfg", OUR_CFG, 0644);
    }
}

int main(void)
{
    /* 1. No request -> AA_SVC_NONE */
    reset_root();
    check("no request", aa_service_process() == AA_SVC_NONE);

    /* 2. Fresh non-SRM install auto -> slot-a, bootstrap plugin already there */
    write_str(AA_SVC_PLUGIN "/libNbtAndroidAuto.so", "boot-loader", 0755);
    write_str(AA_SVC_PLUGIN "/NbtAndroidAuto.manifest", "boot-manifest", 0644);
    stage_package("v1\n", 0);
    write_str(AA_SVC_REQUEST, "install auto\n", 0644);
    check("fresh auto install", aa_service_process() == AA_SVC_INSTALLED);
    check("fresh slot file is a", file_eq(AA_SVC_RT "/slot", "a\n"));
    check("fresh slot-a main", file_eq(AA_SVC_RT "/slot-a/libNbtAndroidAutoMain.so", "v1\n"));
    check("fresh slot-a boot mode", file_mode(AA_SVC_RT "/slot-a/boot.sh") == 0700);
    check("fresh vid.dpi created", file_eq(AA_SVC_RT "/vid.dpi", "100\n"));
    check("fresh rt firmware moved", file_eq(AA_SVC_RT "/wifi-firmware/fw.bin", "fwdata"));
    check("fresh plugin swapped", file_eq(AA_SVC_PLUGIN "/libNbtAndroidAuto.so", "loader"));
    check("fresh staging removed", !aa_svc_exists(AA_SVC_DIR));
    check("fresh no srm files", !aa_svc_exists(AA_SVC_SRM "/srm.cfg"));

    /* 3. Update auto while slot-a is valid -> installs into slot-b, preserves slot-a and user settings */
    write_str(AA_SVC_RT "/vid.dpi", "140\n", 0644);
    write_str(AA_SVC_RT "/disabled", "", 0644);
    write_str(AA_SVC_RT "/slot-b/old_leftover", "stale", 0644);
    write_str(AA_SVC_RT "/slot-b/proven", "", 0644);
    stage_package("v2\n", 0);
    write_str(AA_SVC_REQUEST, "install auto\n", 0644);
    check("auto update -> b", aa_service_process() == AA_SVC_INSTALLED);
    check("slot file now b", file_eq(AA_SVC_RT "/slot", "b\n"));
    check("slot-b updated", file_eq(AA_SVC_RT "/slot-b/version", "v2\n"));
    check("slot-b stale removed", !aa_svc_exists(AA_SVC_RT "/slot-b/old_leftover"));
    check("slot-b proven cleared", !aa_svc_exists(AA_SVC_RT "/slot-b/proven"));
    check("slot-a fallback intact", file_eq(AA_SVC_RT "/slot-a/version", "v1\n"));
    check("vid.dpi preserved", file_eq(AA_SVC_RT "/vid.dpi", "140\n"));
    check("disabled cleared", !aa_svc_exists(AA_SVC_RT "/disabled"));

    /* 4. SRM install when /var/opt/sys is a symlink to another directory (regression test for lstat bug) */
    (void)aa_svc_mkdir_p(ROOT "/real_sys");
    check("symlink /var/opt/sys", symlink(ROOT "/real_sys", AA_SVC_SRM) == 0);
    write_str(AA_SVC_SRM "/libnbt_aa_hook.so", "legacy-hook", 0755);
    stage_package("v3\n", 1);
    write_str(AA_SVC_REQUEST, "install a\n", 0644);
    check("srm install through symlinked sys", aa_service_process() == AA_SVC_INSTALLED);
    check("slot file now a", file_eq(AA_SVC_RT "/slot", "a\n"));
    check("srm guard installed", file_eq(AA_SVC_SRM "/libnbt_aa_guard.so", "guard"));
    check("srm guard mode 755", file_mode(AA_SVC_SRM "/libnbt_aa_guard.so") == 0755);
    check("srm.cfg installed", file_eq(AA_SVC_SRM "/srm.cfg", OUR_CFG));
    check("legacy global hook removed", !aa_svc_exists(AA_SVC_SRM "/libnbt_aa_hook.so"));

    /* 5. Corrupt/incomplete staging (missing libNbtAndroidAutoMain.so) fails safely and clears request */
    write_str(AA_SVC_DIR "/slot/version", "broken\n", 0644);
    write_str(AA_SVC_REQUEST, "install b\n", 0644);
    check("incomplete staging returns error", aa_service_process() == AA_SVC_ERROR);
    check("request cleared after error", !aa_svc_exists(AA_SVC_REQUEST));
    check("next boot not stuck in error", aa_service_process() == AA_SVC_NONE);
    check("slot-b untouched after error", file_eq(AA_SVC_RT "/slot-b/version", "v2\n"));
    check("slot file untouched after error", file_eq(AA_SVC_RT "/slot", "a\n"));

    /* 5b. SWIP re-extraction of same version while slot-a is unproven: must refuse and preserve unproven */
    write_str(AA_SVC_RT "/slot-a/unproven", "", 0644);
    stage_package("v3\n", 1);
    write_str(AA_SVC_REQUEST, "install auto\n", 0644);
    check("same version over unproven (auto) skipped", aa_service_process() == AA_SVC_NONE);
    check("slot-a unproven preserved (auto)", aa_svc_exists(AA_SVC_RT "/slot-a/unproven"));
    check("staging cleaned after unproven skip (auto)", !aa_svc_exists(AA_SVC_DIR));

    stage_package("v3\n", 1);
    write_str(AA_SVC_REQUEST, "install a\n", 0644);
    check("same version over unproven (explicit a) skipped", aa_service_process() == AA_SVC_NONE);
    check("slot-a unproven preserved (explicit a)", aa_svc_exists(AA_SVC_RT "/slot-a/unproven"));
    check("staging cleaned after unproven skip (explicit)", !aa_svc_exists(AA_SVC_DIR));

    /* 5c. Newer version over unproven slot-a MUST install and clear unproven */
    stage_package("v4\n", 1);
    write_str(AA_SVC_REQUEST, "install auto\n", 0644);
    check("newer version over unproven installs", aa_service_process() == AA_SVC_INSTALLED);
    check("slot-a has v4", file_eq(AA_SVC_RT "/slot-a/version", "v4\n"));
    check("slot-a unproven cleared by newer version", !aa_svc_exists(AA_SVC_RT "/slot-a/unproven"));
    check("slot selected a", file_eq(AA_SVC_RT "/slot", "a\n"));

    /* 5d. SWIP re-extraction of same version when selected slot already runs v4 (valid, SRM already present): skip */
    stage_package("v4\n", 1);
    write_str(AA_SVC_REQUEST, "install auto\n", 0644);
    check("same version over valid selected slot skipped", aa_service_process() == AA_SVC_NONE);
    check("slot-b still v2 (no ping-pong)", file_eq(AA_SVC_RT "/slot-b/version", "v2\n"));
    check("staging cleaned after valid skip", !aa_svc_exists(AA_SVC_DIR));

    /* 5e. Non-SRM -> SRM upgrade with SAME version string MUST install when srm.cfg is absent */
    (void)unlink(AA_SVC_SRM "/srm.cfg");
    stage_package("v4\n", 1);
    write_str(AA_SVC_REQUEST, "install auto\n", 0644);
    check("same version non-SRM -> SRM upgrade installs", aa_service_process() == AA_SVC_INSTALLED);
    check("srm.cfg restored", aa_svc_exists(AA_SVC_SRM "/srm.cfg"));
    check("slot-b now has v4", file_eq(AA_SVC_RT "/slot-b/version", "v4\n"));
    check("slot switched to b", file_eq(AA_SVC_RT "/slot", "b\n"));

    /* 6. Uninstall removes srm.cfg, guard, plugin, RT, staging */
    write_str(AA_SVC_REQUEST, "uninstall\n", 0644);
    check("uninstall", aa_service_process() == AA_SVC_UNINSTALLED);
    check("srm.cfg gone", !aa_svc_exists(AA_SVC_SRM "/srm.cfg"));
    check("guard gone", !aa_svc_exists(AA_SVC_SRM "/libnbt_aa_guard.so"));
    check("plugin gone", !aa_svc_exists(AA_SVC_PLUGIN));
    check("rt gone", !aa_svc_exists(AA_SVC_RT));
    check("update dir gone", !aa_svc_exists(AA_SVC_DIR));

    /* 7. A srm.cfg that isn't ours (an SSH tool's) outlives an install without SRM and its uninstall */
    write_str(AA_SVC_SRM "/srm.cfg", SSH_CFG, 0644);
    stage_package("v5\n", 0);
    write_str(AA_SVC_REQUEST, "install auto\n", 0644);
    check("install next to a foreign srm.cfg", aa_service_process() == AA_SVC_INSTALLED);
    write_str(AA_SVC_REQUEST, "uninstall\n", 0644);
    check("uninstall next to a foreign srm.cfg", aa_service_process() == AA_SVC_UNINSTALLED);
    check("foreign srm.cfg kept", file_eq(AA_SVC_SRM "/srm.cfg", SSH_CFG));
    check("rt gone, foreign srm.cfg", !aa_svc_exists(AA_SVC_RT));

    /* 8. The only version, its first start cut short (the driver locked the car): the stick puts it on once more, not for ever */
    reset_root();
    stage_package("v6\n", 0);
    write_str(AA_SVC_REQUEST, "install auto\n", 0644);
    check("first install", aa_service_process() == AA_SVC_INSTALLED);
    write_str(AA_SVC_RT "/slot-a/unproven", "", 0644);
    stage_package("v6\n", 0);
    write_str(AA_SVC_REQUEST, "install auto\n", 0644);
    check("the only version goes on again", aa_service_process() == AA_SVC_INSTALLED);
    check("and it starts", aa_svc_valid_slot('a') && file_eq(AA_SVC_RT "/slot", "a\n"));
    write_str(AA_SVC_RT "/slot-a/unproven", "", 0644);
    stage_package("v6\n", 0);
    write_str(AA_SVC_REQUEST, "install auto\n", 0644);
    check("not a third time (a stick left in)", aa_service_process() == AA_SVC_NONE && !aa_svc_valid_slot('a'));
    stage_package("v7\n", 0);
    write_str(AA_SVC_REQUEST, "install auto\n", 0644);
    check("another version does", aa_service_process() == AA_SVC_INSTALLED && aa_svc_valid_slot('a'));

    /* 9. That second go fails to install, or goes into the other slot: the mark stays where it was */
    reset_root();
    stage_package("v8\n", 0);
    write_str(AA_SVC_REQUEST, "install auto\n", 0644);
    check("v8 first install", aa_service_process() == AA_SVC_INSTALLED);
    write_str(AA_SVC_RT "/slot-a/unproven", "", 0644);
    stage_package("v8\n", 0);
    (void)unlink(AA_SVC_DIR "/slot/libNbtAndroidAutoMain.so");
    write_str(AA_SVC_REQUEST, "install auto\n", 0644);
    check("a package without its library: not installed", aa_service_process() == AA_SVC_ERROR);
    check("and slot a keeps its mark", !aa_svc_valid_slot('a'));
    write_str(AA_SVC_RT "/slot", "b\n", 0644);   /* b was picked last, but is empty */
    stage_package("v8\n", 0);
    write_str(AA_SVC_REQUEST, "install auto\n", 0644);
    check("into slot b", aa_service_process() == AA_SVC_INSTALLED && aa_svc_valid_slot('b'));
    check("slot a still keeps its mark", !aa_svc_valid_slot('a'));

    aa_svc_rm_rf(ROOT);
    printf("%d checks, %d failed\n", g_n, g_fail);
    return g_fail != 0;
}
