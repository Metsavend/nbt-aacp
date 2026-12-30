/* native_service host test: a USB Wi-Fi stick is never taken for a phone (find_phone in nbt_native_service.c).
 * SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
 *
 *   gcc -std=gnu99 -Wall -Wextra src/android_auto/test_usb_sticks_host.c -o test_usb_sticks && ./test_usb_sticks
 *   (in the repository folder: it reads the sticks nbt_wifi drives, WUSB_IDS, out of src/wifi/nbt_wifi.c)
 *
 * Two programs know the sticks: nbt_wifi, which drives them, and native_service, which starts it for them. For a stick only
 * nbt_wifi knows the access point never starts. So every ID of WUSB_IDS goes through
 * native_service here, in made-up output of QNX's "usb" tool. And two iPhones on the cable are two phones (discussion
 * 497): the tool prints serial numbers with -vvv only, as in QNX's manual.
 */
#include <stdio.h>
#include "nbt_devices.h"
static FILE* usb_tool(const char* command, const char* mode);
#undef NBT_USB_DIR
#define NBT_USB_DIR "/tmp/nbt-test-usb"
#define popen usb_tool
#define pclose fclose
#define main native_service_main
#include "nbt_native_service.c"
#undef main
#undef pclose
#undef popen

static char g_usb[4096];
static const char* g_serial = "0123456789";   /* of the one phone plugged in */
static int g_checks, g_failed, g_asked, g_fail;   /* g_fail: the next asks for the serial number that fail */

static FILE* usb_tool(const char* command, const char* mode)
{
    static char out[4200];
    snprintf(out, sizeof(out), "%s", g_usb);
    if (strstr(command, "usb -vvv")) {
        ++g_asked;
        snprintf(out + strlen(out), 100, "Serial Number              : %s\n", g_fail > 0 ? "" : g_serial);
        --g_fail;
    }
    return fmemopen(out, strlen(out), mode);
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

/* an iPhone with this serial number on the cable: what find_phone takes it for */
static int iphone(int address, const char* serial)
{
    int bus, device;
    unplug_all();
    find_phone(&bus, &device);
    plug(address, USB_VENDOR_APPLE, 0x12a8, 0);
    g_serial = serial;
    return find_phone(&bus, &device);
}

static void two_iphones(void)
{
    char name[NBT_NAME_MAX + 1], kind[16];
    int bus, device;
    /* learned and ticked before 2026-12-30: one entry for every iPhone */
    nbt_usb_write(NBT_USB_DIR, "v05acp12a8", "iPhone", "iphone");
    close(open(NBT_USB_DIR "/v05acp12a8.on", O_WRONLY | O_CREAT, 0644));
    g_asked = 0;
    check("a car whose tool names no serial numbers: CarPlay at once, as before", iphone(2, "N/A") == PHONE_CARPLAY &&
          find_phone(&bus, &device) == PHONE_CARPLAY && g_asked == 3);
    /* in CarPlay it has another address; unticked there, the session's end looks for it to give it back to the car */
    unplug_all();
    plug(12, USB_VENDOR_APPLE, 0x12a8, 0);
    unlink(NBT_USB_DIR "/v05acp12a8.on");
    find_phone(&bus, &device);
    check("... unticked during CarPlay: found to be given back", scan_find("v05acp12a8", &bus, &device) && device == 12);
    close(open(NBT_USB_DIR "/v05acp12a8.on", O_WRONLY | O_CREAT, 0644));
    g_fail = 1;
    check("the ticked iPhone still starts CarPlay, also when its serial number doesn't come at once",
          iphone(3, "00008101000A1B2C3D4E5F60") == PHONE_CARPLAY);
    check("its entry is its own now", nbt_usb_on(NBT_USB_DIR, "00008101000A1B2C3D4E5F60") && !nbt_usb_on(NBT_USB_DIR, "v05acp12a8") &&
                                          nbt_usb_read(NBT_USB_DIR, "v05acp12a8", name, kind) < 0);
    check("another iPhone is the car's until it is ticked", iphone(3, "00008110000F6E5D4C3B2A10") == PHONE_NONE && g_unticked_usb == 1);
    check("... with an entry of its own", nbt_usb_read(NBT_USB_DIR, "00008110000F6E5D4C3B2A10", name, kind) == 0 && !strcmp(kind, "iphone"));
    g_asked = 0;
    check("the first one again", iphone(4, "00008101000A1B2C3D4E5F60") == PHONE_CARPLAY);
    find_phone(&bus, &device);
    check("the serial number is asked for once per plug-in", g_asked == 1);
    nbt_usb_write(NBT_USB_DIR, "00008101000A1B2C3D4E5F60", "My iPhone", "iphone");
    g_fail = 2;
    check("two answers without it: its entry and name all the same, no second entry",
          iphone(5, "00008101000A1B2C3D4E5F60") == PHONE_CARPLAY &&
          !nbt_usb_read(NBT_USB_DIR, "00008101000A1B2C3D4E5F60", name, kind) && !strcmp(name, "My iPhone") &&
          nbt_usb_read(NBT_USB_DIR, "v05acp12a8", name, kind) < 0);
    /* native_service started with an Android phone in accessory mode: seen by its serial number first, then its old tick */
    nbt_usb_write(NBT_USB_DIR, "v04e8p6860", "Phone", "android");
    close(open(NBT_USB_DIR "/v04e8p6860.on", O_WRONLY | O_CREAT, 0644));
    unplug_all();
    g_serial = "R5CT10ABCDE";
    g_switched_id[0] = 0;
    plug(7, USB_VENDOR_GOOGLE, AOA_PRODUCT_ACCESSORY, 0);
    find_phone(&bus, &device);
    check("in accessory mode: learned by its serial number", nbt_usb_read(NBT_USB_DIR, "R5CT10ABCDE", name, kind) == 0);
    unplug_all();
    plug(8, 0x04e8, 0x6860, 0);
    find_phone(&bus, &device);
    check("... and its tick from before is still its", nbt_usb_on(NBT_USB_DIR, "R5CT10ABCDE"));
    /* the phone we switched: no serial number needed */
    unplug_all();
    plug(9, USB_VENDOR_GOOGLE, AOA_PRODUCT_ACCESSORY, 0);
    g_serial = "";
    check("switched to accessory mode: the same phone at once", find_phone(&bus, &device) == PHONE_ACCESSORY &&
          !strcmp(found_id, "R5CT10ABCDE"));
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
    if (system("rm -rf " NBT_USB_DIR))
        return 2;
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
    two_iphones();
    printf("%d checks, %s\n", g_checks, g_failed ? "FAILED" : "all passed");
    return g_failed;
}
