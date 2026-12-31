// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
//
// kombi_basic.hpp - the lists on the base instrument cluster (BKOMBI, "KOMBI low": K-CAN only, no 6WA/6WB). Such a car
// has no cluster at MOST 0101, so the FBlock CA lists of kombi_list.hpp go "not delivered" and the cluster shows "Not
// available". The HMI's own path for it (HmiMain3D, CPxyKIListBasic) is FBlock E0 (KombiInterface) instance 02 at the
// ZGW (3002), which passes it on over K-CAN: the cluster shows one line, the list's focused row.
//   C04 (write only), a Set (op 0): [list id][flags][01][00][ff][ff], then the text: 00, UTF-16BE, 00 00
//       the text at most 25 characters (the HMI sends 30, the cluster shows 25: F30 and MINI F56, 2026-12); flags 10 when the row is selectable, plus 2 first row, 1 last row, 3 a row in
//       between (lists of more than one row)
//   clear: 00 00 00 00 ff ff and an empty text
//   C05: one byte of state (Get: 00)
// Car 2026-12-23 (F30 BKOMBI): "02 13 01 00 ff ff" + "NBT TEST" from our own MOST device showed on the cluster; list ids
// 01 and 03 did nothing. The HMI writes its own line at every roller turn; the last line sent stays.
// The list id is the line's icon. Car 2026-12-26 (MINI F56 BKOMBI, kaiserdj, #251): 01 / 02 / 05 a radio, 03 / 04 / 06 / 07
// a media player, 08 / 09 a phone (speech bubble and handset), 0A a speaking person and 0B a contact, both in a blue
// frame; 0C..0F show nothing (the trip computer stays). The F30 (2026-12-28) shows the same for 01..0B, 01 and 03
// too (on 2026-12-23 they showed nothing); 0C..0F not tried there.
#pragma once
#include "kombi_list.hpp"

namespace kbasic {

enum { kMaxChars = 25, kListId = 0x02, kDecideMs = 3000, kBackMs = 2000 };
// the line's icon per list (the list id)
enum Icon { kIconRadio = 0x02, kIconMedia = 0x04, kIconPhone = 0x08, kIconRing = 0x0A, kIconCall = 0x0B };
enum Fkt { kLine = 0xC04 };
enum Kind { kWait, kSixWa, kBasic, kNone };
// the arrows of the track list's words, written past the symbol filter (not car-tested; '>' / '<' if they show '?')
const unsigned kArrowNext = 0x203A, kArrowPrev = 0x2039;

// focus 1-based
inline uint8_t flags(unsigned rows, unsigned focus, bool selectable) {
    uint8_t f = selectable ? 0x10 : 0x00;
    if (rows > 1) f |= focus <= 1 ? 2 : focus >= rows ? 1 : 3;
    return f;
}

inline void head(std::vector<uint8_t>& v, uint8_t id, uint8_t flags) {
    v.push_back(id); v.push_back(flags); v.push_back(0x01); v.push_back(0x00); v.push_back(0xFF); v.push_back(0xFF);
    v.push_back(0x00);
}

inline std::vector<uint8_t> line(uint8_t id, uint8_t flags, const std::string& text) {
    std::vector<uint8_t> v;
    head(v, id, flags);
    kombi::putText(v, text, kMaxChars);
    kombi::put16(v, 0);
    return v;
}

inline std::vector<uint8_t> clear() {
    std::vector<uint8_t> v = line(0x00, 0x00, "");
    v[2] = 0x00;
    return v;
}

// a row; the track list's symbol rows as words: sym 1 (its top row) next, sym 2 previous
inline std::vector<uint8_t> rowLine(uint8_t id, uint8_t flags, const kombi::Row& r) {
    if (!r.text.empty() || (r.sym != 1 && r.sym != 2)) return line(id, flags, r.text);
    std::vector<uint8_t> v;
    head(v, id, flags);
    if (r.sym == 1) {
        kombi::putText(v, "Next track", kMaxChars);
        kombi::put16(v, ' ');
        kombi::put16(v, kArrowNext);
    } else {
        kombi::put16(v, kArrowPrev);
        kombi::put16(v, ' ');
        kombi::putText(v, "Previous track", kMaxChars);
    }
    kombi::put16(v, 0);
    return v;
}

// the list's line: its focused row (1-based; 0 the first, past the end the last), selectable when it has an action,
// with the list's icon (Icon); no rows clear the line
inline std::vector<uint8_t> listLine(const std::vector<kombi::Row>& rows, unsigned focus,
                                     const std::vector<std::string>& act, uint8_t icon = kListId) {
    if (rows.empty()) return clear();
    const unsigned n = (unsigned)rows.size();
    const unsigned f = focus < 1 ? 1 : focus > n ? n : focus;
    const bool selectable = f - 1 < act.size() && !act[f - 1].empty();
    return rowLine(icon, flags(n, f, selectable), rows[f - 1]);
}

// after a push on next / previous (skipMs its time, 0 none) the line goes back to the title: with the new one, or
// kBackMs after the last push when it stays the same (previous starts the song again). Until then a push skips again.
inline bool backToTitle(long long skipMs, long long now, bool newTitle) {
    return skipMs != 0 && (newTitle || now - skipMs >= kBackMs);
}
// the track list drawn again: its row, and the skip still waited for. The titles without the pause mark: a skip while
// paused starts the music, and the mark going away is no new title (F30, 2026-12-30: the next push was play / pause)
struct Track { unsigned focus; long long skipMs; };
inline Track redrawn(unsigned focus, long long skipMs, long long now, const std::string& was, const std::string& title) {
    Track t = { focus, skipMs };
    if (backToTitle(skipMs, now, title != was)) { t.focus = 2; t.skipMs = 0; }
    return t;
}

// a FBlock E0 message as an answer: kFromSix any from 0101 (an error too, and the trip poll's answers: a cluster is
// there; a "not delivered" never reaches the routes), or an E0/00 Status from 0102, where some F25 / F26 have their
// cluster (discussion 287; only an answer, as 0101 there refuses with an error), kFromBasic the status of 3002 E0/02's
// FktIDs, 0 anything else
enum From { kFromSix = 1, kFromBasic = 2 };
inline int answerFrom(uint16_t src, uint8_t inst, uint16_t fkt, uint8_t op) {
    if (src == 0x0101) return kFromSix;
    if (src == 0x0102 && inst == 0x00 && op == 0xC) return kFromSix;
    if (src == 0x3002 && inst == 0x02 && fkt == 0x000 && op == 0xC) return kFromBasic;
    return 0;
}

// the cluster, from the answers to a FktIDs Get to 0101 E0/00, 0102 E0/00 and 3002 E0/02, waitedMs after them: an answer
// from the cluster (answerFrom) is a 6WA/6WB (even a late one: such a car never stays in this mode); 3002 alone, once kDecideMs went by, a BKOMBI
inline Kind decide(bool kombiAnswered, bool basicAnswered, long long waitedMs) {
    if (kombiAnswered) return kSixWa;
    if (waitedMs < kDecideMs) return kWait;
    return basicAnswered ? kBasic : kNone;
}

}  // namespace kbasic
