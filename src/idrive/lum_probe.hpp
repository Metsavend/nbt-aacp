// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
//
// lum_probe.hpp - Pure x86 instruction decoder & decision logic for HmiMain3D's Last User Mode (LUM) save hook
// (aa_entry_plugin.cpp; host test test_lum_probe_host.cpp).
//
// Background:
//   Our plugin declares applicationType="CarSharing" (appType 16 in hmigen_generationrules.pbg) so iDrive does not
//   add a menu row anywhere and leaves ConnectedDrive untouched. When CarSharing (variant 0x276d) is not coded,
//   CHmiIntegrator::integrateHmiDescription silently rewrites appType 16 -> 9 (CHmiSettingsApplication). As a result,
//   whenever one of our pages is focused at switch-off, CHmiHomeApplication::backupSettingsToKey (LUM_SAVE) persists
//   Settings (AT 9) to key profile 0x1a4, and the next boot restores Settings > Control display / Brightness before
//   our plugin has loaded.
//
//   Rather than calling getAppPos() directly (which changed vtable slot and arity from 1-arg vt[37] on 003_005 to
//   2-arg vt[36] on 003_012 / 003_013) or hardcoding Home's EAppType (16 on 003_005, 14 on 003_012 / 003_013), we
//   decode LUM_SAVE's own built-in "[LUM] application %d not storable, storing home instead" check:
//     - appSlot:       CHmiHomeApplication::getActiveApp() vtable slot (slot 7 on 005/012/013)
//     - appTypeSlot:   CHmiApplication::getAppType() vtable slot (slot 10 on 005/012/013)
//     - nonStorableAt: an EAppType value that enters LUM_SAVE's native not-storable branch (12 on 005, 10 on 012/013)
//     - homeAt:        optional diagnostic decode of the build's Home EAppType pushed on that branch (16 / 14)
//   When our plugin is on screen during LUM_SAVE, swapping ONLY vt[appSlot] to return a stub app whose vt[appTypeSlot]
//   returns nonStorableAt causes HmiMain3D itself to take its native not-storable path and store AP=0, AT=<native Home>
//   without needing getAppPos() or any hardcoded EAppType.
//
// No STL / no exceptions (built with QNX -fno-exceptions -fno-rtti).
#ifndef NBT_LUM_PROBE_HPP
#define NBT_LUM_PROBE_HPP

#include <stddef.h>

namespace lumprobe {

inline unsigned int readU32LE(const unsigned char* p)
{
    return (unsigned int)p[0]
         | ((unsigned int)p[1] << 8)
         | ((unsigned int)p[2] << 16)
         | ((unsigned int)p[3] << 24);
}

// Decode a ModRM virtual call `call *disp(%reg)` (ff /2 with mod=01 disp8 or mod=10 disp32, reg != esp).
// Returns instruction length (3 or 6) and sets *slot = disp / 4, or 0 if not a valid vtable call.
inline size_t decodeVcall(const unsigned char* p, size_t avail, int* slot)
{
    if (!p || !slot || avail < 3 || p[0] != 0xff)
        return 0;
    const unsigned char modrm = p[1];
    const unsigned char mod = (unsigned char)((modrm >> 6) & 3);
    const unsigned char reg = (unsigned char)((modrm >> 3) & 7);
    const unsigned char rm  = (unsigned char)(modrm & 7);
    if (reg != 2 || rm == 4)   // /2 = near indirect call; exclude SIB (rm==4)
        return 0;
    unsigned int disp = 0;
    size_t len = 0;
    if (mod == 1) {
        const int d = (int)(signed char)p[2];
        if (d < 0)
            return 0;
        disp = (unsigned int)d;
        len = 3;
    } else if (mod == 2 && avail >= 6) {
        disp = readU32LE(p + 2);
        len = 6;
    } else {
        return 0;
    }
    if ((disp & 3u) != 0 || disp >= 64u * 4u)
        return 0;
    *slot = (int)(disp / 4u);
    return len;
}

struct SaveInfo {
    int appSlot;          // CHmiHomeApplication::getActiveApp() slot
    int appTypeSlot;      // CHmiApplication::getAppType() slot
    int nonStorableAt;    // EAppType that triggers "not storable, storing home instead"
    int homeAt;           // Build's Home EAppType pushed on the not-storable branch (-1 if not decoded)
    unsigned int tableVa; // Optional rodata bool-table VA from `cmpb $0, table(%eax)` (0 if none)
    int tableBase;        // Base subtracted by `lea -base(%reg), %eax` (-1 if none)
    int tableMaxOff;      // Upper bound from `cmp $maxOff, %ax/%eax` (-1 if none)
};

// Decode LUM_SAVE (CHmiHomeApplication::backupSettingsToKey) machine code:
//   fn[0..fnLen): function bytes starting at prologue
//   keyPushOff:   offset of `push $"[LUM] Key=%u, AP=%d , AT=%d"`
//   homePushOff:  offset of `push $"[LUM] application %d not storable, storing home instead"`
// If a byte table VA is present (`cmpb $0, tableVa(%eax)`), caller should verify the table entries in rodata
// via resolveNonStorableFromTable() (returns false if no zero entry exists).
inline bool decodeSaveFn(const unsigned char* fn, size_t fnLen, size_t keyPushOff, size_t homePushOff, SaveInfo* out)
{
    if (!fn || !out || keyPushOff < 16 || homePushOff <= keyPushOff || homePushOff + 5 > fnLen)
        return false;
    SaveInfo info;
    info.appSlot = -1;
    info.appTypeSlot = -1;
    info.nonStorableAt = -1;
    info.homeAt = -1;
    info.tableVa = 0;
    info.tableBase = -1;
    info.tableMaxOff = -1;

    // 1. First virtual call in [0..keyPushOff) is `this->getActiveApp()`; the immediately following virtual call
    //    within 20 bytes is `activeApp->getAppType()`.
    for (size_t i = 0; i + 3 <= keyPushOff; ++i) {
        int s1 = -1;
        const size_t l1 = decodeVcall(fn + i, keyPushOff - i, &s1);
        if (!l1)
            continue;
        for (size_t j = i + l1; j + 3 <= keyPushOff && j <= i + l1 + 20; ++j) {
            int s2 = -1;
            if (decodeVcall(fn + j, keyPushOff - j, &s2)) {
                info.appSlot = s1;
                info.appTypeSlot = s2;
                break;
            }
        }
        if (info.appSlot >= 0)
            break;
    }
    if (info.appSlot < 0 || info.appTypeSlot < 0)
        return false;

    // 2. Between keyPushOff and homePushOff, find the range/table check entering the not-storable branch:
    //    `lea -base(%reg), %eax` (8d 40..47 <neg_imm8>), followed within 16 bytes by `cmp $maxOff, %ax/%eax`
    //    (66 83 f8 <imm8> or 83 f8 <imm8>) and `ja` (77 / 0f 87), optionally followed by `cmpb $0, table(%eax)`
    //    (80 b8 <u32> 00) and `je` (74 / 0f 84). NBT_A12201I (2012) has it in %edx: any register, the same one in all three.
    for (size_t i = keyPushOff; i + 8 <= homePushOff; ++i) {
        if (fn[i] != 0x8d)
            continue;
        const unsigned char modrm = fn[i + 1];
        const unsigned char mod = (unsigned char)((modrm >> 6) & 3);
        const unsigned char reg = (unsigned char)((modrm >> 3) & 7);
        const unsigned char rm  = (unsigned char)(modrm & 7);
        if (mod != 1 || reg == 4 || rm == 4)   // lea disp8(%reg), %reg
            continue;
        const int disp = (int)(signed char)fn[i + 2];
        if (disp >= 0 || disp < -63)
            continue;
        const int base = -disp;

        // Scan forward up to 16 bytes for `cmp $maxOff, %ax` or `cmp $maxOff, %eax` followed by `ja`
        for (size_t j = i + 3; j + 4 <= homePushOff && j <= i + 19; ++j) {
            int maxOff = -1;
            size_t afterCmp = 0;
            if (j + 5 <= homePushOff && fn[j] == 0x66 && fn[j + 1] == 0x83 && fn[j + 2] == (0xf8 | reg)) {
                maxOff = (int)fn[j + 3];
                afterCmp = j + 4;
            } else if (fn[j] == 0x83 && fn[j + 1] == (0xf8 | reg)) {
                maxOff = (int)fn[j + 2];
                afterCmp = j + 3;
            } else {
                continue;
            }
            if (maxOff < 0 || maxOff > 15)
                continue;
            const bool hasJa = (afterCmp < homePushOff && fn[afterCmp] == 0x77)
                            || (afterCmp + 1 < homePushOff && fn[afterCmp] == 0x0f && fn[afterCmp + 1] == 0x87);
            if (!hasJa)
                continue;

            info.tableBase = base;
            info.tableMaxOff = maxOff;
            info.nonStorableAt = base;

            // Optional byte table check: `80 b8 <u32> 00` (`cmpb $0x0, tableVa(%eax)`)
            for (size_t k = afterCmp; k + 7 <= homePushOff && k <= afterCmp + 20; ++k) {
                if (fn[k] == 0x80 && fn[k + 1] == (0xb8 | reg) && fn[k + 6] == 0x00) {
                    info.tableVa = readU32LE(fn + k + 2);
                    break;
                }
            }
            break;
        }
        if (info.nonStorableAt >= 0)
            break;
    }

    // Fallback for a single-value comparison `cmp $at, %di/%edi; je <store_home>`
    if (info.nonStorableAt < 0) {
        for (size_t i = keyPushOff; i + 5 <= homePushOff; ++i) {
            int val = -1;
            size_t afterCmp = 0;
            if (fn[i] == 0x66 && fn[i + 1] == 0x83 && (fn[i + 2] & 0xf8) == 0xf8) {
                val = (int)fn[i + 3];
                afterCmp = i + 4;
            } else if (fn[i] == 0x83 && (fn[i + 1] & 0xf8) == 0xf8) {
                val = (int)fn[i + 2];
                afterCmp = i + 3;
            } else {
                continue;
            }
            if (val <= 0 || val >= 64)
                continue;
            if (afterCmp + 2 <= homePushOff && fn[afterCmp] == 0x74) {
                const int rel = (int)(signed char)fn[afterCmp + 1];
                const size_t tgt = afterCmp + 2 + (size_t)rel;
                if (rel > 0 && tgt <= homePushOff && homePushOff - tgt <= 20) {
                    info.nonStorableAt = val;
                    break;
                }
            }
        }
    }
    if (info.nonStorableAt < 0)
        return false;

    // 3. Diagnostic decode of the Home AT pushed after `push $sHome`: `push $0x0` (AP=0) then `push $<homeAt>`.
    const size_t endHome = (homePushOff + 48 < fnLen) ? (homePushOff + 48) : fnLen;
    for (size_t i = homePushOff + 5; i + 2 <= endHome; ++i) {
        if (fn[i] == 0x6a && fn[i + 1] == 0x00) {
            for (size_t j = i + 2; j + 2 <= endHome && j <= i + 24; ++j) {
                if (fn[j] == 0x6a && fn[j + 1] > 0 && fn[j + 1] < 64) {
                    info.homeAt = (int)fn[j + 1];
                    break;
                }
            }
            if (info.homeAt >= 0)
                break;
        }
    }

    *out = info;
    return true;
}

// Given the rodata bytes of the storable-flag table (length = info.tableMaxOff + 1), pick the first index k
// where table[k] == 0 (not storable) and update info->nonStorableAt = info->tableBase + k.
inline bool resolveNonStorableFromTable(SaveInfo* info, const unsigned char* table, size_t tableLen)
{
    if (!info || !table || info->tableBase < 0 || info->tableMaxOff < 0)
        return false;
    const size_t need = (size_t)info->tableMaxOff + 1;
    if (tableLen < need)
        return false;
    for (size_t k = 0; k < need; ++k) {
        if (table[k] == 0) {
            info->nonStorableAt = info->tableBase + (int)k;
            return true;
        }
    }
    return false;
}

struct SaveContext {
    bool holdFocused;     // hold state 13 has focus
    bool menuFocused;     // any plugin Settings/menu page (40..78) has focus
    long long nowMs;
    long long leftMs;     // last time any plugin page lost focus (<=0 if never)
    bool keyOff;          // driving.keyPosition: running 0 && accessory 0
    long long keyOffMs;   // timestamp when key-off transition arrived (<=0 if never)
    int activeAt;         // current CHmiApplication::getAppType() (-1 if unknown)
    int settingsAt;       // 9 (CHmiSettingsApplication, where uncoded CarSharing maps)
};

// Decide whether LUM_SAVE should redirect the saved screen to Home:
//  - Always when any plugin page (hold state or plugin Settings menu) currently has focus (handles both uncoded
//    CarSharing -> Settings AT 9 and coded CarSharing -> AT 16).
//  - When focus was lost shortly before LUM_SAVE (within 15 s) or around key-off display blanking (within 5 s
//    before key-off or any time after key-off while key remains off), ONLY if iDrive is about to save Settings
//    (AT 9) — never clobber an explicit switch to Radio / Media / Nav / Phone made right before shutdown.
inline bool shouldForceHome(const SaveContext& c)
{
    if (c.holdFocused || c.menuFocused)
        return true;
    if (c.activeAt != c.settingsAt)
        return false;
    if (c.leftMs > 0 && c.nowMs >= c.leftMs && (c.nowMs - c.leftMs) < 15000)
        return true;
    if (c.keyOff && c.leftMs > 0 && c.keyOffMs > 0 && c.leftMs + 5000 >= c.keyOffMs)
        return true;
    return false;
}

// --- the MEDIA, TEL and NAV keys (aa_entry_plugin.cpp, keysEvent) -----------------------------------------------------
// CHmiHomeApplication::controllerEvent opens iDrive's own page for them. The object adds and removes that handler in
// iDrive's event dispatcher in one of its virtual functions, enable(bool): decodeKeys reads from that function what
// another handler in its place needs.

// code against a pattern of hex bytes in which '?' is any 32-bit value, those go to w[] in their order, and '.' any byte
inline bool matchCode(const unsigned char* c, const char* p, unsigned int* w)
{
    for (; *p; ++p) {
        if (*p == ' ')
            continue;
        if (*p == '?') {
            *w++ = readU32LE(c);
            c += 4;
            continue;
        }
        if (*p == '.') {
            ++c;
            continue;
        }
        unsigned int b = 0;
        for (int i = 0; i < 2; ++i)
            b = b << 4 | (unsigned int)(p[i] <= '9' ? p[i] - '0' : p[i] - 'a' + 10);
        if (*c++ != b)
            return false;
        ++p;
    }
    return true;
}

struct KeysInfo {
    unsigned int flag;      // the object's "handler added" byte
    unsigned int type;      // address of the event type's number (16 bits)
    unsigned int unit;      // the function that returns the calling thread's dispatcher (its virtual 9 adds, 10 removes)
    unsigned int handler;   // controllerEvent
};
const size_t kKeysCode = 119;      // bytes decodeKeys looks at
const size_t kHandlerCode = 0x200; // bytes keysHandler looks at
inline bool decodeKeys(const unsigned char* c, unsigned int va, KeysInfo* k)
{
    unsigned int w[7];   // '..': two pushes that only align the stack, of ecx or edx (003_005 has them the other way round)
    if (!matchCode(c, "5589e5575653 83ec1c 8b5d08 8a550c 3893? 7460 84d2 0fb705? 8945e4 7424 "
                      "8855e0 e8? 31ff be? .. 8b08 68ffff0000 ff75e4 57565350 ff5124 eb22 "
                      "8855e0 e8? 31ff be? .. 8b08 68ffff0000 ff75e4 57565350 ff5128 83c420 8a55e0 8893?", w))
        return false;
    k->flag = w[0];
    k->type = w[1];
    k->unit = va + 45 + w[2];
    k->handler = w[3];
    return w[0] == w[6] && w[3] == w[5] && k->unit == va + 81 + w[4];
}
// controllerEvent takes the event as keysEvent does: +0x14 pressed, +0x1c held long, +0x10 the key
inline bool keysHandler(const unsigned char* c)
{
    unsigned int w[1];
    for (size_t i = 0; i + 26 <= kHandlerCode; ++i)
        if (matchCode(c + i, "807b1400 7419 807b1c00 7513 5656 ff7310 ff7508 e8?", w))
            return true;
    return false;
}

// --- iDrive's active application (aa_entry_plugin.cpp, setActiveApp) --------------------------------------------------
// Event -5 to another virtual function of the object: the type of the page on screen has changed. It asks the state
// manager for it and makes that application the active one.
struct PageInfo {
    unsigned int manager;   // the function that returns the state manager, from the object + 12
    unsigned int type;      // where the state manager's vtable has type()
};
const size_t kPageCode = 41;       // bytes decodePage looks at
inline bool decodePage(const unsigned char* c, unsigned int va, PageInfo* p)
{
    unsigned int w[2];
    if (!matchCode(c, "5589e5575653 83ec0c 8b5d08 837d0cfb 75. 83ec0c 8d430c 50 e8? 8b10 890424 ff92?", w))
        return false;
    p->manager = va + 30 + w[0];
    p->type = w[1];
    return true;
}
// type() returns one field: where that is in the state manager, -1 if it is another function
inline int typeField(const unsigned char* c)
{
    return matchCode(c, "5589e5 8b4508 8b40. 5dc3", 0) ? c[8] : -1;
}
// The code after iDrive's call for the active application in its two functions that change the page with the audio source
// (CMainMenuAudioController): doModeSwitch, MODE on the steering wheel, and performApplicationChange, a new source
inline bool asksForAudioPage(const unsigned char* c)
{
    unsigned int w[1];
    return matchCode(c, "83c410 83f802 0f85? 8b45e4 f6401404", w) || matchCode(c, "83c410 83f801 751b .. 5356e8", 0);
}

}   // namespace lumprobe
#endif
