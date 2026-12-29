/* nbt_carplay: the iPhone's play queue over iAP2: the file transfer that carries it, and what is in it.
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 the NBT Android Auto contributors
 *
 * No car code and no link in here; cp_iap2.c uses it, test_iap2_queue_host.c runs it on a PC.
 *
 * StartNowPlayingUpdates (5000) can ask for the queue itself beside its index and count: playback attribute 14 (is
 * there a list) and 17 with a u32 (how many songs around the one playing at most; not 15, the number of the transfer
 * that brings it: with it the iPhone sends the songs' persistent ids alone), and group 2 with what each song shall carry (0 persistent id, 1 title, 12 artist). The iPhone then sends the
 * list as a file on session 12, which our SYN has always declared. SetNowPlayingInformation (5003) makes it play a
 * song of it: 1 the queue index u32; 2 the start of the window u32, ffffffff = around the song playing.
 * From open code and notes, none of it from Apple's papers: the messages and what iOS checks in them:
 * iamr0s/carvex-carplay-research (GPL-3.0; accessoryd of iOS 27) and usenocturne/nocturne; the file transfer and the
 * list's layout: rGnng/iap2tab5 (runs with an iPod touch); the transfer's names: cfraz89/slipstream (a Wireshark
 * dissector).
 *
 * A file transfer: datagrams [id][op][data]. The iPhone: setup (04: size u64, type u16), then the data (00, first
 * piece +80, last +40). We: start (01) after the setup, success (05) after the last piece, or failure (06). */
#ifndef CP_QUEUE_H
#define CP_QUEUE_H
#include <stdlib.h>
#include <string.h>
#include "cp.h"

enum { QF_DATA = 0, QF_START = 1, QF_CANCEL = 2, QF_SETUP = 4, QF_SUCCESS = 5, QF_FAILURE = 6, QF_LAST = 0x40,
       QF_FIRST = 0x80 };
enum { QT_ITEMS = 6 };   /* the file type of a list of songs */
enum { Q_FILE_MAX = 1 << 20, Q_STALL_MS = 15000 };
/* what a datagram meant: the setup of a new list, its last piece, its end without a list */
enum { Q_NOTHING, Q_NEW, Q_DONE, Q_FAILED };

/* the one transfer taken at a time: a newer list replaces one still on its way */
struct q_file {
    int on;
    unsigned id, n, size;   /* size from the setup, 0: not said */
    unsigned char* d;
    long long at;           /* its latest datagram */
};

static void q_file_free(struct q_file* f)
{
    free(f->d);
    memset(f, 0, sizeof(*f));
}

/* one datagram from the iPhone. *reply: the op to answer with, 0 = none. Q_DONE: f->d, f->n are the whole file */
static int q_file_in(struct q_file* f, const unsigned char* p, unsigned n, long long now, unsigned* reply)
{
    unsigned op, max;
    *reply = 0;
    if (n < 2)
        return Q_NOTHING;
    op = p[1] & 0x0f;
    if (op == QF_SETUP) {
        if (n < 12 || get16(p + 10) != QT_ITEMS)
            return Q_NOTHING;   /* another file: not answered, as every transfer before */
        q_file_free(f);
        max = get32(p + 6) ? get32(p + 6) : Q_FILE_MAX;
        if (!get32(p + 2) && max <= Q_FILE_MAX)
            f->d = (unsigned char*)malloc(max);
        if (!f->d) {
            *reply = QF_CANCEL;   /* too big */
            return Q_NEW;
        }
        f->on = 1;
        f->id = p[0];
        f->size = get32(p + 6);
        f->at = now;
        *reply = QF_START;
        return Q_NEW;
    }
    if (!f->on || p[0] != f->id)
        return Q_NOTHING;
    f->at = now;
    max = f->size ? f->size : Q_FILE_MAX;
    if (op == QF_DATA) {
        if (p[1] & QF_FIRST)
            f->n = 0;
        if (n - 2 <= max - f->n) {
            memcpy(f->d + f->n, p + 2, n - 2);
            f->n += n - 2;
            if (!(p[1] & QF_LAST))
                return Q_NOTHING;
            if (!f->size || f->n == f->size) {
                f->on = 0;
                *reply = QF_SUCCESS;
                return Q_DONE;
            }
        }
        *reply = QF_FAILURE;   /* more or less than the setup said */
    } else if (op != QF_CANCEL && op != QF_FAILURE)
        return Q_NOTHING;
    q_file_free(f);
    return Q_FAILED;
}

/* a transfer that stopped halfway: 1 once, and it is forgotten */
static int q_file_stalled(struct q_file* f, long long now)
{
    if (!f->on || now - f->at < Q_STALL_MS)
        return 0;
    q_file_free(f);
    return 1;
}

/* A list of items (type 6): 0 count u32, 1 index of the first u32, then one group per song (2). Read by shape, not
 * by the group's number: 0 and 1 with four bytes are the numbers, everything else is a song; a second persistent id
 * (0) or title (1) in one group starts the next song. */
struct q_list {
    int start_known;
    unsigned count, start;   /* as the iPhone says them */
    unsigned songs, titles;  /* in the file: the songs, and how many of them have a title */
};
/* called for each song in turn; title = 0 without one (n: its bytes, a closing NUL may be among them) */
typedef void (*q_song)(void* ctx, unsigned k, const unsigned char* title, unsigned n);

/* 0, or -1 for a file that is not whole parameters */
static int q_list_read(const unsigned char* d, unsigned n, struct q_list* q, q_song song, void* ctx)
{
    unsigned a, len;
    memset(q, 0, sizeof(*q));
    for (a = 0; a < n; a += len) {
        unsigned id, b, c, pl = 0, seen = 0, tn = 0;
        const unsigned char *g, *title = 0;
        if (n - a < 4 || (len = get16(d + a)) < 4 || len > n - a)
            return -1;
        id = get16(d + a + 2);
        g = d + a + 4;
        c = len - 4;
        if (c == 4 && id < 2) {
            if (id == 0)
                q->count = get32(g);
            else {
                q->start = get32(g);
                q->start_known = 1;
            }
            continue;
        }
        for (b = 0;; b += pl) {
            unsigned pid = 2;
            if (b < c) {
                if (c - b < 4 || (pl = get16(g + b)) < 4 || pl > c - b)
                    return -1;
                pid = get16(g + b + 2);
            }
            if (b >= c || (pid < 2 && (seen & 1u << pid))) {   /* the song before is whole */
                if (song)
                    song(ctx, q->songs, title, tn);
                ++q->songs;
                q->titles += title != 0;
                if (b >= c)
                    break;
                title = 0;
                seen = tn = 0;
            }
            if (pid < 2)
                seen |= 1u << pid;
            if (pid == 1 && pl > 4 && g[b + 4]) {
                title = g + b + 4;
                tn = pl - 4;
            }
        }
    }
    return 0;
}

enum { Q_ROWS = 500, Q_MARGIN = 40 };

/* the first of the at most Q_ROWS songs of the list that the cluster gets, the one playing well inside: in steps of
 * 100, so that the file is not written again at every song */
static unsigned q_first(unsigned songs, unsigned playing)
{
    const unsigned first = playing < Q_ROWS / 2 - 50 ? 0 : (playing - (Q_ROWS / 2 - 50)) / 100 * 100;
    return songs <= Q_ROWS ? 0 : first < songs - Q_ROWS ? first : songs - Q_ROWS;
}

/* is the song playing so near an end of what the iPhone sent that it should send the part around it? */
static int q_centre(unsigned start, unsigned songs, unsigned playing, unsigned count)
{
    if (playing < start || playing - start >= songs)
        return 1;
    return (start && playing - start < Q_MARGIN) || (start + songs < count && start + songs - playing <= Q_MARGIN);
}

/* s cut to at most max bytes, never within a UTF-8 character */
static void q_cut(char* s, unsigned max)
{
    unsigned n = (unsigned)strlen(s);
    if (n <= max)
        return;
    n = max;
    while (n && ((unsigned char)s[n] & 0xc0) == 0x80)
        --n;
    s[n] = 0;
}
#endif
