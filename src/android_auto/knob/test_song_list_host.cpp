// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 the NBT Android Auto contributors
//
// Host test of song_list.hpp: the title with its place in the queue, the queue to choose from. All titles are made up.
//   g++ -std=gnu++0x -Wall -Wextra -I. test_song_list_host.cpp -o /tmp/ts && /tmp/ts
#include "song_list.hpp"
#include <stdio.h>

static int g_fail = 0, g_n = 0;

static void check(const char* what, bool ok) {
    ++g_n;
    if (ok) return;
    ++g_fail;
    printf("FAIL %s\n", what);
}
static std::string times(const char* s, int n) {
    std::string o;
    while (n-- > 0) o += s;
    return o;
}

#define DOTS "\xe2\x80\xa6"   // the ellipsis
static void places() {
    const std::string cyr = times("\xd0\x96", 60), jpn = times("\xe6\xad\x8c", 60), fire = "\xf0\x9f\x94\xa5";
    // 25 characters in a row: 20 for the title beside " 5/25"
    const struct { const char* what; std::string title, line, want; } T[] = {
        {"a place", "Song", "4 25", "Song 5/25"},
        {"the first of two", "Song", "0 2", "Song 1/2"},
        {"the last", "Song", "24 25", "Song 25/25"},
        {"a queue of one", "Song", "0 1", "Song"},
        {"an empty queue", "Song", "0 0", "Song"},
        {"not known (Android Auto, no queue)", "Song", "-1 0", "Song"},
        {"no index, a count", "Song", "-1 25", "Song"},
        {"an index past the end", "Song", "25 25", "Song"},
        {"no third line", "Song", "", "Song"},
        {"not numbers", "Song", "x y", "Song"},
        {"5,000 songs", "Song", "4999 5000", "Song 5000/5000"},
        {"a place too long for the row", "Song", "12344 67890", "Song"},
        {"no title", "", "4 25", ""},
        {"paused", "|| Song", "4 25", "|| Song 5/25"},
        {"a title that just fits", "12345678901234567890", "4 25", "12345678901234567890 5/25"},
        {"one more: shortened", "123456789012345678901", "4 25", "1234567890123456789" DOTS " 5/25"},
        {"no space before the ellipsis", "123456789012345678 abcdef", "4 25", "123456789012345678" DOTS " 5/25"},
        {"60 Cyrillic letters", cyr, "4 25", times("\xd0\x96", 19) + DOTS " 5/25"},
        {"60 Japanese characters", jpn, "4 25", times("\xe6\xad\x8c", 19) + DOTS " 5/25"},
        {"5,000 songs, long title", cyr, "4999 5000", times("\xd0\x96", 14) + DOTS " 5000/5000"},
        {"emoji, which the cluster leaves out", fire + " Song " + fire, "4 25", "Song 5/25"},
        {"only emoji", fire, "4 25", fire},
        {"cut in the middle of a character", "Song \xe6\xad", "4 25", "Song 5/25"},
        {"a very long title", std::string(5000, 'a'), "4 25", std::string(19, 'a') + DOTS " 5/25"},
    };
    for (size_t i = 0; i < sizeof(T) / sizeof(T[0]); ++i)
        check(T[i].what, songs::withPlace(T[i].title, songs::place(T[i].line)) == T[i].want);
}

// nbt_carplay's file: list, first song, songs in the queue, titles
static std::string file(unsigned list, unsigned start, unsigned total, unsigned rows, const char* name = "Song") {
    char b[80];
    snprintf(b, sizeof(b), "%u %u %u %u\n", list, start, total, rows);
    std::string o = b;
    for (unsigned i = 0; i < rows; ++i) { snprintf(b, sizeof(b), "%s %u\n", name, start + i); o += b; }
    return o;
}

static void queues() {
    using namespace songs;
    Queue q, w;
    check("25 songs", parse(file(3, 0, 25, 25), q) && q.titles.size() == 25 && q.list == 3 && q.total == 25 &&
                          q.head == "3 0 25 25" && row(q, 24) == "Song 24" && q.has(0) && !q.has(25));
    check("one song", parse(file(1, 0, 1, 1), q) && q.has(0) && !q.has(1));
    const std::string bad[] = { "", file(1, 0, 0, 0), "1 0 5 5", "1 0 5 5\n", "1 0 2 2\nSong 0\nSong",
                                file(1, 20, 25, 6), file(1, 25, 25, 1), "Song\nSong\n" };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i) check("not a whole queue", !parse(bad[i], q));
    check("songs without titles show their number", parse("1 8 20 3\n\n\nLast\n", q) && row(q, 8) == "9" &&
                                                        row(q, 10) == "Last");

    // 200 of 5,000, 30 at a time
    check("200 of 5,000", parse(file(7, 2400, 5000, 200), q));
    check("around the focus, at both ends", firstRow(q, 2500, 30) == 2485 && firstRow(q, 2400, 30) == 2400 &&
                                                firstRow(q, 2599, 30) == 2570);
    bool ok = true;
    for (unsigned f = 2400; f < 2600; ++f) {
        const unsigned a = firstRow(q, f, 30);
        ok = ok && f >= a && f < a + 30 && a >= 2400 && a + 30 <= 2600;
    }
    check("every song can be reached", ok);
    check("a short queue whole", parse(file(1, 0, 12, 12), w) && firstRow(w, 5, 30) == 0);

    parse(file(8, 2450, 5000, 200), w);
    check("the list moved: the focus stays on its song", keepFocus(q, w, 2510, 2520) == 2510);
    check("the song is not in it any more: the one playing", keepFocus(q, w, 2410, 2520) == 2520);
    parse(file(9, 2400, 5000, 200, "Other"), w);
    check("another queue: the one playing", keepFocus(q, w, 2510, 2520) == 2520);
}

int main() {
    places();
    queues();
    printf("%d of %d checks passed\n", g_n - g_fail, g_n);
    return g_fail != 0;
}
