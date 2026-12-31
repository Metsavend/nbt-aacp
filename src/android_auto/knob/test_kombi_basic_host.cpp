// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
//
// Host test of kombi_basic.hpp: the base cluster's (KOMBI low) list line against the line the cluster showed (car
// 2026-12-23: "NBT TEST" to 3002 E0/02 C04), and the detection rule.
//   g++ -std=c++11 -Wall -I. test_kombi_basic_host.cpp -o /tmp/tb && /tmp/tb
#include "kombi_basic.hpp"
#include <stdio.h>
#include <string.h>

static int g_fail = 0, g_n = 0;

static std::string hex(const std::vector<uint8_t>& v) {
    std::string s;
    char b[3];
    for (size_t i = 0; i < v.size(); ++i) { snprintf(b, sizeof(b), "%02x", v[i]); s += b; }
    return s;
}

static void check(const char* what, const std::vector<uint8_t>& got, const char* want) {
    ++g_n;
    const std::string h = hex(got);
    if (h == want) return;
    ++g_fail;
    printf("FAIL %s\n  got  %s\n  want %s\n", what, h.c_str(), want);
}

static void checkKind(const char* what, kbasic::Kind got, kbasic::Kind want) {
    ++g_n;
    if (got == want) return;
    ++g_fail;
    printf("FAIL %s\n  got  %d\n  want %d\n", what, (int)got, (int)want);
}

static void checkTrack(const char* what, const kbasic::Track& got, unsigned focus, long long skipMs) {
    ++g_n;
    if (got.focus == focus && got.skipMs == skipMs) return;
    ++g_fail;
    printf("FAIL %s\n  got  focus %u, skip %lld\n  want focus %u, skip %lld\n", what, got.focus, got.skipMs, focus, skipMs);
}

int main() {
    using namespace kbasic;
    // car 2026-12-23: shown on the cluster
    check("NBT TEST", line(0x02, 0x13, "NBT TEST"), "02130100ffff00004e00420054002000540045005300540000");
    check("clear", clear(), "00000000ffff000000");
    check("empty text", line(0x02, 0x10, ""), "02100100ffff000000");
    // 25 characters, after the filter
    std::vector<uint8_t> l = line(0x02, 0x13, std::string(35, 'a'));
    check("cut at 25: size", std::vector<uint8_t>(1, (uint8_t)l.size()), "3b");   // 6 + 1 + 50 + 2 = 59
    check("cut at 25: last", std::vector<uint8_t>(l.end() - 4, l.end()), "00610000");
    check("accent kept, emoji out", line(0x02, 0x10, "Caf\xc3\xa9 \xe2\x9d\xa4"), "02100100ffff00004300610066" "00e90000");
    // arrow rows: words plus the arrow, the arrow not filtered
    check("next", rowLine(0x02, 0x12, kombi::symbolRow(1, 2)),
          "02120100ffff00" "004e00650078007400200074007200610063006b0020203a" "0000");
    check("prev", rowLine(0x02, 0x11, kombi::symbolRow(2, 1)),
          "02110100ffff00" "2039" "0020" "0050" "0072" "0065" "0076" "0069" "006f" "0075" "0073" "0020" "0074" "0072"
          "0061" "0063" "006b" "0000");
    check("text row = line", rowLine(0x02, 0x13, kombi::textRow("Song", true)), hex(line(0x02, 0x13, "Song")).c_str());
    // flags
    check("first", std::vector<uint8_t>(1, flags(3, 1, true)), "12");
    check("middle", std::vector<uint8_t>(1, flags(3, 2, true)), "13");
    check("last", std::vector<uint8_t>(1, flags(3, 3, true)), "11");
    check("not selectable", std::vector<uint8_t>(1, flags(3, 2, false)), "03");
    check("one row", std::vector<uint8_t>(1, flags(1, 1, true)), "10");
    // listLine: the focused row; empty rows clear; focus 0 is row 1; past the end is the last
    std::vector<kombi::Row> rows;
    rows.push_back(kombi::symbolRow(1, 2));
    rows.push_back(kombi::textRow("Song", true));
    rows.push_back(kombi::symbolRow(2, 1));
    std::vector<std::string> act;
    act.push_back("next"); act.push_back("playpause"); act.push_back("prev");
    check("focus 2", listLine(rows, 2, act), hex(line(0x02, 0x13, "Song")).c_str());
    check("focus 0", listLine(rows, 0, act), hex(rowLine(0x02, 0x12, rows[0])).c_str());
    check("focus 9", listLine(rows, 9, act), hex(rowLine(0x02, 0x11, rows[2])).c_str());
    check("no rows", listLine(std::vector<kombi::Row>(), 1, std::vector<std::string>()), "00000000ffff000000");
    act[1] = "";
    check("no action", listLine(rows, 2, act), hex(line(0x02, 0x03, "Song")).c_str());
    // the icon: the list id byte
    check("media icon", listLine(rows, 2, act, kIconMedia), hex(line(0x04, 0x03, "Song")).c_str());
    check("call icon", listLine(rows, 2, act, kIconCall), hex(line(0x0B, 0x03, "Song")).c_str());
    check("no rows, icon", listLine(std::vector<kombi::Row>(), 1, std::vector<std::string>(), kIconRing), "00000000ffff000000");
    // detection: any 0101 answer wins, even late; 3002 only after kDecideMs
    checkKind("6WA", decide(true, true, 0), kSixWa);
    checkKind("6WA late", decide(true, true, 9000), kSixWa);
    checkKind("6WA alone", decide(true, false, 5000), kSixWa);
    checkKind("basic early", decide(false, true, 1000), kWait);
    checkKind("basic", decide(false, true, 3000), kBasic);
    checkKind("none yet", decide(false, false, 2999), kWait);
    checkKind("none", decide(false, false, 3000), kNone);
    // which E0 message is an answer: anything from 0101 (the trip poll's answers too); from 3002 only the E0/02 FktIDs
    check("0101 FktIDs", std::vector<uint8_t>(1, (uint8_t)answerFrom(0x0101, 0x00, 0x000, 0xC)), "01");
    check("0101 trip 509", std::vector<uint8_t>(1, (uint8_t)answerFrom(0x0101, 0x00, 0x509, 0xC)), "01");
    check("0101 error", std::vector<uint8_t>(1, (uint8_t)answerFrom(0x0101, 0x00, 0x000, 0xF)), "01");
    check("3002 E0/02 FktIDs", std::vector<uint8_t>(1, (uint8_t)answerFrom(0x3002, 0x02, 0x000, 0xC)), "02");
    check("0102 status", std::vector<uint8_t>(1, (uint8_t)answerFrom(0x0102, 0x00, 0x000, 0xC)), "01");
    check("0102 trip", std::vector<uint8_t>(1, (uint8_t)answerFrom(0x0102, 0x00, 0x509, 0xC)), "01");
    check("0102 error", std::vector<uint8_t>(1, (uint8_t)answerFrom(0x0102, 0x00, 0x000, 0xF)), "00");
    check("0102 E0/02", std::vector<uint8_t>(1, (uint8_t)answerFrom(0x0102, 0x02, 0x000, 0xC)), "00");
    check("3002 E0/02 C05", std::vector<uint8_t>(1, (uint8_t)answerFrom(0x3002, 0x02, 0xC05, 0xC)), "00");
    check("3002 E0/02 error", std::vector<uint8_t>(1, (uint8_t)answerFrom(0x3002, 0x02, 0x000, 0xF)), "00");
    check("3002 E0/00", std::vector<uint8_t>(1, (uint8_t)answerFrom(0x3002, 0x00, 0x000, 0xC)), "00");
    check("HMI", std::vector<uint8_t>(1, (uint8_t)answerFrom(0x2021, 0x02, 0x000, 0xC)), "00");
    // after next / previous: back to the title with the new one, or kBackMs after the push
    check("no skip, new title", std::vector<uint8_t>(1, backToTitle(0, 9000, true)), "00");
    check("no skip, time", std::vector<uint8_t>(1, backToTitle(0, 9000, false)), "00");
    check("skip, new title", std::vector<uint8_t>(1, backToTitle(5000, 5300, true)), "01");
    check("skip, waiting", std::vector<uint8_t>(1, backToTitle(5000, 6999, false)), "00");
    check("skip, same title", std::vector<uint8_t>(1, backToTitle(5000, 7000, false)), "01");
    check("skip, loop time before the push", std::vector<uint8_t>(1, backToTitle(5000, 4999, false)), "00");
    // the track list drawn again (F30, 2026-12-30: previous pushed while paused, the "|| " went 0.3 s later, the title
    // came 1.3 s after the push; in between a push must still skip)
    checkTrack("skip, only the pause mark went", redrawn(3, 5000, 5324, "Lisztomania", "Lisztomania"), 3, 5000);
    checkTrack("skip, then the new title", redrawn(3, 5000, 6273, "Lisztomania", "Live Forever"), 2, 0);
    checkTrack("skip, the mark went after kBackMs", redrawn(3, 5000, 7000, "Lisztomania", "Lisztomania"), 2, 0);
    checkTrack("no skip, pause mark", redrawn(1, 0, 9000, "Lisztomania", "Lisztomania"), 1, 0);
    checkTrack("no skip, new title", redrawn(1, 0, 9000, "Lisztomania", "Live Forever"), 1, 0);
    printf("%d/%d passed\n", g_n - g_fail, g_n);
    return g_fail ? 1 : 0;
}
