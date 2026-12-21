// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu. GNU GPL version 3 with the additional permission in NOTICE.md (GPLv3 parts).
// Host test of cluster_scene.hpp: the commands nbt_cluster sends become the scene the web page draws.
//   g++ -std=gnu++0x -Wall -Wextra -Isrc/android_auto/knob src/android_auto/knob/test_cluster_scene_host.cpp -o /tmp/tcs && /tmp/tcs
#include <stdio.h>
#include <string>
#include <vector>
#include "cluster_scene.hpp"

static int g_n, g_bad;
static void check(const char* what, bool ok, const std::string& got = "") {
    ++g_n;
    if (!ok) { ++g_bad; printf("FAIL %s\n  %s\n", what, got.c_str()); }
}
static std::vector<uint8_t> bytes(std::initializer_list<int> l) { std::vector<uint8_t> v; for (int x : l) v.push_back((uint8_t)x); return v; }
static bool has(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }

int main() {
    cscene::Scene s;
    check("nothing yet", !s.dirty());
    s.record(0x21B, bytes({0, 0x09, 0x0B}));                                    // fill red into 09
    s.record(0x21D, bytes({0, 0x09, 0, 0, 3, 3, 0, 10, 0, 20, 0, 30, 0, 40, 0xFF, 0xFB, 0, 5}));   // a triangle, x -5
    s.record(0x204, bytes({0, 0x09, 1}));
    check("a command makes it dirty", s.dirty());
    std::string j = s.json("6wa-wide");
    check("the polygon with its colour and points", has(j, "\"9\":{\"v\":1,\"p\":[[3,11,4,1,10,20,30,40,-5,5]]}"), j);
    check("its kind", has(j, "\"kind\":\"6wa-wide\""), j);
    check("clean after json()", !s.dirty());
    s.record(0x21D, bytes({0, 0x09, 0, 0, 3, 1, 0, 1, 0, 2}));                  // item 0 again: replaced
    j = s.json("6wa-wide");
    check("an item replaced", has(j, "\"p\":[[3,11,4,1,1,2]]"), j);
    s.record(0x20E, bytes({0, 0x09, 0, 0x0A}));                                 // swap 09 -> 0A
    j = s.json("6wa-wide");
    check("the swap shows the new one, hides the old", has(j, "\"9\":{\"v\":0") && has(j, "\"10\":{\"v\":1"), j);
    s.record(0x220, bytes({0, 0x09}));
    j = s.json("6wa-wide");
    check("cleared and hidden: left out", !has(j, "\"9\":"), j);
    s.record(0x210, bytes({0, 0x03, 1, '2', '0', '0', 0}));                     // Latin-1
    s.record(0x210, bytes({0, 0x02, 0, 0, 'S', 0x02, 0x19, 0, 'i', 0, 0}));     // UTF-16: Sși
    s.record(0x227, bytes({0, 0x16, 0, 0, 0, 200, 2}));
    j = s.json("6wa-wide");
    check("texts in UTF-8", has(j, "\"2\":\"S\xc8\x99i\"") && has(j, "\"3\":\"200\""), j);
    check("the bar's value", has(j, "\"bar\":{\"22\":200}"), j);
    s.record(0x210, bytes({0, 0x02, 1, '"', '\\', 0}));
    j = s.json("6wa-wide");
    check("quotes escaped", has(j, "\"2\":\"\\\"\\\\\""), j);
    s.record(0x21D, bytes({0, 0x09, 0, 1, 3, 9, 0, 1}));                         // 9 points promised, 1 given
    s.json("x");
    check("a short polygon: no crash", true);
    s.record(0xC05, bytes({0, 0x18, 1, 2, 3}));
    check("a picture: not drawn, not dirty", !s.dirty());
    printf("%d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
