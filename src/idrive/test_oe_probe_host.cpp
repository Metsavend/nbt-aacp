// Host test of oe_probe.hpp against exact x86 byte sequences from HmiMain3D (newer NBT) and HmiMain3D_B13322A
// (NBT_3D1309_Release), plus synthetic encoding variants and negative cases:
//   g++ -Wall -Wextra -Isrc/idrive src/idrive/test_oe_probe_host.cpp && ./a.out
#include <stdio.h>
#include "oe_probe.hpp"

static int g_fail = 0, g_checks = 0;
static void check(bool ok, const char* what)
{
    ++g_checks;
    printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        ++g_fail;
}

int main()
{
    // 1. Exact bytes preceding `push $"!\"CRemoteHmiIds::addId\""` in newer HmiMain3D (0x8d6e835..0x8d6e870):
    //    mov 0x98(%eax), %eax; sub $-0x80, %eax -> remIds=+0x98 (152), stateMap=+0x80 (128)
    {
        static const unsigned char newerAddId[] = {
            0x8b, 0x10, 0x89, 0x04, 0x24, 0xff, 0x52, 0x78,
            0x83, 0xc4, 0x0c, 0x8d, 0x55, 0xf4, 0x52, 0x8d, 0x55, 0x0c, 0x52,
            0x8b, 0x80, 0x98, 0x00, 0x00, 0x00,             // mov 0x98(%eax), %eax
            0x83, 0xe8, 0x80,                               // sub $-0x80, %eax  (+128)
            0x50, 0xe8, 0x7f, 0x13, 0x00, 0x00,
            0x83, 0xc4, 0x10, 0x84, 0xc0, 0x74, 0x1f,
            0x51, 0x51, 0x6a, 0x00, 0x6a, 0x00,
            0x68, 0x28, 0x7c, 0x6b, 0x09, 0x6a, 0x4d, 0x68, 0xce, 0x79, 0x6b, 0x09
        };
        long rem = -1, map = -1;
        const bool ok = oeDecodeRemIdsOffsets(newerAddId, sizeof newerAddId, &rem, &map);
        check(ok && rem == 152 && map == 128, "newer HmiMain3D addId: remIds=+152 (0x98), stateMap=+128 (0x80)");
    }

    // 2. Exact bytes preceding `push $"!\"CRemoteHmiIds::addId\""` in HmiMain3D_B13322A (0x8c9f62d..0x8c9f668):
    //    mov 0x88(%eax), %eax; sub $-0x80, %eax -> remIds=+0x88 (136), stateMap=+0x80 (128)
    {
        static const unsigned char b13AddId[] = {
            0x8b, 0x10, 0x89, 0x04, 0x24, 0xff, 0x52, 0x78,
            0x83, 0xc4, 0x0c, 0x8d, 0x55, 0xf4, 0x52, 0x8d, 0x55, 0x0c, 0x52,
            0x8b, 0x80, 0x88, 0x00, 0x00, 0x00,             // mov 0x88(%eax), %eax
            0x83, 0xe8, 0x80,                               // sub $-0x80, %eax  (+128)
            0x50, 0xe8, 0x8d, 0x0e, 0x00, 0x00,
            0x83, 0xc4, 0x10, 0x84, 0xc0, 0x74, 0x1f,
            0x51, 0x51, 0x6a, 0x00, 0x6a, 0x00,
            0x68, 0x60, 0x2b, 0x59, 0x09, 0x6a, 0x4d, 0x68, 0xe5, 0x28, 0x59, 0x09
        };
        long rem = -1, map = -1;
        const bool ok = oeDecodeRemIdsOffsets(b13AddId, sizeof b13AddId, &rem, &map);
        check(ok && rem == 136 && map == 128, "B13322A addId: remIds=+136 (0x88), stateMap=+128 (0x80)");
    }

    // 3. Alternate encodings (disp8 + add $imm8, disp32 + add $imm32)
    {
        static const unsigned char alt1[] = { 0x90, 0x8b, 0x40, 0x7c, 0x83, 0xc0, 0x70, 0x50, 0x90 };
        long rem = -1, map = -1;
        check(oeDecodeRemIdsOffsets(alt1, sizeof alt1, &rem, &map) && rem == 0x7c && map == 0x70,
              "alternate encoding: mov disp8(%eax),%eax + add $imm8,%eax");

        static const unsigned char alt2[] = { 0x8b, 0x80, 0xa4, 0x00, 0x00, 0x00, 0x05, 0x90, 0x00, 0x00, 0x00 };
        rem = -1; map = -1;
        check(oeDecodeRemIdsOffsets(alt2, sizeof alt2, &rem, &map) && rem == 0xa4 && map == 0x90,
              "alternate encoding: mov disp32(%eax),%eax + add $imm32,%eax");
    }

    // 4. Negative cases for oeDecodeRemIdsOffsets (unaligned, out-of-range, noise, null/short)
    {
        static const unsigned char badUnaligned[] = { 0x8b, 0x80, 0x89, 0x00, 0x00, 0x00, 0x83, 0xe8, 0x80 };
        static const unsigned char badSmall[]     = { 0x8b, 0x80, 0x10, 0x00, 0x00, 0x00, 0x83, 0xe8, 0x80 };
        static const unsigned char noise[]        = { 0x55, 0x89, 0xe5, 0x53, 0x83, 0xec, 0x10, 0xc9, 0xc3 };
        long rem = 152, map = 128;
        check(!oeDecodeRemIdsOffsets(badUnaligned, sizeof badUnaligned, &rem, &map) && rem == 152 && map == 128,
              "rejects unaligned remIds offset and preserves defaults");
        check(!oeDecodeRemIdsOffsets(badSmall, sizeof badSmall, &rem, &map),
              "rejects implausibly small remIds offset");
        check(!oeDecodeRemIdsOffsets(noise, sizeof noise, &rem, &map),
              "returns false on unrelated code");
        check(!oeDecodeRemIdsOffsets(0, 64, &rem, &map) && !oeDecodeRemIdsOffsets(noise, 5, &rem, &map),
              "handles null/short buffer");
    }

    // 5. Exact bytes from CHmiApplicationManager::activateMacroApplication in newer HmiMain3D (0x80b64e8..0x80b6520)
    {
        static const unsigned char newerMacro[] = {
            0x55, 0x89, 0xe5, 0x83, 0xec, 0x1c,             // prologue stub
            0x83, 0xec, 0x0c, 0x56, 0xe8, 0x83, 0xff, 0xff, 0xff, 0x83, 0xc4, 0x10, 0x83, 0xf8, 0x0a, 0x74, 0x33,
            0x83, 0xec, 0x0c, 0x56, 0xe8, 0x72, 0xff, 0xff, 0xff, 0x83, 0xc4, 0x10, 0x83, 0xf8, 0x0b, 0x74, 0x22,
            0x83, 0xec, 0x0c, 0x56, 0xe8, 0x61, 0xff, 0xff, 0xff, 0x83, 0xc4, 0x10, 0x83, 0xf8, 0x0c, 0x74, 0x11,
            0x83, 0xf8, 0x0e, 0x75, 0x27                    // later jne sentinel must be ignored
        };
        int apps[3] = { -1, -1, -1 };
        const bool ok = oeDecodeMacroAppIds(newerMacro, sizeof newerMacro, apps);
        check(ok && apps[0] == 10 && apps[1] == 11 && apps[2] == 12,
              "newer HmiMain3D activateMacroApplication: macroApps = 10, 11, 12");
        check(oeIsMacroApp(10, apps) && oeIsMacroApp(11, apps) && oeIsMacroApp(12, apps) && !oeIsMacroApp(13, apps),
              "oeIsMacroApp matches 10/11/12 only");
    }

    // 6. Exact bytes from CHmiApplicationManager::activateMacroApplication in HmiMain3D_B13322A (0x80b4ddc..0x80b4e14)
    {
        static const unsigned char b13Macro[] = {
            0x55, 0x89, 0xe5, 0x83, 0xec, 0x1c,
            0x83, 0xec, 0x0c, 0x56, 0xe8, 0x83, 0xff, 0xff, 0xff, 0x83, 0xc4, 0x10, 0x83, 0xf8, 0x0c, 0x74, 0x33,
            0x83, 0xec, 0x0c, 0x56, 0xe8, 0x72, 0xff, 0xff, 0xff, 0x83, 0xc4, 0x10, 0x83, 0xf8, 0x0d, 0x74, 0x22,
            0x83, 0xec, 0x0c, 0x56, 0xe8, 0x61, 0xff, 0xff, 0xff, 0x83, 0xc4, 0x10, 0x83, 0xf8, 0x0e, 0x74, 0x11,
            0x83, 0xf8, 0x10, 0x75, 0x27
        };
        int apps[3] = { 10, 11, 12 };
        const bool ok = oeDecodeMacroAppIds(b13Macro, sizeof b13Macro, apps);
        check(ok && apps[0] == 12 && apps[1] == 13 && apps[2] == 14,
              "B13322A activateMacroApplication: macroApps = 12, 13, 14");
        check(!oeIsMacroApp(10, apps) && oeIsMacroApp(12, apps) && oeIsMacroApp(13, apps) && oeIsMacroApp(14, apps),
              "oeIsMacroApp matches 12/13/14 only");
    }

    // 7. Negative cases for oeDecodeMacroAppIds (only 2 checks, jne instead of je, duplicates)
    {
        static const unsigned char onlyTwo[] = {
            0xe8, 0, 0, 0, 0, 0x83, 0xc4, 0x10, 0x83, 0xf8, 0x0a, 0x74, 0x10,
            0xe8, 0, 0, 0, 0, 0x83, 0xc4, 0x10, 0x83, 0xf8, 0x0b, 0x74, 0x10,
            0xe8, 0, 0, 0, 0, 0x83, 0xc4, 0x10, 0x83, 0xf8, 0x0c, 0x75, 0x10   // jne, not je
        };
        int apps[3] = { 10, 11, 12 };
        check(!oeDecodeMacroAppIds(onlyTwo, sizeof onlyTwo, apps) && apps[0] == 10 && apps[1] == 11 && apps[2] == 12,
              "rejects incomplete match and preserves default macroApps");
    }

    printf("%d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
