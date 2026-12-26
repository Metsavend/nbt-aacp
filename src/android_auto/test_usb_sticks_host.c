/* native_service host test: a USB Wi-Fi stick is never taken for a phone (find_phone in nbt_native_service.c).
 * SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
 *
 *   gcc -std=gnu99 -Wall -Wextra src/android_auto/test_usb_sticks_host.c -o test_usb_sticks && ./test_usb_sticks
 *   (in the repository folder: it reads the sticks nbt_wifi drives, WUSB_IDS, out of src/wifi/nbt_wifi.c)
 *
 * Two programs know the sticks: nbt_wifi, which drives them, and native_service, which starts it for them. For a stick only
 * nbt_wifi knows the access point never starts. So every ID of WUSB_IDS goes through
 * native_service here, in made-up output of QNX's "usb" tool.
 */
#include <stdio.h>
static FILE* usb_tool(const char* command, const char* mode);
#define popen usb_tool
#define pclose fclose
#define main native_service_main
#include "nbt_native_service.c"
#undef main
#undef pclose
#undef popen

static char g_usb[4096];
static int g_checks, g_failed;

static FILE* usb_tool(const char* command, const char* mode)
{
    (void)command;
    return fmemopen(g_usb, strlen(g_usb), mode);
}

static void check(const char* what, int ok)
{
    ++g_checks;
    if (!ok) {
        printf("FAIL %s\n", what);
        g_failed = 1;
    }
}

static void plug(int address, unsigned vendor, unsigned product, unsigned class)
{
    const size_t n = strlen(g_usb);
    snprintf(g_usb + n, sizeof(g_usb) - n,
             "\nDevice Address             : %d\nVendor                     : 0x%04x\nProduct                    : 0x%04x\n"
             "Class                      : 0x%02x\n", address, vendor, product, class);
}

static void unplug_all(void)
{
    strcpy(g_usb, "USB 0 (EHCI) v1.10, v1.01 DDK\n");
}

int main(void)
{
    char line[256], what[96];
    unsigned v, p, sticks = 0, plus = 0;
    int bus, device, in_table = 0;
    FILE* f = fopen("src/wifi/nbt_wifi.c", "r");
    if (!f) {
        printf("run it in the repository folder\n");
        return 2;
    }
    g_carplay = 1;
    while (fgets(line, sizeof(line), f)) {
        if (strstr(line, "WUSB_IDS[] ="))
            in_table = 1;
        else if (in_table && sscanf(line, " {0x%x, 0x%x,", &v, &p) == 2 && v) {
            ++sticks;
            plus += v == 0x2357 && p == 0x0120;
            unplug_all();
            plug(2, v, p, 0);
            snprintf(what, sizeof(what), "%04x:%04x alone: a stick, no phone", v, p);
            check(what, find_phone(&bus, &device) == PHONE_NONE && g_stick_present && !g_phone_present);
            plug(3, USB_VENDOR_APPLE, 0x12a8, 0);
            snprintf(what, sizeof(what), "%04x:%04x and an iPhone: only the iPhone is a phone", v, p);
            find_phone(&bus, &device);   /* seen as a phone; not started, as nobody ticked it in the settings */
            check(what, g_stick_present && g_scan_n == 1 && g_scan[0].addr == 3);
        } else if (in_table && strstr(line, "};"))
            break;
    }
    fclose(f);
    check("the table was read", sticks >= 5);
    check("the Archer T2U Plus (2357:0120) is in it", plus == 1);
    unplug_all();
    plug(2, 0x2357, 0xffff, 0);
    check("another device of the same maker is no stick", find_phone(&bus, &device) == PHONE_NONE && !g_stick_present);
    printf("%d checks, %s\n", g_checks, g_failed ? "FAILED" : "all passed");
    return g_failed;
}
