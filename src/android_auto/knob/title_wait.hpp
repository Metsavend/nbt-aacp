// title_wait.hpp - the track list's title after a skip: not the song that was skipped.
//
// A push on next / previous in the cluster's track list goes to the phone at once, but the phone names the new song only
// a moment later. Until then the list (cluster and HUD) still held the old title, which looked like the wrong song
// (user 2026-12-27, Android Auto, release 169). So the list shows kText from the skip until a title other than the old
// one is there. Previous often starts the same song again, and the next song can have the same title: no new title
// comes then, and after kNextMs / kPreviousMs the title there is shown again.
#pragma once
#include <string>

namespace titlewait {

enum { kNextMs = 5000, kPreviousMs = 1500 };
const char* const kText = "...";   // ASCII: the cluster's font lacks most symbols

struct Wait {
    std::string old;    // the title when the skip was sent
    long long until;    // 0: not waiting
    Wait() : until(0) {}
};

// a skip is being sent: `title` is the one there now
inline void skipped(Wait& w, const std::string& title, bool next, long long now) {
    w.old = title;
    w.until = now + (next ? kNextMs : kPreviousMs);
}

// whether the new song's title is still to come; ends the wait once it is there (an empty one is none) or time is up
inline bool waiting(Wait& w, const std::string& title, long long now) {
    if (!w.until) return false;
    if (now < w.until && (title.empty() || title == w.old)) return true;
    w.until = 0;
    return false;
}

// The closed track list, kept up to date in the cluster (user 2026-12-27: the list opened with the song that was over, then
// changed to the one playing). The title is read anew at each opening, so the old one is likely what the cluster still
// had from the list before: it got a title only while the list was open. Now it also gets the list's content, without
// the message that opens it, when the title changes and after any other list or close, which may have replaced it.
enum { kSettleMs = 1000 };   // after a list or close: the cluster is done with it by then

struct Kept {
    std::string title;   // the title the cluster has
    long long ms;        // when it was sent (0: never)
    Kept() : ms(0) {}
};

// whether to send it now; lastMs: the last list or close the cluster got, the HMI's or ours
inline bool keepDue(const Kept& k, const std::string& title, long long lastMs, long long now) {
    if (title.empty() || title == kText || now - lastMs < kSettleMs) return false;
    return !k.ms || title != k.title || lastMs > k.ms;
}

}  // namespace titlewait
