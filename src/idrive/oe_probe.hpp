// Pure x86 instruction decoders for HmiMain3D version differences used by the Online Entertainment row takeover
// (aa_entry_plugin.cpp; host test test_oe_probe_host.cpp).
//
// Two ABI details changed between older NBT builds (e.g. HmiMain3D_B13322A / NBT_3D1309_Release) and newer builds:
//   1. IHmiCommAdapter::m_remoteApplicationIds* moved from +0x88 (136) to +0x98 (152) when a second CHmiString was
//      added and a 12-byte timer block removed; CRemoteHmiIds::addId reads it right before pushing the unique assert
//      string '!"CRemoteHmiIds::addId"': `mov disp(%eax), %eax; sub $-0x80, %eax` (remIds + 128 = state-ID THmiMap).
//   2. CHmiApplicationManager::activateMacroApplication's macro-application enum IDs (PDC, SideView, NightVision)
//      shifted from (12, 13, 14) on B13322A to (10, 11, 12) on newer builds; the function checks `getActiveApp()`
//      against those three constants at the start of its `if (open)` branch.
#ifndef OE_PROBE_HPP
#define OE_PROBE_HPP

#include <stddef.h>

inline unsigned int oeReadU32LE(const unsigned char* p)
{
    return (unsigned int)p[0]
         | ((unsigned int)p[1] << 8)
         | ((unsigned int)p[2] << 16)
         | ((unsigned int)p[3] << 24);
}

// Decode `mov disp(%eax), %eax` immediately followed by `add/sub $imm, %eax` inside the bytes `code[0..len)`
// preceding `push $"!\"CRemoteHmiIds::addId\""`. Scans backward so the closest access before the assert wins.
inline bool oeDecodeRemIdsOffsets(const unsigned char* code, size_t len, long* remIdsOff, long* stateMapOff)
{
    if (!code || len < 9 || !remIdsOff || !stateMapOff)
        return false;
    for (size_t i = len - 6; i > 0; --i) {
        const size_t pos = i - 1;
        long rem = -1;
        size_t next = 0;
        if (pos + 6 <= len && code[pos] == 0x8b && code[pos + 1] == 0x80) {
            rem = (long)(int)oeReadU32LE(code + pos + 2);
            next = pos + 6;
        } else if (pos + 3 <= len && code[pos] == 0x8b && code[pos + 1] == 0x40) {
            rem = (long)(signed char)code[pos + 2];
            next = pos + 3;
        } else {
            continue;
        }
        if ((rem & 3) != 0 || rem < 0x40 || rem > 0x200)
            continue;
        long mapOff = -1;
        if (next + 3 <= len && code[next] == 0x83 && code[next + 1] == 0xe8) {
            mapOff = -(long)(signed char)code[next + 2];   // sub $-0x80, %eax -> +0x80
        } else if (next + 3 <= len && code[next] == 0x83 && code[next + 1] == 0xc0) {
            mapOff = (long)(signed char)code[next + 2];    // add $imm8, %eax
        } else if (next + 5 <= len && code[next] == 0x05) {
            mapOff = (long)(int)oeReadU32LE(code + next + 1);    // add $imm32, %eax
        } else if (next + 5 <= len && code[next] == 0x2d) {
            mapOff = -(long)(int)oeReadU32LE(code + next + 1);   // sub $imm32, %eax
        }
        if ((mapOff & 3) != 0 || mapOff < 0x20 || mapOff > 0x200)
            continue;
        *remIdsOff = rem;
        *stateMapOff = mapOff;
        return true;
    }
    return false;
}

// Extract the 3 macro-application enum IDs (PDC, SideView, NightVision) from CHmiApplicationManager::
// activateMacroApplication: three `call rel32; [add $imm8, %esp]; cmp $imm8, %eax; je ...` checks in `if (open)`.
inline bool oeDecodeMacroAppIds(const unsigned char* fn, size_t len, int out[3])
{
    if (!fn || len < 16 || !out)
        return false;
    int found[3] = { 0, 0, 0 };
    int count = 0;
    for (size_t i = 0; i + 9 <= len && count < 3; ++i) {
        if (fn[i] != 0xe8)
            continue;
        // Look within 0..8 bytes after the 5-byte `call rel32` for `83 f8 <imm8>` (`cmp $imm8, %eax`) + `je`
        for (size_t off = 5; off <= 13 && i + off + 4 <= len; ++off) {
            if (fn[i + off] == 0x83 && fn[i + off + 1] == 0xf8) {
                const int val = (int)(signed char)fn[i + off + 2];
                const unsigned char j0 = fn[i + off + 3];
                const bool isJe = (j0 == 0x74)
                               || (j0 == 0x0f && i + off + 4 < len && fn[i + off + 4] == 0x84);
                if (isJe && val > 0 && val < 64) {
                    bool dup = false;
                    for (int k = 0; k < count; ++k) {
                        if (found[k] == val)
                            dup = true;
                    }
                    if (!dup) {
                        found[count++] = val;
                        i += off + 3;
                        break;
                    }
                }
            }
        }
    }
    if (count != 3)
        return false;
    out[0] = found[0];
    out[1] = found[1];
    out[2] = found[2];
    return true;
}

inline bool oeIsMacroApp(int app, const int macroApps[3])
{
    return macroApps && (app == macroApps[0] || app == macroApps[1] || app == macroApps[2]);
}

#endif
