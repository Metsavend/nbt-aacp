/* native_service host test: selective EBUSY handler release (end_android_usb_handlers in nbt_native_service.c).
 * SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
 *
 *   gcc -std=gnu99 -Wall -Wextra src/android_auto/test_usb_ebusy_host.c -o test_usb_ebusy && ./test_usb_ebusy
 *
 * Verifies that releasing pre-boot OEM USB handlers on EBUSY (code=16) ends only aoap-switch and io-fs-media -dpfs
 * matching the target bus:dev, leaves a second phone or USB stick on any other bus:dev untouched, never touches
 * unrelated BMW media/BT/iPod/qdb services, and escalates from SIGTERM to SIGKILL only for processes that ignore SIGTERM.
 */
#include <sys/types.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static FILE* fake_popen(const char* command, const char* mode);
static int fake_pclose(FILE* f);
static int fake_kill(pid_t pid, int sig);
static int fake_usleep(unsigned usec);

#define popen fake_popen
#define pclose fake_pclose
#define kill fake_kill
#define usleep fake_usleep
#define main native_service_main
#include "nbt_native_service.c"
#undef main
#undef usleep
#undef kill
#undef pclose
#undef popen

static const char* g_pidin_text = "";
static int g_checks, g_failed;

typedef struct {
    pid_t pid;
    int ignores_term;
    int alive;
    int got_term;
    int got_kill;
} FakeProc;

static FakeProc g_procs[32];
static int g_nproc;

static void reset_procs(const char* pidin_text)
{
    g_pidin_text = pidin_text;
    g_nproc = 0;
}

static void add_proc(pid_t pid, int ignores_term)
{
    g_procs[g_nproc].pid = pid;
    g_procs[g_nproc].ignores_term = ignores_term;
    g_procs[g_nproc].alive = 1;
    g_procs[g_nproc].got_term = 0;
    g_procs[g_nproc].got_kill = 0;
    ++g_nproc;
}

static FakeProc* find_proc(pid_t pid)
{
    int i;
    for (i = 0; i < g_nproc; ++i)
        if (g_procs[i].pid == pid)
            return &g_procs[i];
    return 0;
}

static FILE* fake_popen(const char* command, const char* mode)
{
    FILE* f;
    (void)command;
    (void)mode;
    f = tmpfile();
    if (!f)
        return 0;
    fputs(g_pidin_text, f);
    rewind(f);
    return f;
}

static int fake_pclose(FILE* f)
{
    return fclose(f);
}

static int fake_kill(pid_t pid, int sig)
{
    FakeProc* p = find_proc(pid);
    if (!p || !p->alive) {
        errno = ESRCH;
        return -1;
    }
    if (sig == 0)
        return 0;
    if (sig == SIGTERM) {
        ++p->got_term;
        if (!p->ignores_term)
            p->alive = 0;
        return 0;
    }
    if (sig == SIGKILL) {
        ++p->got_kill;
        p->alive = 0;
        return 0;
    }
    return 0;
}

static int fake_usleep(unsigned usec)
{
    (void)usec;
    return 0;
}

static void check(const char* what, int ok)
{
    ++g_checks;
    if (!ok) {
        printf("FAIL %s\n", what);
        g_failed = 1;
    }
}

int main(void)
{
    int released;

    /* Case 1: Realistic F34 process list plus a second phone (0:2, 1:1, 0:10) and a USB stick (0:3) */
    const char* mixed_pidin =
        "     pid Arguments\n"
        "  155704 /opt/share/bin/io-fs-media-qdb -d tmp,minsize=15M,maxsize=35M,mount=/fs/ram3\n"
        "  188479 /bin/mcd -L /etc/mcd.cfg\n"
        "  188480 /opt/mm/bin/aoap-switch -vvv -b 0 -d 1 -c /opt/mm/etc/aoap.cfg -t\n"
        "  188483 io-fs-media -dpfs,ignore=0b951720,ignore=0b957720,debug=0,device=0:1:0,mount=/fs/pfs0\n"
        "  188490 /opt/mm/bin/aoap-switch -vvv -b 0 -d 2 -c /opt/mm/etc/aoap.cfg -t\n"
        "  188491 io-fs-media -dpfs,ignore=0b951720,debug=0,device=0:2:0,mount=/fs/pfs1\n"
        "  188492 /opt/mm/bin/aoap-switch -vvv -b 1 -d 1 -c /opt/mm/etc/aoap.cfg -t\n"
        "  188493 io-fs-media -dpfs,ignore=0b951720,debug=0,device=1:1:0,mount=/fs/pfs2\n"
        "  188494 /opt/mm/bin/aoap-switch -vvv -b 0 -d 10 -c /opt/mm/etc/aoap.cfg -t\n"
        "  188495 io-fs-media -dpfs,ignore=0b951720,debug=0,device=0:10:0,mount=/fs/pfs3\n"
        "  188496 /sbin/devb-umass cam pnp\n"
        "  188497 io-fs-media -dumass,device=0:1:0,mount=/fs/usb0\n"
        "  188498 io-fs-media -dumass,device=0:3:0,mount=/fs/usb1\n"
        "  565333 /opt/share/bin/io-fs-media -dipod,transport=usb:busno=0,devno=1,mount=/fs/ipod0\n"
        "  565334 /opt/share/bin/io-fs-media -dipod,transport=ser:dev=/dev/IAP1,mount=/fs/btipod\n"
        " 1503326 /opt/conn/bin/io-fs-media_BT -d mediabt,verbose=5\n"
        " 3694707 grep -iE aoap-switch -b 0 -d 1\n";

    reset_procs(mixed_pidin);
    add_proc(155704, 1); /* io-fs-media-qdb */
    add_proc(188479, 1); /* mcd */
    add_proc(188480, 1); /* target aoap-switch 0:1 (ignores SIGTERM, like real car) */
    add_proc(188483, 1); /* target io-fs-media -dpfs 0:1 (ignores SIGTERM, like real car) */
    add_proc(188490, 1); /* second phone aoap-switch 0:2 */
    add_proc(188491, 1); /* second phone io-fs-media -dpfs 0:2 */
    add_proc(188492, 1); /* other bus aoap-switch 1:1 */
    add_proc(188493, 1); /* other bus io-fs-media -dpfs 1:1 */
    add_proc(188494, 1); /* prefix dev 10 aoap-switch 0:10 */
    add_proc(188495, 1); /* prefix dev 10 io-fs-media -dpfs 0:10 */
    add_proc(188496, 1); /* devb-umass (USB stick) */
    add_proc(188497, 1); /* io-fs-media -dumass on 0:1 */
    add_proc(188498, 1); /* io-fs-media -dumass on 0:3 (USB stick) */
    add_proc(565333, 1); /* io-fs-media -dipod USB on 0:1 */
    add_proc(565334, 1); /* io-fs-media -dipod BT serial */
    add_proc(1503326, 1); /* io-fs-media_BT */
    add_proc(3694707, 1); /* grep mentioning aoap-switch -b 0 -d 1 */

    released = end_android_usb_handlers(0, 1);
    check("0:1 matches exactly the 2 target handlers", released == 2);
    check("target aoap-switch 0:1 got SIGTERM then SIGKILL",
          find_proc(188480)->got_term == 1 && find_proc(188480)->got_kill == 1 && !find_proc(188480)->alive);
    check("target io-fs-media -dpfs 0:1 got SIGTERM then SIGKILL",
          find_proc(188483)->got_term == 1 && find_proc(188483)->got_kill == 1 && !find_proc(188483)->alive);

    check("second phone aoap-switch 0:2 untouched",
          find_proc(188490)->got_term == 0 && find_proc(188490)->got_kill == 0 && find_proc(188490)->alive);
    check("second phone io-fs-media -dpfs 0:2 untouched",
          find_proc(188491)->got_term == 0 && find_proc(188491)->got_kill == 0 && find_proc(188491)->alive);
    check("other bus aoap-switch 1:1 untouched",
          find_proc(188492)->got_term == 0 && find_proc(188492)->got_kill == 0 && find_proc(188492)->alive);
    check("other bus io-fs-media -dpfs 1:1 untouched",
          find_proc(188493)->got_term == 0 && find_proc(188493)->got_kill == 0 && find_proc(188493)->alive);
    check("prefix-similar aoap-switch 0:10 untouched",
          find_proc(188494)->got_term == 0 && find_proc(188494)->got_kill == 0 && find_proc(188494)->alive);
    check("prefix-similar io-fs-media -dpfs 0:10 untouched",
          find_proc(188495)->got_term == 0 && find_proc(188495)->got_kill == 0 && find_proc(188495)->alive);
    check("USB stick devb-umass untouched",
          find_proc(188496)->got_term == 0 && find_proc(188496)->got_kill == 0 && find_proc(188496)->alive);
    check("io-fs-media -dumass on 0:1 untouched",
          find_proc(188497)->got_term == 0 && find_proc(188497)->got_kill == 0 && find_proc(188497)->alive);
    check("USB stick io-fs-media -dumass on 0:3 untouched",
          find_proc(188498)->got_term == 0 && find_proc(188498)->got_kill == 0 && find_proc(188498)->alive);
    check("iPod USB handler on 0:1 untouched",
          find_proc(565333)->got_term == 0 && find_proc(565333)->got_kill == 0 && find_proc(565333)->alive);
    check("iPod BT serial handler untouched",
          find_proc(565334)->got_term == 0 && find_proc(565334)->got_kill == 0 && find_proc(565334)->alive);
    check("io-fs-media_BT untouched",
          find_proc(1503326)->got_term == 0 && find_proc(1503326)->got_kill == 0 && find_proc(1503326)->alive);
    check("io-fs-media-qdb untouched",
          find_proc(155704)->got_term == 0 && find_proc(155704)->got_kill == 0 && find_proc(155704)->alive);
    check("mcd untouched",
          find_proc(188479)->got_term == 0 && find_proc(188479)->got_kill == 0 && find_proc(188479)->alive);
    check("grep with matching args untouched",
          find_proc(3694707)->got_term == 0 && find_proc(3694707)->got_kill == 0 && find_proc(3694707)->alive);

    /* Case 2: Process that obeys SIGTERM is NOT sent SIGKILL */
    {
        const char* clean_exit =
            "  200001 /opt/mm/bin/aoap-switch -b0 -d2\n"
            "  200002 /opt/share/bin/io-fs-media -dpfs,device=0:2,mount=/fs/pfs1\n";
        reset_procs(clean_exit);
        add_proc(200001, 0); /* exits on SIGTERM */
        add_proc(200002, 1); /* ignores SIGTERM */
        released = end_android_usb_handlers(0, 2);
        check("0:2 compact flags (-b0 -d2, device=0:2,) matched both", released == 2);
        check("aoap-switch obeying SIGTERM gets no SIGKILL",
              find_proc(200001)->got_term == 1 && find_proc(200001)->got_kill == 0 && !find_proc(200001)->alive);
        check("io-fs-media ignoring SIGTERM gets SIGKILL",
              find_proc(200002)->got_term == 1 && find_proc(200002)->got_kill == 1 && !find_proc(200002)->alive);
    }

    /* Case 3: Negative bus/device is rejected without signaling anything */
    reset_procs(mixed_pidin);
    add_proc(188480, 1);
    check("negative bus/dev returns 0", end_android_usb_handlers(-1, 1) == 0 && find_proc(188480)->alive);

    printf("%d checks, %s\n", g_checks, g_failed ? "FAILED" : "all passed");
    return g_failed;
}
