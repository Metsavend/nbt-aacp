// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 the NBT Android Auto contributors
//
// song_list.hpp - the songs in the instrument cluster's lists: the title with its place in the queue ("Title 5/25"), and
// the phone's queue to choose from (nbt_carplay's nbt-cp-queue, cp_iap2.c queue_show).
// No car code in here; test_song_list_host.cpp runs it on a PC. The lists themselves: nbt_knob.cpp (kl), kombi_list.hpp.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <vector>
#include "cluster_scene.hpp"
#include "kombi_list.hpp"

namespace songs {

// the third line of nbt-cp-nowplaying / nbt-aa-nowplaying: "queue index (0-based, -1 not known) queue count"
struct Place { int index, count; };
inline Place place(const std::string& line) {
    Place p = { -1, 0 };
    if (sscanf(line.c_str(), "%d %d", &p.index, &p.count) != 2 || p.index < 0 || p.count < 1 || p.index >= p.count) {
        p.index = -1;
        p.count = 0;
    }
    return p;
}

// the title with its place, in the characters a row of the cluster has (kombi::kMaxChars; more is cut off there): a long
// title is shortened with an ellipsis, so that the place is always whole. The title alone for a queue of one, a place
// that is not known, and one that would take more than kPlaceMax characters ("12345/67890": too little title left).
enum { kPlaceMax = 10 };
inline std::string withPlace(const std::string& title, const Place& p) {
    char b[32];
    if (p.index < 0 || p.count < 2) return title;
    const int n = snprintf(b, sizeof(b), " %d/%d", p.index + 1, p.count);
    std::vector<uint8_t> u;
    kombi::putText(u, title, (size_t)-1);   // as the cluster gets it: without what it cannot show
    const size_t have = u.size() / 2, room = (size_t)(kombi::kMaxChars - n);
    if (n > kPlaceMax || !have) return title;
    std::string out;
    size_t keep = have <= room ? have : room - 1;
    while (have > room && keep && u[2 * keep - 2] == 0 && u[2 * keep - 1] == ' ') --keep;   // no space before the ellipsis
    for (size_t i = 0; i < keep; ++i) cscene::utf8(out, (unsigned)(u[2 * i] << 8 | u[2 * i + 1]));
    return out + (have > room ? "\xe2\x80\xa6" : "") + b;
}

// the queue: "list number, index of the first song here (0-based), songs in the queue, songs here", then a title a line
struct Queue {
    std::string head;                  // the first line: another one = another list, or another part of it
    unsigned list, start, total;
    std::vector<std::string> titles;
    Queue() : list(0), start(0), total(0) {}
    bool has(unsigned song) const { return song >= start && song - start < titles.size(); }
};
// false for a file that is not whole
inline bool parse(const std::string& text, Queue& q) {
    q = Queue();
    unsigned rows = 0;
    if (sscanf(text.c_str(), "%u %u %u %u", &q.list, &q.start, &q.total, &rows) != 4 || !rows || q.start >= q.total ||
        rows > q.total - q.start) return false;
    size_t a = text.find('\n'), b;
    q.head = text.substr(0, a);
    for (; q.titles.size() < rows && a != std::string::npos && (b = text.find('\n', a + 1)) != std::string::npos; a = b)
        q.titles.push_back(text.substr(a + 1, b - a - 1));
    return q.titles.size() == rows;
}

// the first of the at most `most` rows the cluster gets, around the song in focus (songs of the queue, 0-based)
inline unsigned firstRow(const Queue& q, unsigned focus, unsigned most) {
    const unsigned n = (unsigned)q.titles.size();
    if (n <= most || focus < q.start + most / 2) return q.start;
    const unsigned first = focus - most / 2, last = q.start + n - most;
    return first < last ? first : last;
}

// a song's row: its title, or its number where the phone gave none
inline std::string row(const Queue& q, unsigned song) {
    if (!q.titles[song - q.start].empty()) return q.titles[song - q.start];
    char b[24];
    snprintf(b, sizeof(b), "%u", song + 1);
    return b;
}

// the focus after the list changed under it: the same song where it is still at that place; else the song playing
inline unsigned keepFocus(const Queue& was, const Queue& now, unsigned focus, unsigned playing) {
    return was.has(focus) && now.has(focus) && was.titles[focus - was.start] == now.titles[focus - now.start] ? focus
                                                                                                              : playing;
}

}  // namespace songs
