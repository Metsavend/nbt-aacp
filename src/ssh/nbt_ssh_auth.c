/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu */
/* Dropbear's login on the head unit: the web interface's user and password, and whoever has them is root
 * (docs/REMOTE.md). Compiled into dropbear; dropbear_config.h makes these two its getpwnam() and crypt(), so Dropbear's
 * own files stay as they are.
 *
 * nbt_remote starts dropbear for one connection with NBT_SSH_USER and NBT_SSH_PASSWORD in its environment (its own
 * settings, the ones the web page's login is checked against). They are taken out of the environment at the first use;
 * a session's shell gets a new environment from Dropbear anyway. Without them nobody gets in.
 *
 * Dropbear asks getpwnam() for the name the client gave and compares crypt(the client's password, that entry's
 * pw_passwd) with pw_passwd: the entry is root's, its pw_passwd a mark, and crypt() returns the mark for the right
 * password alone. The other two functions here: a session's library folders, and strnlen(), which QNX 6.5 lacks. */
#include <stdlib.h>
#include <string.h>
#include <pwd.h>

static char g_user[72], g_password[72];
static int g_taken;
static const char kMark[] = "nbt-web-password";

static void take(void)
{
    const char* u = getenv("NBT_SSH_USER");
    const char* p = getenv("NBT_SSH_PASSWORD");
    if (g_taken)
        return;
    g_taken = 1;
    if (u && p && strlen(u) < sizeof(g_user) && strlen(p) < sizeof(g_password)) {
        strcpy(g_user, u);
        strcpy(g_password, p);
    }
    unsetenv("NBT_SSH_USER");
    unsetenv("NBT_SSH_PASSWORD");
}

/* 1: the same; the time taken does not tell where they differ */
static int same(const char* a, const char* b)
{
    const size_t n = strlen(a);
    unsigned char diff = 0;
    size_t i;
    if (n != strlen(b))
        return 0;
    for (i = 0; i < n; ++i)
        diff |= (unsigned char)(a[i] ^ b[i]);
    return diff == 0;
}

struct passwd* nbt_ssh_getpwnam(const char* name)
{
    static struct passwd root;
    take();
    /* "root" too: Dropbear looks the session's user up again by the entry's name */
    if (!name || !g_user[0] || !g_password[0] || (!same(name, g_user) && strcmp(name, "root") != 0))
        return 0;
    if (strcmp(name, "root") == 0 && !same("root", g_user) && !root.pw_name)
        return 0;   /* not before the web interface's user was accepted */
    root.pw_name = (char*)"root";
    root.pw_passwd = (char*)kMark;
    root.pw_uid = 0;
    root.pw_gid = 0;
    root.pw_dir = (char*)"/";
    root.pw_shell = (char*)"/bin/sh";
    return &root;
}

char* nbt_ssh_crypt(const char* password, const char* salt)
{
    static char no[] = "no-such-password";
    take();
    (void)salt;
    return password && g_password[0] && same(password, g_password) ? (char*)kMark : no;
}

/* Dropbear empties the environment before it sets a session's own variables (USER, HOME, PATH, ...) */
int nbt_ssh_clearenv(void)
{
    const int r = clearenv();
    setenv("LD_LIBRARY_PATH", "/lib:/usr/lib:/opt/sys/lib", 1);   /* as the web page's terminal (src/remote/term.hpp) */
    return r;
}

size_t nbt_ssh_strnlen(const char* s, size_t max)
{
    size_t n = 0;
    while (n < max && s[n])
        ++n;
    return n;
}
