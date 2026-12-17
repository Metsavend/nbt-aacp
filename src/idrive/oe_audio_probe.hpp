// SPDX-License-Identifier: GPL-3.0-only
// Pure x86 instruction decoders for associating Online Entertainment 2 (MOST 0x0f6 / F6) with the taken-over
// CMultimediaOEService in CHmiBestStateService (aa_entry_plugin.cpp; host test test_oe_audio_probe_host.cpp).
//
// In HmiMain3D's CDevConnectionMaster table, MOST connections 0x0f3 / 0x0f6 / 0x0f9 map to three consecutive
// EAudioSource enum values: OE_1 (F3), OE_2 (F6), OE_3 (F9) — e.g. 0x29..0x2b on newer NBT builds and 0x42..0x44
// on older NBT builds (B13322A). CDevConnectionMaster::isMultimediaAudioSource and isOnlineEntertainmentAudioSource
// already return true for all three, so Multimedia's command id 4 (Online Entertainment) and its checkmark already
// match F6. On the front head unit (display zone 1), however, CDevOnlineEntertainment::getAudioSourcesHandledByDevice()
// only registers OE_1 (F3) with CHmiBestStateService (reserving OE_2 / OE_3 for RSE zones 2 / 3).
//
// These decoders recover OE_1 dynamically (no hardcoded enum values) from
// CMultimediaActivitySelection::getCommandIdForCurrentAudioSource() -> isOnlineEntertainmentAudioSource() and verify
// CBestStateProviderAbstract::registerForAudioSource() (vtable slot 9) before calling it with OE_2 = OE_1 + 1.
#ifndef OE_AUDIO_PROBE_HPP
#define OE_AUDIO_PROBE_HPP

#include <stddef.h>

inline unsigned int oeAudioReadU32LE(const unsigned char* p)
{
    return (unsigned int)p[0]
         | ((unsigned int)p[1] << 8)
         | ((unsigned int)p[2] << 16)
         | ((unsigned int)p[3] << 24);
}

// Find the direct `call rel32` to CDevConnectionMaster::isOnlineEntertainmentAudioSource inside
// CMultimediaActivitySelection::getCommandIdForCurrentAudioSource (`fn[0..len)` at virtual address `fnAddr`),
// identified by the immediately following `mov $oeCmdId, %r32` (typically `mov $0x4, %edx`) and `test %al, %al`.
inline unsigned long oeDecodeIsOeAudioSrcFn(const unsigned char* fn, size_t len, unsigned long fnAddr, int oeCmdId)
{
    if (!fn || len < 16 || oeCmdId <= 0 || oeCmdId > 255)
        return 0;
    for (size_t i = 0; i + 12 <= len; ++i) {
        if (fn[i] != 0xe8)
            continue;
        const int rel = (int)oeAudioReadU32LE(fn + i + 1);
        const unsigned long tgt = (unsigned long)(fnAddr + i + 5 + (unsigned long)rel);
        // Scan 0..7 bytes after the 5-byte call for `mov $oeCmdId, %r32` (b8..bf <u32>),
        // ensuring no other `call` (e8) intervenes.
        for (size_t off = 5; off <= 12 && i + off + 7 <= len; ++off) {
            if (fn[i + off] == 0xe8)
                break;
            if (fn[i + off] >= 0xb8 && fn[i + off] <= 0xbf &&
                oeAudioReadU32LE(fn + i + off + 1) == (unsigned int)oeCmdId) {
                // Confirm `test %al, %al` (84 c0) or `test %eax, %eax` (85 c0) follows within 0..4 bytes.
                for (size_t t = 5; t <= 9 && i + off + t + 2 <= len; ++t) {
                    if ((fn[i + off + t] == 0x84 || fn[i + off + t] == 0x85) &&
                        fn[i + off + t + 1] == 0xc0) {
                        return tgt;
                    }
                }
            }
        }
    }
    return 0;
}

// Decode the first Online Entertainment EAudioSource enum value (OE_1 = F3) and count of consecutive OE sources
// from CDevConnectionMaster::isOnlineEntertainmentAudioSource:
//   lea -OE_1(%edx), %ecx   (8d <mod=01> <disp8>, or sub/add imm8)
//   [xor %eax, %eax]
//   cmp $(count-1), %ecx    (83 f8..ff <imm8>)
//   ja  ...                 (77 <rel8> or 0f 87 <rel32>)
inline bool oeDecodeOeAudioSourceBase(const unsigned char* fn, size_t len, int* outOe1, int* outCount)
{
    if (!fn || len < 16 || !outOe1 || !outCount)
        return false;
    for (size_t i = 0; i + 8 <= len; ++i) {
        int base = -1;
        size_t after = 0;
        if (fn[i] == 0x8d && (fn[i + 1] & 0xc0) == 0x40 && (fn[i + 1] & 7) != 4 && i + 3 <= len) {
            // lea disp8(%reg), %reg2
            base = -(int)(signed char)fn[i + 2];
            after = i + 3;
        } else if (fn[i] == 0x8d && (fn[i + 1] & 0xc0) == 0x80 && (fn[i + 1] & 7) != 4 && i + 6 <= len) {
            // lea disp32(%reg), %reg2
            base = -(int)oeAudioReadU32LE(fn + i + 2);
            after = i + 6;
        } else if (fn[i] == 0x83 && (fn[i + 1] & 0xf8) == 0xe8 && i + 3 <= len) {
            // sub $imm8, %reg
            base = (int)(signed char)fn[i + 2];
            after = i + 3;
        } else if (fn[i] == 0x83 && (fn[i + 1] & 0xf8) == 0xc0 && i + 3 <= len) {
            // add $imm8, %reg
            base = -(int)(signed char)fn[i + 2];
            after = i + 3;
        } else {
            continue;
        }
        if (base < 1 || base > 120)
            continue;
        for (size_t j = after; j <= after + 8 && j + 4 <= len; ++j) {
            if (fn[j] == 0x83 && (fn[j + 1] & 0xf8) == 0xf8) {
                const int maxOff = (int)(unsigned char)fn[j + 2];
                const unsigned char j0 = fn[j + 3];
                const bool isJa = (j0 == 0x77) || (j0 == 0x0f && j + 4 < len && fn[j + 4] == 0x87);
                if (isJa && maxOff >= 1 && maxOff <= 8) {
                    *outOe1 = base;
                    *outCount = maxOff + 1;
                    return true;
                }
            }
        }
    }
    return false;
}

// Sanity check that `bsp->vt[9]` looks like CBestStateProviderAbstract::registerForAudioSource(EAudioSource):
// standard prologue (`55 89 e5`) and a virtual call to `this->getServiceManager()` at slot 16 (`call *0x40(%r32)`).
inline bool oeIsBspRegisterAudioSrcFn(const unsigned char* fn, size_t len)
{
    if (!fn || len < 24)
        return false;
    if (fn[0] != 0x55 || fn[1] != 0x89 || fn[2] != 0xe5)
        return false;
    for (size_t i = 3; i + 3 <= len && i < 36; ++i) {
        if (fn[i] == 0xff && (fn[i + 1] == 0x50 || fn[i + 1] == 0x51 || fn[i + 1] == 0x52 || fn[i + 1] == 0x53) &&
            fn[i + 2] == 0x40) {
            return true;
        }
    }
    return false;
}

#endif
