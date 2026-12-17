// SPDX-License-Identifier: GPL-3.0-only
// Host test for src/idrive/oe_audio_probe.hpp (F6 / Online Entertainment 2 EAudioSource decoding and
// CBestStateProviderAbstract::registerForAudioSource verification).
//
// Build & run:
//   g++ -Wall -Wextra -std=c++11 src/idrive/test_oe_audio_probe_host.cpp -o /tmp/test_oe_audio_probe && /tmp/test_oe_audio_probe
// Optional real-ELF verification:
//   /tmp/test_oe_audio_probe --elf <path> <getAudioCmdVaHex> <expectedIsOeVaHex> <expectedOe1Dec> <regFnVaHex>
#include "oe_audio_probe.hpp"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

static int g_pass = 0;
static int g_fail = 0;

static void check(bool ok, const char* name)
{
    if (ok) {
        ++g_pass;
    } else {
        ++g_fail;
        fprintf(stderr, "FAIL: %s\n", name);
    }
}

static bool readElfVa(const char* path, uint32_t va, unsigned char* out, size_t n)
{
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    unsigned char hdr[52];
    if (fread(hdr, 1, sizeof(hdr), f) != sizeof(hdr) || memcmp(hdr, "\x7f" "ELF", 4) != 0) {
        fclose(f);
        return false;
    }
    const uint32_t phoff = oeAudioReadU32LE(hdr + 28);
    const uint16_t phentsz = (uint16_t)(hdr[42] | (hdr[43] << 8));
    const uint16_t phnum = (uint16_t)(hdr[44] | (hdr[45] << 8));
    bool ok = false;
    for (uint16_t i = 0; i < phnum; ++i) {
        unsigned char ph[32];
        if (fseek(f, (long)(phoff + (uint32_t)i * phentsz), SEEK_SET) != 0) break;
        if (fread(ph, 1, sizeof(ph), f) != sizeof(ph)) break;
        const uint32_t p_type = oeAudioReadU32LE(ph + 0);
        const uint32_t p_offset = oeAudioReadU32LE(ph + 4);
        const uint32_t p_vaddr = oeAudioReadU32LE(ph + 8);
        const uint32_t p_filesz = oeAudioReadU32LE(ph + 16);
        if (p_type == 1 && va >= p_vaddr && (uint64_t)va + n <= (uint64_t)p_vaddr + p_filesz) {
            if (fseek(f, (long)(p_offset + (va - p_vaddr)), SEEK_SET) == 0 && fread(out, 1, n, f) == n)
                ok = true;
            break;
        }
    }
    fclose(f);
    return ok;
}

int main(int argc, char** argv)
{
    // 1. Newer HmiMain3D: getCommandIdForCurrentAudioSource slice around 0x84b33d8..0x84b3402
    {
        const unsigned char snippet[] = {
            // 84b33d8: call 8999030 (cmdId 3)
            0x52, 0x52, 0x56, 0x53,
            0xe8, 0x4f, 0x5c, 0x4e, 0x00,
            0x83, 0xc4, 0x10,
            0xba, 0x03, 0x00, 0x00, 0x00,
            0x84, 0xc0, 0x75, 0x76,
            // 84b33ed: call 8999048 (isOnlineEntertainmentAudioSource, cmdId 4)
            0x50, 0x50, 0x56, 0x53,
            0xe8, 0x52, 0x5c, 0x4e, 0x00,
            0x83, 0xc4, 0x10,
            0xba, 0x04, 0x00, 0x00, 0x00,
            0x84, 0xc0, 0x75, 0x61
        };
        const unsigned long tgt = oeDecodeIsOeAudioSrcFn(snippet, sizeof(snippet), 0x84b33d8UL, 4);
        check(tgt == 0x8999048UL, "newer HmiMain3D getCommandIdForCurrentAudioSource -> isOeAudioSrc");
        const unsigned long tgt3 = oeDecodeIsOeAudioSrcFn(snippet, sizeof(snippet), 0x84b33d8UL, 3);
        check(tgt3 == 0x8999030UL, "newer HmiMain3D cmdId 3 distinguishes neighbor call");
        check(oeDecodeIsOeAudioSrcFn(snippet, sizeof(snippet), 0x84b33d8UL, 7) == 0, "missing cmdId returns 0");
    }

    // 2. Older HmiMain3D_B13322A: getCommandIdForCurrentAudioSource slice around 0x8462dd8..0x8462e02
    {
        const unsigned char snippet[] = {
            // 8462dd8: call 88f43cc (cmdId 3)
            0x52, 0x52, 0x56, 0x53,
            0xe8, 0xeb, 0x15, 0x49, 0x00,
            0x83, 0xc4, 0x10,
            0xba, 0x03, 0x00, 0x00, 0x00,
            0x84, 0xc0, 0x75, 0x76,
            // 8462ded: call 88f43e4 (isOnlineEntertainmentAudioSource, cmdId 4)
            0x50, 0x50, 0x56, 0x53,
            0xe8, 0xee, 0x15, 0x49, 0x00,
            0x83, 0xc4, 0x10,
            0xba, 0x04, 0x00, 0x00, 0x00,
            0x84, 0xc0, 0x75, 0x61
        };
        const unsigned long tgt = oeDecodeIsOeAudioSrcFn(snippet, sizeof(snippet), 0x8462dd8UL, 4);
        check(tgt == 0x88f43e4UL, "B13322A getCommandIdForCurrentAudioSource -> isOeAudioSrc");
    }

    // 3. Newer HmiMain3D: isOnlineEntertainmentAudioSource (0x8999048) -> OE_1 = 0x29 (41), count = 3 (OE_2 = 0x2a)
    {
        const unsigned char fn[] = {
            0x55, 0x89, 0xe5,
            0x8b, 0x55, 0x0c,
            0x8d, 0x4a, 0xd7,             // lea -0x29(%edx), %ecx
            0x31, 0xc0,                   // xor %eax, %eax
            0x83, 0xf9, 0x02,             // cmp $0x2, %ecx
            0x77, 0x06,                   // ja +6
            0x8a, 0x82, 0xd7, 0x96, 0x61, 0x09,
            0x5d, 0xc3
        };
        int oe1 = -1, cnt = 0;
        check(oeDecodeOeAudioSourceBase(fn, sizeof(fn), &oe1, &cnt) && oe1 == 0x29 && cnt == 3,
              "newer HmiMain3D isOeAudioSrc -> OE_1=0x29 cnt=3");
    }

    // 4. Older HmiMain3D_B13322A: isOnlineEntertainmentAudioSource (0x88f43e4) -> OE_1 = 0x42 (66), count = 3 (OE_2 = 0x43)
    {
        const unsigned char fn[] = {
            0x55, 0x89, 0xe5,
            0x8b, 0x55, 0x0c,
            0x8d, 0x4a, 0xbe,             // lea -0x42(%edx), %ecx
            0x31, 0xc0,                   // xor %eax, %eax
            0x83, 0xf9, 0x02,             // cmp $0x2, %ecx
            0x77, 0x06,                   // ja +6
            0x8a, 0x82, 0x0f, 0xaf, 0x4f, 0x09,
            0x5d, 0xc3
        };
        int oe1 = -1, cnt = 0;
        check(oeDecodeOeAudioSourceBase(fn, sizeof(fn), &oe1, &cnt) && oe1 == 0x42 && cnt == 3,
              "B13322A isOeAudioSrc -> OE_1=0x42 cnt=3");
    }

    // 5. Alternate encodings: sub $imm8 + ja rel32; add $-imm8 + ja rel8; lea disp32
    {
        const unsigned char fnSub[] = {
            0x55, 0x89, 0xe5, 0x8b, 0x45, 0x0c,
            0x83, 0xe8, 0x35,             // sub $0x35, %eax
            0x83, 0xf8, 0x02,             // cmp $0x2, %eax
            0x0f, 0x87, 0x10, 0x00, 0x00, 0x00
        };
        int oe1 = -1, cnt = 0;
        check(oeDecodeOeAudioSourceBase(fnSub, sizeof(fnSub), &oe1, &cnt) && oe1 == 0x35 && cnt == 3,
              "sub imm8 + ja rel32 -> OE_1=0x35 cnt=3");

        const unsigned char fnLea32[] = {
            0x55, 0x89, 0xe5, 0x8b, 0x55, 0x0c,
            0x8d, 0x8a, 0xbe, 0xff, 0xff, 0xff,  // lea -0x42(%edx), %ecx (disp32)
            0x83, 0xf9, 0x02, 0x77, 0x04, 0x5d, 0xc3
        };
        oe1 = -1; cnt = 0;
        check(oeDecodeOeAudioSourceBase(fnLea32, sizeof(fnLea32), &oe1, &cnt) && oe1 == 0x42 && cnt == 3,
              "lea disp32 -> OE_1=0x42 cnt=3");
    }

    // 6. CBestStateProviderAbstract::registerForAudioSource prologue + call *0x40(%eax)
    {
        // Exact first 24 bytes of 0x80ae2f0 (newer) and 0x80acc8c (B13322A)
        const unsigned char regFn[] = {
            0x55, 0x89, 0xe5, 0x57, 0x56, 0x53, 0x83, 0xec, 0x18,
            0x8b, 0x5d, 0x08, 0x8b, 0x03, 0x53, 0xff, 0x50, 0x40,
            0x89, 0xc6, 0x8b, 0x00, 0x8b, 0x78, 0x1c
        };
        check(oeIsBspRegisterAudioSrcFn(regFn, sizeof(regFn)), "valid registerForAudioSource accepted");

        const unsigned char wrongSlot[] = {
            0x55, 0x89, 0xe5, 0x57, 0x56, 0x53, 0x83, 0xec, 0x18,
            0x8b, 0x5d, 0x08, 0x8b, 0x03, 0x53, 0xff, 0x50, 0x24,
            0x89, 0xc6, 0x8b, 0x00, 0x8b, 0x78, 0x1c
        };
        check(!oeIsBspRegisterAudioSrcFn(wrongSlot, sizeof(wrongSlot)), "wrong virtual slot rejected");

        const unsigned char noPrologue[] = {
            0x90, 0x90, 0x90, 0x57, 0x56, 0x53, 0x83, 0xec, 0x18,
            0x8b, 0x5d, 0x08, 0x8b, 0x03, 0x53, 0xff, 0x50, 0x40,
            0x89, 0xc6, 0x8b, 0x00, 0x8b, 0x78, 0x1c
        };
        check(!oeIsBspRegisterAudioSrcFn(noPrologue, sizeof(noPrologue)), "missing prologue rejected");
    }

    // 7. Negative / null / short cases
    {
        int oe1 = -1, cnt = 0;
        const unsigned char zeros[32] = {0};
        check(oeDecodeIsOeAudioSrcFn(NULL, 32, 0x8000000UL, 4) == 0, "null fn rejected");
        check(oeDecodeIsOeAudioSrcFn(zeros, 8, 0x8000000UL, 4) == 0, "short fn rejected");
        check(!oeDecodeOeAudioSourceBase(zeros, sizeof(zeros), &oe1, &cnt), "zeros isOe rejected");
        check(!oeIsBspRegisterAudioSrcFn(zeros, 10), "short regFn rejected");
    }

    // 8. Optional real-ELF verification mode
    if (argc == 7 && strcmp(argv[1], "--elf") == 0) {
        const char* elfPath = argv[2];
        const uint32_t getAudioCmdVa = (uint32_t)strtoul(argv[3], NULL, 16);
        const uint32_t expectedIsOeVa = (uint32_t)strtoul(argv[4], NULL, 16);
        const int expectedOe1 = atoi(argv[5]);
        const uint32_t regFnVa = (uint32_t)strtoul(argv[6], NULL, 16);

        unsigned char bufCmd[256], bufIsOe[40], bufReg[40];
        check(readElfVa(elfPath, getAudioCmdVa, bufCmd, sizeof(bufCmd)), "ELF read getCommandIdForCurrentAudioSource");
        const unsigned long decodedIsOe = oeDecodeIsOeAudioSrcFn(bufCmd, sizeof(bufCmd), getAudioCmdVa, 4);
        check(decodedIsOe == expectedIsOeVa, "ELF decoded isOnlineEntertainmentAudioSource matches expected VA");

        check(readElfVa(elfPath, (uint32_t)decodedIsOe, bufIsOe, sizeof(bufIsOe)), "ELF read isOnlineEntertainmentAudioSource");
        int oe1 = -1, cnt = 0;
        check(oeDecodeOeAudioSourceBase(bufIsOe, sizeof(bufIsOe), &oe1, &cnt) && oe1 == expectedOe1 && cnt == 3,
              "ELF decoded OE_1 and count==3 match expected");

        check(readElfVa(elfPath, regFnVa, bufReg, sizeof(bufReg)), "ELF read registerForAudioSource");
        check(oeIsBspRegisterAudioSrcFn(bufReg, sizeof(bufReg)), "ELF verified registerForAudioSource");
        printf("ELF %s: isOe=0x%lx OE_1=0x%x OE_2=0x%x cnt=%d regFn=0x%x\n",
               elfPath, decodedIsOe, oe1, oe1 + 1, cnt, regFnVa);
    }

    printf("test_oe_audio_probe_host: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
