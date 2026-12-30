/* nbt_carplay: iAP2: identification, authentication with the car's chip, CarPlay start.
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 *
 * As nbt_carplay_probe (car 2026-11-23: identification accepted, authentication succeeded with the 2.0B chip,
 * CarPlayAvailability came), then as xcertplay's wired control client: PowerSourceUpdate, the subscriptions,
 * StartHID (media playback remote), and CarPlayStartSession (4301: our IPv6 address on the NCM link, the AirPlay port,
 * our MAC, our Ed25519 key, the source version) for each CarPlayAvailability (4300). The iPhone then connects to the
 * AirPlay receiver (cp_airplay.c). NowPlayingUpdate (5001) gives the playback state for nbt_knob
 * (/fs/ram3/nbt-aa-media: 2 playing, 3 paused).
 * The instrument cluster's lists (nbt_knob, 2026-12-03): the call's number and name, the signal strength, the
 * iPhone's recent calls and favourites, the track playing go to RAM files (see "for the cluster" below), and nbt_knob's
 * commands (/fs/ram3/nbt-cp-cmd: dial a number, reject / end the call) to the iPhone.
 * Link layer: marker FF 55 02 00 EE 10 and a SYN from us; packets FF 5A, length, control (80 SYN, 40 ACK, 10 RST),
 * sequence, acknowledgement, session, header checksum, payload, payload checksum. Session 10 carries the control
 * messages: 40 40, length, id, parameters (length, id, data; groups nest).
 *
 * Three kinds of link (one iap2_run each, several may run at once):
 *   wired      the carkit service; we send marker and SYN, no acknowledgements (retransmission timeout 0)
 *   Bluetooth  RFCOMM through the bridge board (docs/WIRELESS-BRIDGE.md), as xcertplay's wireless client: our marker
 *              until the iPhone answers with its own, then our SYN; acknowledgements on (4 s retransmission, 500 ms
 *              acknowledgement timeout, 4 outstanding): we acknowledge every packet and send no more than the
 *              iPhone's window. Identification with the Bluetooth (17) and wireless CarPlay (24) transports instead of
 *              USB, no power; the iPhone asks for the Wi-Fi (5702) and gets the board's access point (5703, again
 *              after DeviceTransportIdentifierNotification 4e0e); CarPlayStartSession carries the Wi-Fi group (1)
 *   tunnel     the AirPlay stream 130 (cp_airplay.c) after the iPhone came over Wi-Fi: as wired (marker and SYN from
 *              us, no acknowledgements), with the wireless identification
 */
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "../android_auto/nbt_devices.h"
#include "cp.h"
#include "cp_mdns.h"
#include "cp_queue.h"
#include "cp_tel.h"

enum { CONTROL = 10, FILES = 12, QUEUE = 64 };

/* the route guidance display's component identifier: 1 as car-tested wired (F07, iOS 27.0.1); wireless 2, as 1 is the
 * wireless CarPlay transport there */
/* the components' identifiers: wired 0 = USB, 1 = route guidance; wireless 0 = Bluetooth, 1 = wireless CarPlay,
 * 2 = route guidance; wired with wireless offered 0 = USB, 1 = wireless CarPlay, 2 = route guidance, 3 = Bluetooth */
#define ROUTE_GUIDANCE_ID(cp) ((cp)->wireless || (cp)->wireless_offer ? 2u : 1u)

/* The iPhone's play queue (cp_queue.h; discussion 134), asked for on the link that stays: QUEUE_FILE is the list for
 * nbt_knob, QUEUE_SONG its choice for the iPhone. QUEUE_WAIT beside the file: the list stays on screen but may not be
 * the queue's (it changes, or what plays does not fit it), so nothing is chosen from it */
#ifndef QUEUE_RAM
#define QUEUE_RAM "/fs/ram3/"
#endif
#define QUEUE_FILE QUEUE_RAM "nbt-cp-queue"
#define QUEUE_SONG QUEUE_RAM "nbt-cp-song"
#define QUEUE_WAIT QUEUE_RAM "nbt-cp-queue-wait"
#ifndef QUEUE_ANSWER_MS
#define QUEUE_ANSWER_MS 10000
#endif
#ifndef QUEUE_AGAIN_MS
#define QUEUE_AGAIN_MS 2000     /* the list held and no new one on its way: the request once more */
#endif
#ifndef QUEUE_HOLD_MS
#define QUEUE_HOLD_MS 10000     /* ... and gone after this */
#endif
#ifndef QUEUE_RETRY_MS
#define QUEUE_RETRY_MS 3000     /* no list in the cluster though the iPhone has one: the request again after this, then */
#endif                          /* after 4 and 8 times as long; QUEUE_TRIES for a song, so an iPhone that stays without */
#ifndef QUEUE_BUILD_MS
#define QUEUE_BUILD_MS 5500     /* after "no list" the iPhone may be building one (accessoryd gives up after 5 s) */
#endif
#ifndef NUDGE_MS
#define NUDGE_MS 100            /* a song without a queue: repeat pressed after this ... */
#endif
#ifndef NUDGE_ANSWER_MS
#define NUDGE_ANSWER_MS 2000    /* ... and the new setting waited for this long */
#endif
#ifndef QUEUE_FILL_MS
#define QUEUE_FILL_MS 500       /* the first songs of the list are in the cluster: more after this */
#endif
#ifndef QUEUE_SONG_MS
#define QUEUE_SONG_MS 300       /* a list can be on its way for so long: this for each song (0.2 s in a car, queue_fill) */
#define QUEUE_SLACK_MS 1500     /* ... and this */
#endif
#ifndef QUEUE_START_MS
#define QUEUE_START_MS 300      /* the queue's length is told and nothing of a list for so long: none is being made */
#endif
#define QUEUE_TRIES 3           /* one is left alone */
enum { Q_FIRST = 5 };        /* songs asked for first (queue_fill) */
enum { REPEATS = 3 };        /* the settings of repeat: so many presses and it is where it was */
enum { QUEUE_TITLE = 72 };   /* bytes: more than the cluster's 25 characters, and Q_ROWS of them fit nbt_knob's 64 KB (kSongMax) */

struct link {
    const struct iap2_io* io;
    const struct iap2_carplay* cp;
    int mode;
    const char* name;
    unsigned char in[140000];
    unsigned inn;
    unsigned sent_seq, last_rx, synced, peer_maxlen, peer_acks, peer_window, normal;
    unsigned wire_seq, acked, marker_seen, syn_sent;
    long long syn_at, marker_at;
    unsigned char csm[140000];
    unsigned csmn;
    unsigned char frame[70000], msg[70000];
    unsigned char* queue[QUEUE];   /* Bluetooth: whole packets waiting for the iPhone's window */
    unsigned queue_n[QUEUE], queued;
    int identified, authenticated, failed, started, carplay_sent, wifi_sent, wifi_after;
    long long carplay_first_at, carplay_last_at;
    long long start_held_at, start_heard_at, start_asked_at;   /* iap2_bt_start_now() */
    int start_timed_out;
    int peer;                  /* our own Wi-Fi (wifi_gated): its 4e0e came (bt_phone); 2: from a ticked phone */
    int refused;               /* ... and names a phone that is not ticked for wireless */
    unsigned char bt[6];       /* ... that phone's Bluetooth address */
    long long refused_at;      /* ... the tick looked at again then */
    long long wifi_asked_at;   /* ... its 5702 waits for its 4e0e since then (0: none) */
    int basic;   /* the identification without the cluster's messages (PHONE_MSGS), after the iPhone rejected them */
    long long lists_at;   /* StartListUpdates once more then (0: done) */
    long long rg_at;      /* StartRouteGuidanceUpdate again then, when no 5201 / 5202 came (0: done; route_guidance_ask) */
    int rg_seen, rg_tries;   /* route guidance messages from the iPhone on this link, the requests sent again */
    int lists_seen;       /* a ListUpdate came */
    int np_seen;          /* a playback state came */
    int loc_offer;        /* the car's position in the identification (LOC_*; 0: not offered, also with the setting off) */
    int loc_held;         /* the car's position is held back: the iPhone is behind (location_send) */
    int loc_less;         /* identifications rejected with it: 1 = without the speed and yaw, 2 = not at all */
    struct loc_link loc;  /* this link's request for it (0xFFFA) */
    long long np_asked_at;     /* StartNowPlayingUpdates went out last then */
    long long np_empty_at;     /* ... and its empty first answer came, nothing after it yet (0: none) */
    struct {
        int on;               /* this link asks for the queue */
        int asked;            /* 0 not yet, 1 asked, 2 an update came since, 3 with the queue's fields or time is up */
        long long asked_at, centre_at;
        unsigned centre;      /* the song the iPhone was asked to send the part around for */
        struct q_file f;      /* the list coming in ... */
        int stale;            /* ... and the queue changed since it began */
        unsigned char* d;     /* the latest whole list ... */
        unsigned n;
        struct q_list list;
        unsigned rev;         /* ... its number, */
        unsigned count;       /* ... the queue's length when it came (0: not known yet) */
        char head[48];        /* QUEUE_FILE's first line, "" while it is not there, */
        int held;             /* QUEUE_WAIT is beside it, */
        int old;              /* ... the list in d is not the queue any more: only a new one ends that */
        int again;            /* ... and the request was made once more */
        unsigned rows;        /* so many songs are asked for: Q_FIRST, then more up to Q_ROWS (queue_fill), */
        int fill;             /* ... which are on their way, for the same queue; */
        long long shown_at;   /* ... the list in the cluster is from then */
        long long due;        /* a list can be on its way until then: a request before that would end it */
        unsigned early;       /* the part around this song (+ 1) was asked for before any list came */
        long long quiet;      /* the queue's length came alone: asked again then, unless a list is spoken of (0: not) */
        int gaps;             /* lists with songs without a title, one after another */
        long long held_at;
        int has;              /* the iPhone said last that there is a list, */
        int none;             /* ... or that there is none, */
        int tries;            /* ... none is in the cluster: requests made for one since the song began, */
        long long retry_at;   /* ... and when the next is due (0: not set) */
        long long none_at;    /* "no list" came last then, */
        unsigned none_count;  /* ... with the queue this long */
        struct {
            int on;           /* repeat is being pressed round to where it was, */
            int was, last;    /* ... there, and the setting told last */
            unsigned told;    /* ... g_np.repeats before the first press */
            int presses;
            int rounds;       /* for this song */
            long long at;     /* the last press or answer was then; before the first: when it is due */
            char song[128];   /* the song it was done for */
        } nudge;
        char song[128];       /* ... that song, */
        unsigned tried_count; /* ... with the queue this long */
        char text[64 + Q_ROWS * (QUEUE_TITLE + 1)];   /* ... and all of it, built here */
    } q;
};

/* The cluster's messages (2026-12-03): StartListUpdates / ListUpdate (the iPhone's recent calls and favourites),
 * InitiateCall, EndCall and StopListUpdates. In Apple's iAP2 message catalogue (also listed by ChairPlay, GPL-3.0,
 * which does not use them). InitiateCall car-tested here (2026-12-03, redial); the lists' parameters see start_lists.
 * Should the iPhone reject the identification with them, it is sent again without them (l->basic) and CarPlay starts
 * as before. */
static const unsigned short PHONE_SENT[] = {0x4170, 0x4172, 0x415a, 0x415c};
#define PHONE_TAKEN 0x4171

static pthread_mutex_t g_chip = PTHREAD_MUTEX_INITIALIZER;   /* one chip, several links */

static unsigned char csum(const unsigned char* b, unsigned n)
{
    unsigned s = 0, i;
    for (i = 0; i < n; ++i)
        s += b[i];
    return (unsigned char)(0x100 - (s & 0xff));
}

static int outstanding(const struct link* l)
{
    return (int)((l->wire_seq - l->acked) & 0xff);
}

static int wire(struct link* l, const unsigned char* f, unsigned n)
{
    return l->io->write(l->io->ctx, f, n);
}

/* the queued packets the iPhone's window has room for */
static int flush(struct link* l)
{
    unsigned k = 0;
    int r = 0;
    while (k < l->queued && outstanding(l) < (int)l->peer_window) {
        r |= wire(l, l->queue[k], l->queue_n[k]);
        l->wire_seq = l->queue[k][5];
        free(l->queue[k]);
        ++k;
    }
    memmove(l->queue, l->queue + k, (l->queued - k) * sizeof(l->queue[0]));
    memmove(l->queue_n, l->queue_n + k, (l->queued - k) * sizeof(l->queue_n[0]));
    l->queued -= k;
    return r;
}

static int link_packet(struct link* l, unsigned control, unsigned seq, unsigned session, const unsigned char* p,
                       unsigned n)
{
    unsigned char* f = l->frame;
    const unsigned len = 9 + (n ? n + 1 : 0);
    if (len > sizeof(l->frame))
        return -1;
    f[0] = 0xff;
    f[1] = 0x5a;
    put16(f + 2, len);
    f[4] = (unsigned char)control;
    f[5] = (unsigned char)seq;
    f[6] = (unsigned char)l->last_rx;
    f[7] = (unsigned char)session;
    f[8] = csum(f, 8);
    if (n) {
        memcpy(f + 9, p, n);
        f[9 + n] = csum(p, n);
    }
    if (l->mode == IAP2_BLUETOOTH && n && control == 0x40) {   /* data: within the iPhone's window */
        unsigned char* c;
        if (l->queued == QUEUE || !(c = (unsigned char*)malloc(len))) {
            say("%s: send queue full", l->name);
            return -1;
        }
        memcpy(c, f, len);
        l->queue[l->queued] = c;
        l->queue_n[l->queued++] = len;
        return flush(l);
    }
    return wire(l, f, len);
}

static int csm_send(struct link* l, unsigned id, const unsigned char* params, unsigned n)
{
    unsigned char* m = l->msg;
    unsigned off = 0;
    const unsigned chunk = l->peer_maxlen > 10 ? l->peer_maxlen - 10 : 1000;
    if (n + 6 > sizeof(l->msg))
        return -1;
    m[0] = 0x40;
    m[1] = 0x40;
    put16(m + 2, n + 6);
    put16(m + 4, id);
    memcpy(m + 6, params, n);
    if (id != 0xfffb)   /* the car's position: once a second and more (the first of each kind is logged) */
        say("%s: -> %04x (%u bytes)", l->name, id, n + 6);
    while (off < n + 6) {
        const unsigned k = n + 6 - off < chunk ? n + 6 - off : chunk;
        l->sent_seq = (l->sent_seq + 1) & 0xff;
        if (link_packet(l, 0x40, l->sent_seq, CONTROL, m + off, k))
            return -1;
        off += k;
    }
    return 0;
}

/* ---- parameters ---- */

static unsigned prm(unsigned char* b, unsigned at, unsigned id, const void* data, unsigned n)
{
    put16(b + at, n + 4);
    put16(b + at + 2, id);
    if (n)
        memcpy(b + at + 4, data, n);
    return at + 4 + n;
}

static unsigned prm_str(unsigned char* b, unsigned at, unsigned id, const char* s)
{
    return prm(b, at, id, s, (unsigned)strlen(s) + 1);
}

static unsigned prm_u8(unsigned char* b, unsigned at, unsigned id, unsigned v)
{
    const unsigned char x = (unsigned char)v;
    return prm(b, at, id, &x, 1);
}

static unsigned prm_u16(unsigned char* b, unsigned at, unsigned id, unsigned v)
{
    unsigned char x[2];
    put16(x, v);
    return prm(b, at, id, x, 2);
}

static unsigned prm_u32(unsigned char* b, unsigned at, unsigned id, unsigned v)
{
    unsigned char x[4];
    put32(x, v);
    return prm(b, at, id, x, 4);
}

static unsigned prm_u16s(unsigned char* b, unsigned at, unsigned id, const unsigned short* v, unsigned count)
{
    unsigned char x[128];
    unsigned i;
    for (i = 0; i < count; ++i)
        put16(x + 2 * i, v[i]);
    return prm(b, at, id, x, 2 * count);
}

static const unsigned char* prm_find(const unsigned char* p, unsigned n, unsigned id, unsigned* len)
{
    unsigned at = 0;
    while (at + 4 <= n) {
        const unsigned l = get16(p + at), i = get16(p + at + 2);
        if (l < 4 || at + l > n)
            return 0;
        if (i == id) {
            *len = l - 4;
            return p + at + 4;
        }
        at += l;
    }
    return 0;
}

/* The one link of a session that offers the car's position. iOS binds an accessory's location to the first iAP2 link that
 * names it and keeps it there after that link closed: offered over Bluetooth and then over Wi-Fi, every fffb on Wi-Fi was
 * refused ("did not set location endpointUUID ... already set", DiPlay PR #157, an iPhone's accessoryd log). So only the
 * link that stays: wired the only one; local wireless the AirPlay tunnel, as the car's Bluetooth goes off on
 * disableBluetooth; with the bridge board Bluetooth, where the iPhone kept iAP2 in every session so far. */
static int location_link(const struct link* l)
{
    return l->mode == IAP2_WIRED || (l->mode == IAP2_TUNNEL) == (g_opt.wireless_local != 0);
}

/* IdentificationInformation (1D01) as the probe's (accepted on the car): identity strings, the messages we send and
 * take, power, an external accessory protocol, English, the USB host transport (the NCM control interface) and a
 * media playback HID remote. Wireless (xcertplay's wireless identification): no PowerSourceUpdate but the Wi-Fi
 * configuration (5703) sent, the wireless messages (4e0d, 4e0e, 5702) taken, no power, the Bluetooth transport
 * (the board's address) and the wireless CarPlay transport (the access point's name) */
static int send_identification(struct link* l)
{
    static const unsigned short sent[] = {0x5000, 0x5002, 0x5200, 0x5203, 0xae00, 0xae02, 0x4157, 0x4159,
                                          0x4154, 0x4156, 0xae03, 0x4301, 0x6800, 0x6802, 0x6803};
    static const unsigned short sent_wireless[] = {0x5000, 0x5002, 0x5200, 0x5203, 0xae00, 0xae02, 0x4157, 0x4159,
                                                   0x4154, 0x4156, 0x4301, 0x6800, 0x6802, 0x6803, 0x5703};
    /* 5204 = lanes; accepted with the display's lane limits by iOS 27 on the F07, 2026-11-25 (JayJay3071).
     * Keep the 3 wireless-only messages (4e0d, 4e0e, 5702) at the end for the "!wl" slice below. */
    static const unsigned short taken[] = {0xea00, 0xea01, 0x5001, 0x5201, 0x5202, 0x5204, 0xae01, 0x4158, 0x4155,
                                           0x4300, 0x6801, 0x4e0d, 0x4e0e, 0x5702};
    const struct iap2_carplay* cp = l->cp;
    const int wl = cp->wireless || cp->wireless_offer;   /* the wireless messages and the access point */
    unsigned char b[2048], g[256];
    unsigned at = 0, gn;
    l->loc_offer = location_enabled() && location_link(l) && l->loc_less < 2 ? LOC_GGA | LOC_RMC | (l->loc_less ? 0 : location_offers()) : 0;
    at = prm_str(b, at, 0, CAR_NAME);
    at = prm_str(b, at, 1, "NBT");
    at = prm_str(b, at, 2, "BMW");
    at = prm_str(b, at, 3, "nbt-android-auto");
    at = prm_str(b, at, 4, "1.0");
    at = prm_str(b, at, 5, "1.0");
    {
        unsigned short s[40], t[40];
        unsigned sn = 0, tn = 0, i;
        /* wired with wireless offered: the wired messages (PowerSourceUpdate too) and 5703 */
        const unsigned short* base = cp->wireless ? sent_wireless : sent;
        const unsigned bn = cp->wireless ? sizeof(sent_wireless) / sizeof(sent_wireless[0])
                                         : sizeof(sent) / sizeof(sent[0]);
        for (i = 0; i < bn; ++i)
            s[sn++] = base[i];
        if (cp->wireless_offer)
            s[sn++] = 0x5703;
        for (i = 0; i < sizeof(taken) / sizeof(taken[0]) - (wl ? 0 : 3); ++i)
            t[tn++] = taken[i];
        if (!l->basic) {
            for (i = 0; i < sizeof(PHONE_SENT) / sizeof(PHONE_SENT[0]); ++i)
                s[sn++] = PHONE_SENT[i];
            t[tn++] = PHONE_TAKEN;
        }
        if (l->q.on)
            s[sn++] = 0x5003;   /* SetNowPlayingInformation: play a song of the queue */
        if (l->loc_offer) {
            s[sn++] = 0xfffb;   /* LocationInformation */
            t[tn++] = 0xfffa;   /* Start / StopLocationInformation */
            t[tn++] = 0xfffc;
        }
        at = prm_u16s(b, at, 6, s, sn);
        at = prm_u16s(b, at, 7, t, tn);
    }
    at = prm_u8(b, at, 8, cp->wireless ? 0 : 2);
    at = prm_u16(b, at, 9, 20);
    gn = prm_u8(g, 0, 0, 1);
    gn = prm_str(g, gn, 1, "com.nbtaa.carplay");
    gn = prm_u8(g, gn, 2, 0);
    at = prm(b, at, 10, g, gn);
    at = prm_str(b, at, 12, "en");
    at = prm_str(b, at, 13, "en");
    if (!cp->wireless) {
        gn = prm_u16(g, 0, 0, 0);
        gn = prm_str(g, gn, 1, "USBHostTransport");
        gn = prm(g, gn, 2, 0, 0);
        gn = prm_u8(g, gn, 3, cp->ncm_interface);
        gn = prm(g, gn, 4, 0, 0);
        at = prm(b, at, 16, g, gn);
        if (cp->wireless_offer && cp->bt_known) {   /* the car's own Bluetooth, as a wireless car names its own */
            gn = prm_u16(g, 0, 0, 3);
            gn = prm_str(g, gn, 1, "blue");
            gn = prm(g, gn, 2, 0, 0);
            gn = prm(g, gn, 3, cp->bt_mac, 6);
            gn = prm_str(g, gn, 4, "blue");
            gn = prm(g, gn, 5, 0, 0);
            at = prm(b, at, 17, g, gn);
        }
    } else {
        gn = prm_u16(g, 0, 0, 0);
        gn = prm_str(g, gn, 1, "blue");
        gn = prm(g, gn, 2, 0, 0);
        gn = prm(g, gn, 3, cp->bt_mac, 6);
        gn = prm_str(g, gn, 4, "blue");
        gn = prm(g, gn, 5, 0, 0);
        at = prm(b, at, 17, g, gn);
    }
    gn = prm_u16(g, 0, 0, 0);
    gn = prm_str(g, gn, 1, "Media Playback Remote");
    gn = prm_u8(g, gn, 2, 1);
    at = prm(b, at, 18, g, gn);
    /* The car's position (Features "Use the car's GPS in CarPlay / Android Auto"): GGA 17, RMC 18, the speed PASCD 20 and
     * the yaw rate PAGCD 21 only when the car gives them now; 16 + the component id of the iPhone's 0xFFFA */
    if (l->loc_offer) {
        gn = prm_u16(g, 0, 0, 0);
        gn = prm_str(g, gn, 1, CAR_NAME);
        gn = prm(g, gn, 17, 0, 0);
        gn = prm(g, gn, 18, 0, 0);
        if (l->loc_offer & LOC_PASCD)
            gn = prm(g, gn, 20, 0, 0);
        if (l->loc_offer & LOC_PAGCD)
            gn = prm(g, gn, 21, 0, 0);
        at = prm(b, at, 22, g, gn);
        say("%s: location: offered to the iPhone: GGA RMC%s%s", l->name, l->loc_offer & LOC_PASCD ? " PASCD" : "",
            l->loc_offer & LOC_PAGCD ? " PAGCD" : "");
    }
    /* A route guidance display (iOS 27.0.1, F07, 2026-11-24): without one in the identification the iPhone accepts
     * 5200 but never sends 5201 / 5202. Group 30: 0 identifier, 1 name, 2..5 the longest road / destination /
     * road-after / description text, 6 how many manoeuvres it keeps. */
    gn = prm_u16(g, 0, 0, ROUTE_GUIDANCE_ID(cp));
    gn = prm_str(g, gn, 1, "Instrument Cluster");
    gn = prm_u16(g, gn, 2, 64);
    gn = prm_u16(g, gn, 3, 64);
    gn = prm_u16(g, gn, 4, 64);
    gn = prm_u16(g, gn, 5, 64);
    gn = prm_u16(g, gn, 6, 8);
    gn = prm_u16(g, gn, 7, 64);   /* lane guidance: description length, storage */
    gn = prm_u16(g, gn, 8, 8);
    at = prm(b, at, 30, g, gn);
    /* The car's own Bluetooth is not named here (user 2026-12-01): the iPhone keeps it as a device of its own, apart
     * from the CarPlay car (the 2026-11-27 car-bt component and "Replace Bluetooth address" helped nothing) */
    if (wl) {
        gn = prm_u16(g, 0, 0, 1);
        gn = prm_str(g, gn, 1, cp->ssid);
        gn = prm(g, gn, 2, 0, 0);
        gn = prm_u16(g, gn, 3, 1);
        gn = prm(g, gn, 4, 0, 0);
        gn = prm(g, gn, 5, 0, 0);
        at = prm(b, at, 24, g, gn);
    }
    return csm_send(l, 0x1d01, b, at);
}

static const unsigned char MEDIA_REMOTE[] = {0x05, 0x0c, 0x09, 0x01, 0xa1, 0x01, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01,
                                             0x95, 0x04, 0x09, 0xb0, 0x09, 0xb1, 0x09, 0xb5, 0x09, 0xb6, 0x81, 0x02,
                                             0x75, 0x04, 0x95, 0x01, 0x81, 0x03, 0xc0};

/* StartListUpdates (4170), with the parameter numbers two Audi CarPlay projects use and got the iPhone's lists with,
 * Bluetooth off (luka-dev's mib2q-carplay-rgi tel_hook.c and ProManiFest2122's mhi2-k3346-carplay-vc k3346_tel.c, both
 * GPL-3.0; the numbers only, this code is ours): 1 the recent calls' properties (0..9: index, number, name, label,
 * address book id, service, type, time, duration, occurrences), 3 at most 25 (iOS gives 12 in CarPlay), 4 combine
 * (1), 6 the favourites' properties (0..5), 8 at most 0 (iOS's own limit). Car 2026-12-03: the numbering remembered
 * from Apple's specification before (properties 0 / 3) got no answer at all. Once more 10 s after the start (iap2_run)
 * unless a ListUpdate came. */
static void start_lists(struct link* l)
{
    unsigned char b[160], g[64];
    unsigned at, gn, i;
    for (gn = 0, i = 0; i <= 9; ++i)
        gn = prm(g, gn, i, 0, 0);
    at = prm(b, 0, 1, g, gn);
    at = prm_u16(b, at, 3, 25);
    at = prm_u8(b, at, 4, 1);
    for (gn = 0, i = 0; i <= 5; ++i)
        gn = prm(g, gn, i, 0, 0);
    at = prm(b, at, 6, g, gn);
    at = prm_u16(b, at, 8, 0);
    csm_send(l, 0x4170, b, at);
}

/* StartRouteGuidanceUpdate for the display named in the identification, logged (wireless 2026-12-18: none of Apple
 * Maps' guidance came, and a non-guiding 5201 was not logged at all); again 15 s later while no 5201 / 5202 came on
 * this link (main loop), then Stop and Start, up to 3 times. In wireless the Bluetooth link asked first and ended at
 * the handover: should the iPhone keep the request with that link, the tunnel's own asks again. */
static void route_guidance_ask(struct link* l)
{
    unsigned char b[16];
    unsigned at = 0;
    if (l->rg_tries) {
        at = prm_u16(b, 0, 0, ROUTE_GUIDANCE_ID(l->cp));
        csm_send(l, 0x5203, b, at);
    }
    at = prm_u16(b, 0, 0, ROUTE_GUIDANCE_ID(l->cp));
    csm_send(l, 0x5200, b, at);
    say("%s: route guidance asked for (display %u)%s", l->name, ROUTE_GUIDANCE_ID(l->cp),
        l->rg_tries ? ", after a stop: none came yet" : "");
    l->rg_at = ms_now() + (l->rg_tries ? 30000 : 15000);
}

static void now_playing_ask(struct link* l, int queue);
static void queue_due(struct link* l);

/* after authentication: power (wired), subscriptions, the HID media remote (as xcertplay's control clients) */
static void start_control(struct link* l)
{
    unsigned char b[512];
    unsigned at;
    if (!l->cp->wireless) {
        /* 1000 mA for the iPhone; 500 with carplay.500ma (Advanced: "Charge iPhone with 500 mA"): on some cars the
         * iPhone left USB 25 to 142 ms after the 1000 mA offer and came back at full speed, every connection (JayJay
         * #157, #162, discussion 62); offered 500 mA it stayed (cFyt's F10, JayJay #35, 2026-12-14). Only what the
         * iPhone is told it may draw: the port itself is not limited. Logged as JayJay3071's build logs it */
        const unsigned ma = access("/var/opt/hmi/data/rw/NbtAndroidAutoRT/carplay.500ma", F_OK) == 0 ? 500 : 1000;
        say("%s: power: the iPhone may draw %u mA", l->name, ma);
        at = prm_u16(b, 0, 0, ma);
        at = prm_u8(b, at, 1, 1);      /* charging */
        csm_send(l, 0xae03, b, at);
    }
    now_playing_ask(l, 0);
    route_guidance_ask(l);
    at = prm(b, 0, 4, 0, 0);
    at = prm(b, at, 5, 0, 0);
    at = prm(b, at, 6, 0, 0);
    csm_send(l, 0xae00, b, at);
    at = prm(b, 0, 0, 0, 0);
    at = prm(b, at, 4, 0, 0);
    at = prm(b, at, 5, 0, 0);
    csm_send(l, 0x4157, b, at);
    at = prm(b, 0, 0, 0, 0);
    at = prm(b, at, 1, 0, 0);
    at = prm(b, at, 2, 0, 0);
    at = prm(b, at, 3, 0, 0);
    at = prm(b, at, 4, 0, 0);
    at = prm(b, at, 11, 0, 0);
    csm_send(l, 0x4154, b, at);
    if (!l->basic) {
        start_lists(l);
        l->lists_at = ms_now() + 10000;
    }
    at = prm_u16(b, 0, 0, 0);
    at = prm_u16(b, at, 1, 2);
    at = prm_u16(b, at, 2, 1);
    at = prm(b, at, 4, MEDIA_REMOTE, sizeof(MEDIA_REMOTE));
    csm_send(l, 0x6800, b, at);
    l->started = 1;
}

/* StartNowPlayingUpdates; with queue the same once more and the play queue with it (cp_queue.h): a new request takes
 * the place of the one before. Without the artwork then: nobody here takes that file, and it would come beside the
 * queue's. 17 without 15: with 15 (the transfer's number) the iPhone sends the songs' ids alone, without it the songs
 * with their titles (car, iOS 27.2.1). */
static void now_playing_ask(struct link* l, int queue)
{
    unsigned char b[512], g[128];
    unsigned at, gn;
    gn = prm(g, 0, 1, 0, 0);       /* NowPlaying: title, duration, album, artist, artwork id */
    gn = prm(g, gn, 4, 0, 0);
    gn = prm(g, gn, 6, 0, 0);
    gn = prm(g, gn, 12, 0, 0);
    if (!queue)
        gn = prm(g, gn, 26, 0, 0);
    at = prm(b, 0, 0, g, gn);
    gn = prm(g, 0, 0, 0, 0);       /* playback: status, elapsed, queue index, queue count, app name */
    gn = prm(g, gn, 1, 0, 0);
    gn = prm(g, gn, 2, 0, 0);
    gn = prm(g, gn, 3, 0, 0);
    gn = prm(g, gn, 7, 0, 0);
    if (queue) {
        gn = prm(g, gn, 6, 0, 0);    /* repeat, and the app's bundle id (queue_nudge) */
        gn = prm(g, gn, 16, 0, 0);
        gn = prm(g, gn, 14, 0, 0);
        gn = prm_u32(g, gn, 17, l->q.rows);
    }
    at = prm(b, at, 1, g, gn);
    if (queue) {
        gn = prm(g, 0, 0, 0, 0);   /* each song: persistent id, title, artist */
        gn = prm(g, gn, 1, 0, 0);
        gn = prm(g, gn, 12, 0, 0);
        at = prm(b, at, 2, g, gn);
    }
    if (queue) {   /* the iPhone starts at the queue's first song again (car 2026-12-28) */
        l->q.centre = ~0u;
        l->q.centre_at = 0;
        l->q.early = 0;
        l->q.quiet = 0;
        queue_due(l);
    }
    l->np_asked_at = ms_now();
    csm_send(l, 0x5000, b, at);
}

/* AccessoryWiFiConfigurationInformation (5703): SSID, passphrase, security, channel (no BSSID) */
static void wifi_configuration(struct link* l)
{
    const struct iap2_carplay* cp = l->cp;
    unsigned char b[256];
    unsigned at = prm_str(b, 0, 1, cp->ssid);
    at = prm_str(b, at, 2, cp->passphrase);
    at = prm_u8(b, at, 3, cp->security);
    at = prm_u8(b, at, 4, cp->channel);
    say("%s: Wi-Fi \"%s\", channel %u, security %u", l->name, cp->ssid, cp->channel, cp->security);
    csm_send(l, 0x5703, b, at);
}

static void carplay_start(struct link* l)
{
    unsigned char b[512], g[256];
    unsigned at, gn;
    const struct iap2_carplay* cp = l->cp;
    if (cp->wireless) {
        gn = prm_str(g, 0, 0, cp->ssid);
        gn = prm_str(g, gn, 1, cp->passphrase);
        gn = prm_u8(g, gn, 2, cp->channel);
        gn = prm_str(g, gn, 3, cp->address);
        gn = prm_u8(g, gn, 4, cp->security);
        at = prm(b, 0, 1, g, gn);
    } else {
        gn = prm_str(g, 0, 0, cp->address);
        at = prm(b, 0, 0, g, gn);
    }
    at = prm_u32(b, at, 2, cp->port);
    at = prm_str(b, at, 3, cp->mac);
    at = prm_str(b, at, 4, cp->public_key);
    at = prm_str(b, at, 5, cp->source_version);
    say("%s: CarPlayStartSession: [%s]:%u, %s%s", l->name, cp->address, cp->port, cp->mac,
        cp->wireless ? ", over Wi-Fi" : "");
    csm_send(l, 0x4301, b, at);
    {
        const long long now = ms_now();
        if (!l->carplay_first_at)
            l->carplay_first_at = now;
        l->carplay_last_at = now;
    }
    l->carplay_sent++;
    cp_reached(STOP_IAP2);
    cp_step(STEP_WIFI, cp->wireless ? "Wireless: iPhone joining the Wi-Fi" : "CarPlay: waiting for the iPhone to connect");
}

/* Car 2026-12-17, 4 of 4 sessions: an iPhone that joined our Wi-Fi only after CarPlayStartSession never opened port 7000, also
 * not when it was sent again in the same iAP2 session; one that was on the Wi-Fi already connected. So: 2 s after it is heard
 * there, and without that after 15 s all the same. One with its address from before it asked (it stayed on our Wi-Fi after
 * the session before) at once when heard (car 2026-12-18, f10test33: 2.1 s of each restart spent here) */
int iap2_bt_start_now(long long now, long long held_at, long long heard_at, long long lease_at)
{
    return held_at && ((heard_at && (now - heard_at >= 2000 || (lease_at && lease_at < held_at))) || now - held_at >= 15000);
}

int iap2_bt_start_retry(long long now, long long first_sent, long long last_sent, long long lease_ms, int sent_count,
                        int airplay_up)
{
    if (sent_count <= 0 || airplay_up)
        return 0;
    if (now - first_sent >= 45000)
        return -1;
    if (sent_count < 4 && lease_ms > last_sent && now - lease_ms >= 3000)
        return 1;
    if (sent_count < 4 && now - last_sent >= 10000)
        return 1;
    return 0;
}

/* Whose iPhone (owner 2026-12-21: Settings > Connections > Wireless, a tick per phone of the car's; the same day,
 * before it: a friend's phone on the car's Bluetooth first, ours on our Wi-Fi, CarPlay on neither). /dev/IAP1 is the
 * iAP channel of whichever iPhone has the car's Bluetooth audio, and that one got our Wi-Fi (an iPhone joins on 5703
 * at once: car 2026-12-18, 0.9 s later) and CarPlayStartSession, while our access point has one station (wifi_ap.c:
 * another one gets on only while that one has no session). Its 4e0e names its Bluetooth address (parameter 0, 6 bytes or
 * text; car 2026-12-21: 57 bytes on the Bluetooth link, 0.3 s after its 5702, and in the tunnel; what is in them the log says
 * from now on). A phone that is not ticked (bt/<addr>.on, nbt_devices.h) gets nothing of our own Wi-Fi:
 *   - on the car's Bluetooth: no Wi-Fi (5703) and no CarPlayStartSession for as long as the link lasts, while
 *     BT_WAIT_FLAG has nbt_knob ask the car for the last CarPlay phone (if that one is ticked: its audio takes the iAP
 *     channel off this phone and ends this link). Ticked meanwhile (looked at once a second): it goes on;
 *   - over the cable ("set up over the cable", the offer of our network): no offer, the wired session goes on;
 *   - in the tunnel (it came over Wi-Fi by itself: it knew the network from before): the session ends.
 * Until its 4e0e the Wi-Fi waits, 2 s at most; without one, or with no address in it, the phone cannot be told apart
 * and gets what it got before (logged: "not told apart"). The bridge board's sessions are not looked at. */
#ifndef BT_TICK_DIR
#define BT_TICK_DIR NBT_BT_DIR
#endif
int iap2_bt_addr(const unsigned char* v, unsigned n, unsigned char a[6])
{
    char t[19];
    if (n == 6) {
        memcpy(a, v, 6);
        return 0;
    }
    if (n > 18)
        return -1;
    memcpy(t, v, n);
    t[n] = 0;
    return hex12(t, a) ? -1 : 0;
}

/* the links our own Wi-Fi goes over: the car's Bluetooth and the tunnel of the local wireless mode, the cable's offer */
static int wifi_gated(const struct link* l)
{
    return l->mode == IAP2_WIRED ? l->cp->wireless_offer : g_opt.wireless_local;
}

static int bt_ticked(const unsigned char a[6])
{
    char hex[13];
    nbt_bt_hex6(a, hex);
    return nbt_bt_on(BT_TICK_DIR, hex);
}

/* 4e0e on such a link: whose iPhone (see above); 1 = one that is not ticked, refused */
static int bt_phone(struct link* l, const unsigned char* p, unsigned n)
{
    unsigned len[2] = {0, 0}, id;
    int k = -1;
    for (id = 0; id < 2 && k < 0; ++id) {
        const unsigned char* v = prm_find(p, n, id, &len[id]);
        if (v)
            k = iap2_bt_addr(v, len[id], l->bt);
    }
    l->peer = 1;
    if (k < 0) {
        say("%s: no Bluetooth address in its 4e0e (parameters 0 / 1: %u / %u bytes): not told apart, taken as ticked",
            l->name, len[0], len[1]);
        return 0;
    }
    l->refused = !bt_ticked(l->bt);
    say("%s: the iPhone's Bluetooth %02x:%02x:%02x:%02x:%02x:%02x (4e0e parameter %u, %u bytes): %s", l->name, l->bt[0],
        l->bt[1], l->bt[2], l->bt[3], l->bt[4], l->bt[5], id - 1, len[id - 1],
        !l->refused                 ? "ticked for wireless"
        : l->mode == IAP2_BLUETOOTH ? "not ticked for wireless (Settings > Connections > Wireless): no Wi-Fi and no CarPlay for it"
        : l->mode == IAP2_TUNNEL    ? "not ticked for wireless (Settings > Connections > Wireless): its session ends"
                                    : "not ticked for wireless: our Wi-Fi is not offered to it");
    if (!l->refused) {
        l->peer = 2;
        return 0;
    }
    l->refused_at = ms_now();
    if (l->mode == IAP2_BLUETOOTH)
        flag_set(BT_WAIT_FLAG, 0);
    else if (l->mode == IAP2_TUNNEL) {
        wifi_link_session(0);
        g_stop = 1;
    }
    return 1;
}

/* NowPlayingUpdate: the media item (0: title 1, ...) and the playback (1: status 0, elapsed ms 1, queue index 2).
 * A new track (another title or queue index, or an elapsed time near 0) ends the quiet after next / previous */
/* ---- for the cluster (nbt_knob's lists, 2026-12-03) ----
 * RAM files, each written whole (name.tmp + rename), one line each:
 *   /fs/ram3/nbt-cp-nowplaying   title, artist, "queue index (0-based) queue count"
 *   /fs/ram3/nbt-cp-call         "status direction" (as CallStateUpdate), number, name
 *   /fs/ram3/nbt-cp-signal       the signal strength (CommunicationsUpdate, 0..5)
 *   /fs/ram3/nbt-cp-recents      one line per call: type (i incoming, o outgoing, m missed, ? not known) TAB number
 *                                TAB name; /fs/ram3/nbt-cp-favourites: "f" TAB number TAB name
 * Texts: tabs and line breaks become spaces. */
static void text_of(char* out, unsigned size, const unsigned char* v, unsigned n)
{
    unsigned i, k = 0;
    for (i = 0; v && i < n && v[i] && k + 1 < size; ++i)
        out[k++] = v[i] == '\t' || v[i] == '\n' || v[i] == '\r' ? ' ' : (char)v[i];
    out[k] = 0;
}

static void cluster_write(const char* path, const char* text)
{
    file_write(path, text, (unsigned)strlen(text));
    chmod(path, 0644);
}

static struct {
    char title[128], artist[128];
    unsigned index, count;
    int listed;           /* the queue's list came: only then nbt_knob gets the place, to show it beside the title */
    long long place_at;   /* index or count came last then */
    int state, repeat;    /* playback state and repeat setting (0 off, 1 the song, 2 all; -1 not known) */
    unsigned repeats;     /* ... which changed so often */
    char app[64];         /* the app's bundle id */
    int elsewhere;        /* another title since, with neither: the place may be another app's queue */
    char written[300];
} g_np = {"", "", ~0u, 0, 0, 0, -1, -1, 0, "", 0, ""};

static void now_playing_file(void)
{
    char b[300];
    snprintf(b, sizeof(b), "%s\n%s\n%d %u\n", g_np.title, g_np.artist,
             g_np.index == ~0u || g_np.elsewhere || !g_np.listed ? -1 : (int)g_np.index, g_np.count);
    if (!strcmp(b, g_np.written))
        return;
    strcpy(g_np.written, b);
    cluster_write("/fs/ram3/nbt-cp-nowplaying", b);
}

static void now_playing(struct link* l, const unsigned char* p, unsigned n)
{
    static char title[128];
    static unsigned index = ~0u;
    unsigned len, l2, ln;
    const unsigned char* g = prm_find(p, n, 1, &len);
    const unsigned char* item = prm_find(p, n, 0, &ln);
    const unsigned char *st, *v;
    char was[sizeof(g_np.title)];
    int track = 0;
    /* the iPhone answers a request with everything empty and "stopped" first, then with what is so (2 ms later, car
     * 2026-12-28): taken at its word, the music buffered here was thrown away and the cluster's title blinked */
    if (ms_now() - l->np_asked_at < 1000 && g && (st = prm_find(g, len, 0, &l2)) != 0 && l2 && !st[0] && item &&
        (v = prm_find(item, ln, 1, &l2)) != 0 && (!l2 || !v[0])) {
        l->np_empty_at = ms_now();
        return;
    }
    l->np_empty_at = 0;
    strcpy(was, g_np.title);
    if (item && (v = prm_find(item, ln, 1, &l2)) != 0 && l2 && strncmp(title, (const char*)v, sizeof(title) - 1)) {
        snprintf(title, sizeof(title), "%.*s", (int)l2, (const char*)v);
        track = 1;
    }
    if (item && (v = prm_find(item, ln, 1, &l2)) != 0)
        text_of(g_np.title, sizeof(g_np.title), v, l2);
    if (item && (v = prm_find(item, ln, 12, &l2)) != 0)
        text_of(g_np.artist, sizeof(g_np.artist), v, l2);
    if (g && (v = prm_find(g, len, 3, &l2)) != 0 && l2 == 4)
        g_np.count = get32(v);
    if (g && (v = prm_find(g, len, 2, &l2)) != 0 && l2 == 4)
        g_np.index = get32(v);
    if (g && (v = prm_find(g, len, 0, &l2)) != 0 && l2)
        g_np.state = v[0];
    if (g && (v = prm_find(g, len, 6, &l2)) != 0 && l2 == 1) {
        g_np.repeats += g_np.repeat != v[0];
        g_np.repeat = v[0];
    }
    if (g && (v = prm_find(g, len, 16, &l2)) != 0)
        text_of(g_np.app, sizeof(g_np.app), v, l2);
    /* the iPhone names only what changed. The next song of a queue comes with its index (in the same update, or in one
     * just before or after); another title without one is not known to be at the old place */
    if (g && ((prm_find(g, len, 2, &l2) && l2 == 4) || (prm_find(g, len, 3, &l2) && l2 == 4))) {
        g_np.place_at = ms_now();
        g_np.elsewhere = 0;
    } else if (strcmp(was, g_np.title) && ms_now() - g_np.place_at > 3000)
        g_np.elsewhere = 1;
    now_playing_file();
    if (g && (v = prm_find(g, len, 2, &l2)) != 0 && l2 == 4 && get32(v) != index) {
        index = get32(v);
        track = 1;
    }
    if (g && (v = prm_find(g, len, 1, &l2)) != 0 && l2 == 4 && get32(v) < 1500)
        track = 1;
    if (track)
        audio_track_changed();
    if (!g || !(st = prm_find(g, len, 0, &l2)) || l2 < 1)
        return;
    say("%s: playback state %u", l->name, st[0]);
    /* each link's first is 0, some ms before the real one, also while music plays (every log): taken as a pause it cut
     * 0.3-0.7 s out of the music just after the start */
    if (!l->np_seen++ && !st[0])
        return;
    audio_set_playing(st[0] == 1);
    flag_set("/fs/ram3/nbt-aa-media", st[0] == 1 ? "2\n" : "3\n");
}

/* ---- the play queue (cp_queue.h) ---- */
/* the iPhone is making a list from now on: nothing is asked again before it can be there */
static void queue_due(struct link* l)
{
    const unsigned songs = g_np.count && g_np.count < l->q.rows ? g_np.count : l->q.rows;
    l->q.due = ms_now() + QUEUE_SLACK_MS + (long long)songs * QUEUE_SONG_MS;
}

static void queue_hide(struct link* l, const char* why)
{
    if (!l->q.head[0])
        return;
    say("%s: queue: no song list for the cluster now (%s)", l->name, why);
    l->q.head[0] = 0;
    l->q.held = 0;
    flag_clear(QUEUE_FILE);
    flag_clear(QUEUE_WAIT);
}

/* the list in the cluster may not be the queue's: it stays, but nothing is chosen from it until that is certain */
static void queue_hold(struct link* l, const char* why)
{
    if (!l->q.head[0] || l->q.held)
        return;
    say("%s: queue: the list stays, no choice from it for now (%s)", l->name, why);
    l->q.held = 1;
    l->q.again = 0;
    l->q.held_at = ms_now();
    flag_set(QUEUE_WAIT, 0);
}

/* ... the list is not the queue's any more: held until the new one */
static void queue_outdated(struct link* l, const char* why)
{
    l->q.old = 1;
    queue_hold(l, why);
}

/* no list, until the iPhone sends the next */
static void queue_drop(struct link* l, const char* why)
{
    free(l->q.d);
    l->q.d = 0;
    l->q.old = 0;
    queue_hide(l, why);
}

struct queue_text {
    char* b;
    unsigned n, size, first, rows, song;   /* song: the one whose title is wanted */
    char title[128];                       /* ... as now_playing keeps one */
};

static void queue_row(void* ctx, unsigned k, const unsigned char* title, unsigned n)
{
    struct queue_text* t = (struct queue_text*)ctx;
    char s[128];
    if (k == t->song)
        text_of(t->title, sizeof(t->title), title, n);
    if (k - t->first >= t->rows)   /* unsigned: before the first too */
        return;
    text_of(s, sizeof(s), title, n);
    q_cut(s, QUEUE_TITLE);
    t->n += (unsigned)snprintf(t->b + t->n, t->size - t->n, "%s\n", s);
}

/* QUEUE_FILE for nbt_knob: "list number, index of the first song here (0-based), songs in the queue, songs here", then
 * one title per line. A song is chosen from it only while the list has the song that plays at the place where it plays,
 * the queue is as long as it was when the list came, and no newer list is announced: otherwise it could name another
 * song than a choice in it plays. While that is not so it stays, with QUEUE_WAIT. */
static void queue_show(struct link* l)
{
    const unsigned end = l->q.list.start + l->q.list.songs, total = g_np.count > end ? g_np.count : end;
    struct queue_text t;
    struct q_list again;
    char head[48];
    if (!l->q.d || l->q.old)
        return;
    /* a song put in or taken out: the title playing and its index can stay, the songs after it are others. Also one
     * added at the end: the iPhone names the length alone, not where */
    if (l->q.count && g_np.count != l->q.count) {
        queue_outdated(l, "the queue's length changed");
        return;
    }
    l->q.count = g_np.count;
    memset(&t, 0, sizeof(t));
    t.song = g_np.index - l->q.list.start;   /* not in the list (before it too: unsigned): no title is found for it */
    t.first = q_first(l->q.list.songs, t.song);
    t.rows = l->q.list.songs < Q_ROWS ? l->q.list.songs : Q_ROWS;
    snprintf(head, sizeof(head), "%u %u %u %u", l->q.rev, l->q.list.start + t.first, total, t.rows);
    t.b = l->q.text;
    t.size = sizeof(l->q.text);
    t.n = (unsigned)snprintf(t.b, t.size, "%s\n", head);
    q_list_read(l->q.d, l->q.n, &again, queue_row, &t);
    if (!t.title[0] || strcmp(t.title, g_np.title)) {
        queue_hold(l, "the song playing is not the one the list has there");
        return;
    }
    g_np.listed = 1;   /* the list has this title at this place, so the place beside the title is right */
    g_np.elsewhere = 0;
    now_playing_file();
    if (!strcmp(head, l->q.head) && !l->q.held)
        return;
    strcpy(l->q.head, head);
    cluster_write(QUEUE_FILE, t.b);
    l->q.shown_at = ms_now();
    l->q.tries = 0;
    l->q.retry_at = 0;
    if (l->q.held) {
        l->q.held = 0;
        flag_clear(QUEUE_WAIT);
    }
    say("%s: queue: list %u for the cluster: songs %u to %u of %u", l->name, l->q.rev,
        l->q.list.start + t.first + 1, l->q.list.start + t.first + t.rows, total);
}

/* the song playing is not in what the iPhone sent, or near its end: the part around it asked for, once a song */
static void queue_centre(struct link* l, const struct q_list* q)
{
    unsigned char b[16];
    unsigned from = g_np.index < q->songs / 2 ? 0 : g_np.index - q->songs / 2;
    if (g_np.count >= q->songs && from > g_np.count - q->songs)
        from = g_np.count - q->songs;
    if (from == q->start)   /* it is that part already: the iPhone would not answer (car 2026-12-29) */
        return;
    if (g_np.index == ~0u || g_np.index == l->q.centre || ms_now() - l->q.centre_at < 5000 ||
        !q_centre(q->start, q->songs, g_np.index, g_np.count))
        return;
    l->q.centre = g_np.index;
    l->q.centre_at = ms_now();
    queue_due(l);
    say("%s: queue: the part around song %u asked for", l->name, g_np.index + 1);
    csm_send(l, 0x5003, b, prm_u32(b, 0, 2, 0xffffffff));
}

/* a NowPlayingUpdate, after now_playing: the queue is asked for at the first one (so the request as before was taken) */
static void queue_playing(struct link* l, const unsigned char* p, unsigned n)
{
    unsigned len = 0, hn = 0;
    const unsigned char *g = prm_find(p, n, 1, &len), *has;
    if (!l->q.on)
        return;
    if (!l->q.asked) {
        l->q.asked = 1;
        l->q.asked_at = ms_now();
        l->q.rows = Q_FIRST;
        now_playing_ask(l, 1);
        return;
    }
    if (l->q.asked == 1)
        l->q.asked = 2;
    if (l->q.fill && l->np_empty_at)   /* the empty first answer to queue_fill: the queue is the same */
        return;
    has = g ? prm_find(g, len, 14, &hn) : 0;     /* there is a list */
    if (has) {
        l->q.asked = 3;
        l->q.quiet = 0;
        l->q.has = hn == 1 && has[0];
        l->q.none = hn == 1 && !has[0];
        if (l->q.none) {
            l->q.none_at = ms_now();
            l->q.none_count = g_np.count;
        }
    }
    /* another song or another length of the queue, and so maybe another app or playlist: tried anew */
    if (g_np.title[0] && (strcmp(l->q.song, g_np.title) || l->q.tried_count != g_np.count)) {
        l->q.tried_count = g_np.count;
        strcpy(l->q.song, g_np.title);
        l->q.tries = 0;
        l->q.retry_at = 0;
    }
    if (has && hn == 1 && !has[0]) {
        /* what plays has no list, or (accessoryd of iOS 27, first on every change of the queue) a new one is to come; a
         * list on its way by now is from before */
        const unsigned char* app = prm_find(g, len, 7, &hn);
        say("%s: queue: the iPhone names no list for what plays (app %.*s, %u songs)", l->name, app ? (int)hn : 1,
            app ? (const char*)app : "?", g_np.count);
        l->q.stale = l->q.f.on;
        l->q.fill = 0;
        if (!g_np.count) {
            g_np.listed = 0;
            now_playing_file();
            queue_drop(l, "the iPhone has none");
        } else {
            queue_outdated(l, "the iPhone's list changes, or it has none");
            queue_due(l);
        }
    }
    queue_show(l);
    if (l->q.fill || (!l->q.d && l->q.none && g_np.count)) {
        /* the iPhone starts a new list at the queue's first song: the part around the one playing at once. Should that be
         * too early for it, the list that comes brings the request again */
        const struct q_list from_first = {.songs = l->q.rows < g_np.count ? l->q.rows : g_np.count};
        if (l->q.early != g_np.index + 1) {
            l->q.early = g_np.index + 1;
            queue_centre(l, &from_first);
            l->q.centre = ~0u;
            l->q.centre_at = 0;
        }
    } else if (l->q.d)
        queue_centre(l, &l->q.list);
}

/* a datagram of the file transfer session. Only the queue's list is taken, and only once it was asked for */
static void queue_file_in(struct link* l, const unsigned char* p, unsigned n)
{
    struct q_file* f = &l->q.f;
    struct q_list q;
    unsigned char out[2];
    unsigned reply;
    const char* no;
    int what;
    if (!l->q.asked)
        return;
    what = q_file_in(f, p, n, ms_now(), &reply);
    if (reply) {
        out[0] = p[0];
        out[1] = (unsigned char)reply;
        l->sent_seq = (l->sent_seq + 1) & 0xff;
        link_packet(l, 0x40, l->sent_seq, FILES, out, 2);
    }
    if (what == Q_NEW) {   /* a new list: the old one is not the queue any more */
        l->q.stale = 0;
        if (!l->q.fill)
            queue_outdated(l, "a new one is coming");
    }
    if (what == Q_FAILED || reply == QF_CANCEL)
        say("%s: queue: the list's file is too big, broken off or not whole", l->name);
    if (what != Q_DONE)
        return;
    if (l->q.stale) {
        say("%s: queue: a list from before the change: left", l->name);
        return;
    }
    no = q_list_read(f->d, f->n, &q, 0, 0) ? "not understood" : !q.titles ? "no titles in it"
         : !q.start_known ? "no first song named" : 0;
    say("%s: queue: a list came: %u songs, %u with a title, the queue has %u%s%s", l->name, q.songs, q.titles, q.count,
        no ? "; no song list from it: " : "", no ? no : "");
    if (no) {   /* and the one before is not the queue's any more; asked again, the same would come */
        l->q.has = 0;
        queue_drop(l, no);
        return;
    }
    l->q.due = 0;
    l->q.early = 0;
    if (l->q.fill && l->q.d && !l->q.old && g_np.index - q.start >= q.songs) {   /* unsigned: before it too */
        free(f->d);
        f->d = 0;
        queue_centre(l, &q);   /* the short list stays in use */
        return;
    }
    /* accessoryd looks at its time (5 s) at every 128th song and leaves the rest without a title: the songs it has read are
     * there at once the next time, so the same is asked for again */
    if (l->q.fill && l->q.d && !l->q.old && q.titles < q.songs && l->q.gaps < QUEUE_TRIES) {
        ++l->q.gaps;
        free(f->d);
        f->d = 0;
        l->q.shown_at = ms_now();
        l->q.rows = l->q.list.songs;
        return;
    }
    l->q.gaps = 0;
    l->q.fill = 0;
    free(l->q.d);
    l->q.d = f->d;
    l->q.n = f->n;
    f->d = 0;
    l->q.list = q;
    l->q.count = g_np.count;
    l->q.old = 0;
    l->q.held_at = ms_now();
    /* from the clock: a choice from a list of before a restart, or of another link, never fits */
    l->q.rev = l->q.rev ? l->q.rev + 1 : (unsigned)ms_now() & 0xffffff;
    queue_show(l);
    queue_centre(l, &l->q.list);
}

/* The Music app writes the queue's length into what it tells the system when a song begins, and only if the queue is
 * loaded by then (MPCQueueController, iOS 27.2.1). For the first song of a new playlist or album it is not: "0 songs", so
 * accessoryd builds no list, and it stays like that till the next song. A change of the repeat setting makes the app
 * write it again, and the list comes by itself (car 2026-12-28, first songs of an album and a playlist). So repeat is
 * pressed over the media HID once round (off, all, the song, off): three times at once, whatever it was, so it is where
 * it was before anyone sees it move, and also when the link ends right after. The iPhone tells the new settings; should
 * a press be lost, it is pressed on till the setting is the one from before. In the Music app alone, twice a song at
 * most; what does not answer (a station) is left alone. */
static void queue_nudge(struct link* l, long long now)
{
    unsigned k;
    if (!l->q.nudge.on) {
        if (g_np.count || strcmp(l->q.nudge.song, g_np.title)) {   /* the same song from another list too */
            strcpy(l->q.nudge.song, g_np.title);
            l->q.nudge.rounds = 0;
            l->q.nudge.at = 0;
        }
        if (l->q.asked != 3 || !l->q.none || g_np.count || g_np.state != 1 || g_np.repeat < 0 || !g_np.title[0] ||
            strcmp(g_np.app, "com.apple.Music") || l->q.nudge.rounds >= 2)
            return;
        if (!l->q.nudge.at)
            l->q.nudge.at = now + NUDGE_MS;
        if (now < l->q.nudge.at)
            return;
        if (l->q.rows != Q_FIRST) {   /* a short list again for the new queue: it is there sooner */
            l->q.rows = Q_FIRST;
            now_playing_ask(l, 1);
        }
        ++l->q.nudge.rounds;
        l->q.nudge.on = 1;
        l->q.nudge.was = l->q.nudge.last = g_np.repeat;
        l->q.nudge.told = g_np.repeats;
        l->q.nudge.at = now;
        say("%s: queue: the Music app names no queue for this song: repeat pressed round, from %d", l->name, g_np.repeat);
        for (k = 0; k < REPEATS; ++k)
            input_media_key(7);
        l->q.nudge.presses = REPEATS;
        return;
    }
    /* the iPhone tells the three presses one by one or as one change: then only the queue's length is new (car
     * 2026-12-28) */
    if ((g_np.repeats != l->q.nudge.told || g_np.count) && g_np.repeat == l->q.nudge.was) {
        say("%s: queue: repeat is at %d again after %d presses, %u songs", l->name, g_np.repeat, l->q.nudge.presses,
            g_np.count);
        l->q.nudge.on = 0;
        l->q.nudge.at = now + QUEUE_BUILD_MS;   /* still none (a queue that loads slowly): once more then */
        /* "no list" comes with the length when the iPhone makes one now. When it does not, none comes until the next
         * request (car 2026-12-29: 5 starts and 2) */
        if (g_np.count && !l->q.none_count && !l->q.head[0] && !l->q.f.on)
            l->q.quiet = now + QUEUE_START_MS;
        return;
    }
    if (g_np.repeat != l->q.nudge.last) {   /* on its way */
        l->q.nudge.last = g_np.repeat;
        l->q.nudge.at = now;
    }
    if (now - l->q.nudge.at < NUDGE_ANSWER_MS)
        return;
    if (g_np.repeat == l->q.nudge.was || l->q.nudge.presses >= 2 * REPEATS) {
        say("%s: queue: repeat does not answer: left at %d (was %d)", l->name, g_np.repeat, l->q.nudge.was);
        l->q.nudge.on = 0;
        l->q.nudge.rounds = 2;
        return;
    }
    l->q.nudge.at = now;
    ++l->q.nudge.presses;
    input_media_key(7);
}

/* The iPhone reads a new queue song by song, about 0.2 s each (car 2026-12-29: 5 songs 0.9 s, 10 songs 2.2 s, 35 songs
 * 6.5 s; once read, 60 in 0.2 to 0.7 s), and a request ends the list it is at. So Q_FIRST songs are asked for first and, with
 * each list in the cluster, the next step: it has the songs before that at once. The list shown stays in use until then. */
static void queue_fill(struct link* l, long long now)
{
    static const unsigned STEPS[] = {20, 60, 128, 256, 384, Q_ROWS};
    unsigned k = 0;
    if (!l->q.head[0] || l->q.held || l->q.f.on || l->q.nudge.on || now < l->q.due || l->q.rows >= Q_ROWS ||
        l->q.list.songs >= g_np.count || now - l->q.shown_at < QUEUE_FILL_MS)
        return;
    while (STEPS[k] <= l->q.rows)
        ++k;
    l->q.rows = STEPS[k];
    l->q.fill = 1;
    say("%s: queue: %u songs of the list asked for", l->name, l->q.rows);
    now_playing_ask(l, 1);
}

/* every loop round (at most 300 ms): the iPhone that does not answer, a file that stops, and nbt_knob's choice */
static void queue_step(struct link* l, long long now)
{
    unsigned char b[16];
    unsigned index, rev;
    char s[64];
    int n;
    if (l->np_empty_at && now - l->np_empty_at >= 1000) {   /* nothing else came: nothing plays */
        l->np_empty_at = 0;
        g_np.title[0] = g_np.artist[0] = 0;
        g_np.index = ~0u;
        g_np.count = 0;
        g_np.listed = 0;
        now_playing_file();
        l->q.fill = 0;
        if (l->q.on)
            queue_drop(l, "nothing plays");
        audio_set_playing(0);
        flag_set("/fs/ram3/nbt-aa-media", "3\n");
    }
    if (!l->q.on)
        return;
    queue_nudge(l, now);
    if (l->q.quiet && now >= l->q.quiet) {
        l->q.quiet = 0;
        if (g_np.count && !l->q.head[0] && !l->q.f.on) {
            say("%s: queue: the iPhone makes no list by itself: asked for", l->name);
            now_playing_ask(l, 1);
        }
    }
    queue_fill(l, now);
    if ((l->q.asked == 1 || l->q.asked == 2) && now - l->q.asked_at >= QUEUE_ANSWER_MS) {
        say("%s: queue: no song list: the iPhone %s", l->name, l->q.asked == 2 ? "goes on without the queue's fields"
            : "does not answer; asked for the song playing alone again");
        if (l->q.asked == 1)
            now_playing_ask(l, 0);
        l->q.asked = 3;
    }
    if (q_file_stalled(&l->q.f, now))
        say("%s: queue: the file stopped halfway", l->name);
    if (l->q.held && !l->q.f.on) {
        /* also when the list only does not fit the song playing: a new one puts that right */
        if (!l->q.again && now >= l->q.due && now - l->q.held_at >= QUEUE_AGAIN_MS) {
            l->q.again = 1;
            say("%s: queue: no new list came: asked once more", l->name);
            now_playing_ask(l, 1);
        }
        if (now >= l->q.due && now - l->q.held_at >= QUEUE_HOLD_MS) {
            if (l->q.old)
                queue_drop(l, "no new list came");
            else
                queue_hide(l, "the list still does not fit the song playing");
        }
    }
    /* the iPhone has a list and the cluster has none: its file never came, broke off, or came for another song (another
     * playlist, from an audiobook back to music). Without this the track list stayed till the iPhone sent one by itself.
     * Also when it names a queue though it said last that there is no list. At the start of a playlist it says "no list,
     * 0 songs", whatever is asked; with the next song it says "song 3 of 73" and nothing of a list, and a request then
     * brings that list (car, iOS 27, 2026-12-28). With 0 songs nothing is asked: there is none to come */
    if (l->q.asked == 3 && !l->q.head[0] && !l->q.f.on && now >= l->q.due && l->q.tries < QUEUE_TRIES &&
        (l->q.has || (l->q.none && g_np.count && !l->q.nudge.on && now - l->q.none_at >= QUEUE_BUILD_MS))) {
        if (!l->q.retry_at)
            l->q.retry_at = now + (l->q.has ? (long long)QUEUE_RETRY_MS << (l->q.tries ? l->q.tries + 1 : 0)
                                            : 0);   /* no list on its way to wait for */
        else if (now >= l->q.retry_at) {
            l->q.retry_at = 0;
            ++l->q.tries;
            say("%s: queue: no list in the cluster: asked again (%d of %d)", l->name, l->q.tries, QUEUE_TRIES);
            now_playing_ask(l, 1);
        }
    }
    if (access(QUEUE_SONG, F_OK) != 0)
        return;
    n = file_read(QUEUE_SONG, s, sizeof(s) - 1);
    unlink(QUEUE_SONG);
    s[n > 0 ? n : 0] = 0;
    if (sscanf(s, "%u %u", &index, &rev) != 2 || !l->q.head[0] || l->q.held || rev != l->q.rev ||
        index - l->q.list.start >= l->q.list.songs) {   /* unsigned: before the list too */
        say("%s: queue: a choice left: %s", l->name, l->q.held ? "the list is changing" : "from a list that is gone");
        return;
    }
    say("%s: queue: song %u asked for (nbt_knob, the cluster's list)", l->name, index + 1);
    csm_send(l, 0x5003, b, prm_u32(b, 0, 1, index));
}

static void queue_end(struct link* l)
{
    if (l->q.on) {
        flag_clear(QUEUE_FILE);
        flag_clear(QUEUE_WAIT);
        unlink(QUEUE_SONG);
    }
    free(l->q.d);
    q_file_free(&l->q.f);
}

/* CallStateUpdate (4155): Status 2 = 0 disconnected, 1 sending, 2 ringing, 3 connecting, 4 active, 5 held,
 * 6 disconnecting; Direction 3 = 1 incoming, 2 outgoing. The steering wheel's phone button answers or ends over the
 * telephony HID (cp_input.c).
 * Each parameter's length is checked (2026-12-03): an update with an empty Status read the byte after it, which can
 * look like 0 = disconnected and ended a ringing call here; Status and Direction also shared one length. An update
 * whose Status is empty, missing or not one of the seven is ignored: the state stays as it was. An empty Direction is
 * "not known". The GPL fork of this code ("Modified by OrpheeGT") fixed the same. */
volatile int g_call_status;

/* the call's number, name and UUID for the cluster and EndCall (cp_cmd) */
static struct {
    char number[64], name[96];
    unsigned char uuid[64];
    unsigned uuid_n;
} g_call;

static void call_file(int st, int dir)
{
    char b[256];
    snprintf(b, sizeof(b), "%d %d\n%s\n%s\n", st, dir, g_call.number, g_call.name);
    cluster_write("/fs/ram3/nbt-cp-call", b);
}

static void call_state(struct link* l, const unsigned char* p, unsigned n)
{
    static const char* const names[] = {"disconnected", "sending", "ringing", "connecting", "active", "held",
                                        "disconnecting"};
    unsigned vn = 0, dn = 0, un = 0;
    const unsigned char* v = prm_find(p, n, 2, &vn);
    const unsigned char* d = prm_find(p, n, 3, &dn);
    const unsigned char* u = prm_find(p, n, 4, &un);   /* CallUUID: one call from another (cp_tel.c) */
    const int dir = d && dn >= 1 ? d[0] : 0;
    int st;
    if (!v || vn < 1 || v[0] > 6) {
        say("%s: call update with %s: ignored (the state stays %d)", l->name,
            !v ? "no status" : vn < 1 ? "an empty status" : "an unknown status", g_call_status);
        return;
    }
    st = v[0];
    if (!g_call_status && st) {   /* a new call, also without a UUID */
        g_call.number[0] = g_call.name[0] = 0;
        g_call.uuid_n = 0;
    }
    g_call_status = st;
    {   /* number (RemoteID 0) and name (DisplayName 1): a new UUID is a new call */
        unsigned rn = 0, nn = 0;
        const unsigned char* r = prm_find(p, n, 0, &rn);
        const unsigned char* nm = prm_find(p, n, 1, &nn);
        if (u && un && un <= sizeof(g_call.uuid) && (un != g_call.uuid_n || memcmp(u, g_call.uuid, un))) {
            memcpy(g_call.uuid, u, un);
            g_call.uuid_n = un;
            g_call.number[0] = g_call.name[0] = 0;
        }
        if (r && rn && r[0])
            text_of(g_call.number, sizeof(g_call.number), r, rn);
        if (nm && nn && nm[0])
            text_of(g_call.name, sizeof(g_call.name), nm, nn);
        call_file(st, dir);
    }
    say("%s: call %s%s", l->name, names[st], dir == 1 ? " (incoming)" : dir == 2 ? " (outgoing)" : "");
    if (st >= 1 && st <= 5)   /* nbt_knob: the iPhone has a call (over CarPlay or Bluetooth) */
        flag_set("/fs/ram3/nbt-aa-phonecall", 0);
    else
        flag_clear("/fs/ram3/nbt-aa-phonecall");
    if (st >= 1 && st <= 5)   /* cp_audio.c: Play after the call if the iPhone does not resume the music */
        audio_call_state(1);
    else if (st == 0)
        audio_call_state(0);
    tel_call_state(st, dir, u, u ? un : 0);   /* the CarPlay-only call mode's call plan */
}

/* CommunicationsUpdate (4158): the signal strength (0, a u8, 0..5 bars) */
static void communications(struct link* l, const unsigned char* p, unsigned n)
{
    static int last = -1;
    unsigned len;
    const unsigned char* v = prm_find(p, n, 0, &len);
    char b[16];
    if (!v || len < 1 || v[0] == last)
        return;
    last = v[0];
    say("%s: signal strength %u", l->name, v[0]);
    snprintf(b, sizeof(b), "%u\n", v[0]);
    cluster_write("/fs/ram3/nbt-cp-signal", b);
}

/* ListUpdate (4171), numbered as the projects named at start_lists: 0 the recent calls available, 1 one recent call
 * (group: 0 index u16, 1 number, 2 name, 6 type 1 received / 2 dialled / 3 missed), 2 their count (u16); 5 the
 * favourites available, 6 one favourite (0 index, 1 number, 2 name), 7 their count. A list may come in several
 * updates: the count sets its length, each entry goes to its index (as those projects merge it). Each list is
 * written whole after every update that touched it; the first entry of each list is logged with its parameters. */
enum { LIST_MAX = 30 };
struct list_entry {
    char number[64], name[96];
    int type;
};
static struct phone_list {
    struct list_entry e[LIST_MAX];
    unsigned n;
    int logged;
} g_rec, g_fav;

static void list_entry(struct link* l, struct phone_list* pl, const unsigned char* e, unsigned en, int fav)
{
    unsigned len, a = 0, index = pl->n;
    const unsigned char* v;
    struct list_entry x;
    memset(&x, 0, sizeof(x));
    x.type = -1;
    if ((v = prm_find(e, en, 0, &len)) != 0 && len == 2)
        index = get16(v);
    if ((v = prm_find(e, en, 1, &len)) != 0)
        text_of(x.number, sizeof(x.number), v, len);
    if ((v = prm_find(e, en, 2, &len)) != 0)
        text_of(x.name, sizeof(x.name), v, len);
    if (!fav && (v = prm_find(e, en, 6, &len)) != 0 && len >= 1)
        x.type = v[0];
    if (!pl->logged++) {
        char ids[96] = "";
        unsigned k = 0;
        while (a + 4 <= en && k + 12 < sizeof(ids)) {
            const unsigned p = get16(e + a);
            k += (unsigned)snprintf(ids + k, sizeof(ids) - k, " %u(%u)", get16(e + a + 2), p >= 4 ? p - 4 : 0);
            if (p < 4)
                break;
            a += p;
        }
        say("%s: %s, first entry: parameters%s; index %u, type %d", l->name, fav ? "favourites" : "recent calls", ids,
            index, x.type);
    }
    if (index >= LIST_MAX)
        return;
    pl->e[index] = x;
    if (pl->n <= index)
        pl->n = index + 1;
}

static void list_file(struct phone_list* pl, int fav, const char* path)
{
    static char b[8192];
    unsigned i, at = 0;
    b[0] = 0;
    for (i = 0; i < pl->n && at < sizeof(b) - 1; ++i) {
        const struct list_entry* x = &pl->e[i];
        if (!x->number[0] && !x->name[0])
            continue;
        at += (unsigned)snprintf(b + at, sizeof(b) - at, "%c\t%s\t%s\n",
                                 fav ? 'f' : x->type == 1 ? 'i' : x->type == 2 ? 'o' : x->type == 3 ? 'm' : '?',
                                 x->number, x->name);
    }
    if (at >= sizeof(b))
        b[sizeof(b) - 1] = 0;
    cluster_write(path, b);
}

static void lists(struct link* l, const unsigned char* p, unsigned n)
{
    unsigned a = 0;
    int rec = 0, fav = 0;
    l->lists_seen = 1;
    while (a + 4 <= n) {
        const unsigned pl = get16(p + a), id = get16(p + a + 2);
        const unsigned char* v = p + a + 4;
        if (pl < 4 || a + pl > n)
            break;
        if (id == 1 || id == 6)
            list_entry(l, id == 1 ? &g_rec : &g_fav, v, pl - 4, id == 6);
        else if ((id == 2 || id == 7) && pl - 4 == 2) {
            struct phone_list* t = id == 2 ? &g_rec : &g_fav;
            t->n = get16(v) < LIST_MAX ? get16(v) : LIST_MAX;
            say("%s: %s count %u", l->name, id == 2 ? "recent calls" : "favourites", get16(v));
        } else if ((id == 0 || id == 5) && pl > 4)
            say("%s: %s %savailable", l->name, id == 0 ? "recent calls" : "favourites", v[0] ? "" : "not ");
        if (id <= 2)
            rec = 1;
        else if (id >= 5 && id <= 7)
            fav = 1;
        a += pl;
    }
    if (rec) {
        say("%s: recent calls: %u", l->name, g_rec.n);
        list_file(&g_rec, 0, "/fs/ram3/nbt-cp-recents");
    }
    if (fav) {
        say("%s: favourites: %u", l->name, g_fav.n);
        list_file(&g_fav, 1, "/fs/ram3/nbt-cp-favourites");
    }
}

/* nbt_knob's commands for the iPhone (/fs/ram3/nbt-cp-cmd, one line; taken by the first link that reads it):
 *   dial <number>   InitiateCall (415a): 0 type 0 (a destination), 1 the number, 2 service 1 (telephony)
 *   end             EndCall (415c): 0 action 0 (end / decline), 1 the call's UUID
 *   redial          InitiateCall (415a): 0 type 2 (redial)
 * Checked every loop round (at most 300 ms) on a link that has started, never with the basic identification. */
static void commands(struct link* l)
{
    char tmp[64], line[128] = "";
    unsigned char b[256];
    unsigned at;
    FILE* f;
    if (!l->started || l->basic || access("/fs/ram3/nbt-cp-cmd", F_OK) != 0)
        return;
    snprintf(tmp, sizeof(tmp), "/fs/ram3/nbt-cp-cmd.%s", l->name);
    if (rename("/fs/ram3/nbt-cp-cmd", tmp) != 0)
        return;
    if ((f = fopen(tmp, "r")) != 0) {
        if (!fgets(line, sizeof(line), f))
            line[0] = 0;
        fclose(f);
    }
    unlink(tmp);
    line[strcspn(line, "\r\n")] = 0;
    if (!strncmp(line, "dial ", 5) && line[5]) {
        at = prm_u8(b, 0, 0, 0);
        at = prm_str(b, at, 1, line + 5);
        at = prm_u8(b, at, 2, 1);
        say("%s: InitiateCall (nbt_knob, the cluster's list)", l->name);   /* not the number: testers post the log */
        csm_send(l, 0x415a, b, at);
    } else if (!strcmp(line, "redial")) {
        at = prm_u8(b, 0, 0, 2);
        say("%s: InitiateCall redial (nbt_knob, the cluster's list)", l->name);
        csm_send(l, 0x415a, b, at);
    } else if (!strcmp(line, "end")) {
        if (!g_call.uuid_n) {
            say("%s: EndCall asked, but no call known", l->name);
            return;
        }
        at = prm_u8(b, 0, 0, 0);
        at = prm(b, at, 1, g_call.uuid, g_call.uuid_n);
        say("%s: EndCall (nbt_knob, the cluster's list)", l->name);
        csm_send(l, 0x415c, b, at);
    } else
        say("%s: command \"%s\" not known", l->name, line);
}

/* a text parameter into out (one line); 1 if it changed */
static int np_text(const unsigned char* g, unsigned len, unsigned id, char* out, unsigned size)
{
    char t[204];
    unsigned l, i;
    const unsigned char* v = prm_find(g, len, id, &l);
    if (!v)
        return 0;
    if (l >= size)
        l = size - 1;
    if (l >= sizeof(t))
        l = sizeof(t) - 1;
    for (i = 0; i < l && v[i]; ++i)
        t[i] = v[i] == '\n' || v[i] == '\r' ? ' ' : (char)v[i];
    t[i] = 0;
    if (!strcmp(t, out))
        return 0;
    strcpy(out, t);
    return 1;
}

/* The iPhone's route guidance for the instrument cluster: the same nav.state as oneplus_native writes for Android Auto
 * (read by nbt_cluster). 5202 = one manoeuvre of the route (1 index, 3 type, 4 road after it, 10 other roads' angles,
 * 11 exit angle clockwise from straight on: 90 = right, -90 = left); 5201 = the state (1: 1 = guiding, 6 = proceed to
 * route), the distance to the next manoeuvre (10 metres, 11 text, 12 unit: 0 km, 1 mi, 2 m, 3 yd, 4 ft) and the coming
 * manoeuvres' indices (13). 5204 = one lane picture (1 index, 2 per lane: 1 status, 0 = not to take, 2 angles, 3 the
 * angle to drive); 5201 names which one to show (16 index, 18 showing). nav.state's roundabout angle is Android Auto's
 * (90 right, 180 straight on, 270 left), so 180 - the iPhone's; 180 + it on a clockwise ring (cluster_arrows.hpp).
 * 5202's 8 is the driving side, 0 right-hand and 1 left-hand traffic (luka-dev/mib2q-carplay-rgi's TLV list and
 * cerary/mini-entrynav2-carplay-hud's iap2_rgd.h, both from iOS; not in our logs, which never dumped a 5202); apps that
 * do not set it leave it out, then right-hand traffic as before. The indices of manoeuvres and lane pictures count up
 * over the whole route (issue 249, BugTan: past 63), 8 of each ahead, as the identification asks; an emulator sends a
 * whole route ahead. A route's end empties the slots: the next one counts from 0 again. */
#ifndef NAV_STATE
#define NAV_STATE "/fs/ram3/nbt-aa-native/nav.state"
#endif
enum { SLOTS = 512 };
static struct man {
    unsigned id;   /* its index + 1, 0 = none here */
    int type, angle, has_angle, lht;   /* type -1: not known; lht: 5202's driving side says left-hand traffic */
    char road[124];
    char exits[36];   /* the junction's other roads, as nav.state's exits= */
} g_man[SLOTS];
static struct {
    unsigned seq, state, unit, cur, next, has_next, lane, lanes_on, dest_unit;
    int active;   /* 1 while iAP2 has written status=1 to nav.state */
    int guided;   /* the iPhone guided since the last iap2_nav_active() */
    int has_eta_sec, has_tz, tz_min;
    long long dist, written, eta_epoch, eta_sec;
    char dist_text[16];
    char dest_dist[16];
    char eta_text[16];
} g_rg;

static long long get_uint_be(const unsigned char* v, unsigned l)
{
    unsigned long long r = 0;
    unsigned i;
    if (l > 8)
        l = 8;
    for (i = 0; i < l; ++i)
        r = (r << 8) | v[i];
    return (long long)r;
}

static struct {
    unsigned id;     /* as g_man's */
    char text[40];   /* "4h,1o,1o" as nbt_cluster reads it */
} g_lanes[SLOTS];
/* 1 = on the route, 6 = "proceed to the route" (parked beside the road: the first manoeuvre is already given; car
 * 2026-11-25) */
#define GUIDING (g_rg.state == 1 || g_rg.state == 6)

/* iAP2 manoeuvre type -> Android Auto's (as nbt_cluster draws it). An off-ramp (8) turns to the side of its exit angle,
 * without one to the driving side's; a U-turn to the driving side's (its angle is about +-180, the sign tells no side);
 * 22 / 23 are the motorway off-ramps left / right (Apple's CarPlay guide: highwayOffRampLeft "Exit highway on left"); a
 * ring in left-hand traffic goes clockwise */
static int nav_type(int t, int angle, int lht)
{
    const int right = angle > 0 && angle <= 180 ? 1 : angle < 0 && angle >= -180 ? 0 : -1;
    switch (t) {
    case -1: return -1;                        /* no arrow */
    case 1: case 20: return 7;                 /* left */
    case 2: case 21: return 8;                 /* right */
    case 47: return 9;                         /* sharp left */
    case 48: return 10;                        /* sharp right */
    case 49: return 5;                         /* slight left */
    case 50: return 6;                         /* slight right */
    case 13: return 3;                         /* keep left */
    case 14: return 4;                         /* keep right */
    case 4: case 18: case 26: return lht ? 12 : 11;   /* U-turn */
    case 52: return 13;                        /* change of motorway to the left */
    case 53: return 14;                        /* ... to the right */
    case 22: return 21;                        /* off-ramp left */
    case 23: return 22;                        /* ... right */
    case 8: return (right < 0 ? !lht : right) ? 22 : 21;   /* off-ramp */
    case 10: case 12: case 24: case 25: case 27: return 39;   /* arrival */
    case 6: case 7: case 19: return lht ? 32 : 34;   /* roundabout */
    default: return t >= 28 && t <= 46 ? (lht ? 32 : 34) : 0;   /* roundabout exit 1..19; else straight */
    }
}

static const struct man* man_at(unsigned index)
{
    static const struct man none = {.type = -1};   /* the iPhone names one it has not sent yet */
    const struct man* m = &g_man[index % SLOTS];
    return m->id == index + 1 ? m : &none;
}

static void nav_write(void)
{
    char buf[768];   /* at most about 500: two roads of 123 bytes, lanes, exits, exitno */
    const struct man *cur = man_at(g_rg.cur), *next = man_at(g_rg.next);
    const unsigned lane = g_rg.lane % SLOTS;
    /* a route starts with its first manoeuvre: Yandex guides 4 to 8 s before it sends one (discussion 445) */
    const int on = GUIDING && (g_rg.active || cur->id), two = on && g_rg.has_next;
    g_rg.guided |= GUIDING;
    /* Do not clobber another source's nav.state (e.g. nbt_decoder's Waze src=screen reader) with status=0
     * when iAP2 itself was not guiding; iOS sends non-guiding 0x5201 updates while Waze runs or starts a route. */
    if (!on && !g_rg.active)
        return;
    g_rg.active = on;
    const int type = on ? nav_type(cur->type, cur->angle, cur->lht) : 0;
    const int ring = type == 34 || type == 32;
    const int raw = on ? cur->type : 0;
    const int exit_number = raw >= 28 && raw <= 46 ? raw - 27 : 0;
    const int m = snprintf(buf, sizeof(buf),
                           "seq=%u\nstatus=%d\ntype=%d\nangle=%d\nhas_angle=%d\ndist_m=%lld\ndist_text=%s\nunit=%u\nroad=%s\n"
                           "type2=%d\nroad2=%s\nlanes=%s\nexits=%s\nexitno=%d\neta_text=%s\neta_sec=%lld\ndest_dist=%s\ndest_unit=%u\n",
                           ++g_rg.seq, on, type,
                           !on ? 0 : type == 32 ? 180 + cur->angle : 180 - cur->angle, ring && cur->has_angle, g_rg.dist,
                           g_rg.dist_text, g_rg.unit, on ? cur->road : "",
                           two ? nav_type(next->type, next->angle, next->lht) : -1, two ? next->road : "",
                           on && g_rg.lanes_on && g_lanes[lane].id == g_rg.lane + 1 ? g_lanes[lane].text : "",
                           ring ? cur->exits : "", exit_number,
                           on ? g_rg.eta_text : "",
                           on && g_rg.has_eta_sec ? g_rg.eta_sec : -1LL,
                           on ? g_rg.dest_dist : "",
                           on ? g_rg.dest_unit : 0u);
    static int logged = -1;   /* the manoeuvre the cluster gets, when it changes (discussion 40: wrong arrows on close
                               * turns); no road names */
    if (on && (int)(g_rg.cur << 8 | (cur->type & 255)) != logged) {
        logged = (int)(g_rg.cur << 8 | (cur->type & 255));
        say("iap2: manoeuvre %u for the cluster: iPhone type %d -> %d, %lld m; then %d (type %d)", g_rg.cur,
            cur->type, type, g_rg.dist, two ? (int)g_rg.next : -1, two ? next->type : -1);
    }
    const int fd = open(NAV_STATE ".tmp", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0)
        return;
    if (m > 0 && m < (int)sizeof(buf) && write(fd, buf, (size_t)m) == m)
        rename(NAV_STATE ".tmp", NAV_STATE);
    close(fd);
    g_rg.written = ms_now();
}

/* the iPhone's own route guidance is in nav.state (status=1 written by nav_write): the AltScreen's card reader
 * (cp_alt.c) leaves nav.state to it, owner 2026-12-19. Also once after it was on only between two of its looks: Yandex's
 * was for 26 ms, and its card was then taken for Waze's (discussion 445) */
int iap2_nav_active(void)
{
    const int on = g_rg.active | g_rg.guided;
    g_rg.guided = 0;
    return on;
}

static void manoeuvre(const unsigned char* p, unsigned n)
{
    unsigned l, i, at = 0, len = 0;
    const unsigned char* v = prm_find(p, n, 1, &l);
    if (!v || l < 2)
        return;
    const unsigned index = get16(v);
    i = index % SLOTS;
    v = prm_find(p, n, 3, &l);
    if ((v && l >= 1) || g_man[i].id != index + 1) {   /* without its type it only adds to the one that is there */
        memset(&g_man[i], 0, sizeof(g_man[i]));
        g_man[i].id = index + 1;
        g_man[i].type = v && l >= 1 ? v[0] : -1;
    }
    while (at + 4 <= n) {   /* every parameter 10 is another road of the junction; the one we came from is left out */
        const unsigned pl = get16(p + at);
        if (pl < 4 || at + pl > n)
            break;
        if (get16(p + at + 2) == 10 && pl >= 6 && len + 6 < sizeof(g_man[i].exits)) {
            const int a = (short)get16(p + at + 4);
            if (a > -160 && a < 160)
                len += (unsigned)snprintf(g_man[i].exits + len, sizeof(g_man[i].exits) - len, "%s%d", len ? "," : "",
                                          180 - a);
        }
        at += pl;
    }
    if ((v = prm_find(p, n, 11, &l)) != 0 && l >= 2) {
        g_man[i].angle = (short)get16(v);
        g_man[i].has_angle = 1;
    }
    if ((v = prm_find(p, n, 8, &l)) != 0 && l >= 1)
        g_man[i].lht = v[0] == 1;
    /* Yandex supplies the street in the manoeuvre title */
    np_text(p, n, 4, g_man[i].road, sizeof(g_man[i].road));
    if (!g_man[i].road[0])
        np_text(p, n, 2, g_man[i].road, sizeof(g_man[i].road));
    const int t = nav_type(g_man[i].type, 0, g_man[i].lht);
    if (g_man[i].type >= 28 && g_man[i].type <= 46 && !g_man[i].has_angle)
        say("iap2: manoeuvre %u: roundabout exit %d, no angle", index, g_man[i].type - 27);
    else if (t == 34 || t == 32)
        say("iap2: manoeuvre %u: roundabout type %d, exit at %d degrees, others %s", index, g_man[i].type, g_man[i].angle,
            g_man[i].exits);
    if (index == g_rg.cur || (g_rg.has_next && index == g_rg.next))
        nav_write();   /* named before it came */
}

/* an angle (clockwise from straight on) -> the lane arrow's shape in nav.state */
static int lane_shape(int a)
{
    const int right = a > 0, m = a < 0 ? -a : a;
    return m < 20 ? 1 : m < 68 ? 2 + right : m < 113 ? 4 + right : m < 170 ? 6 + right : 8 + right;
}

static void lane_guidance(const unsigned char* p, unsigned n)
{
    static unsigned shown;
    unsigned l, i, at = 0, len = 0;
    const unsigned char* v = prm_find(p, n, 1, &l);
    if (shown < 8) {   /* the first ones whole: the layout is unconfirmed */
        shown++;
        hexdump("iap2: lanes", p, n < 400 ? n : 400);
    }
    if (!v || l < 2)
        return;
    const unsigned index = get16(v);
    g_lanes[i = index % SLOTS].id = index + 1;
    while (at + 4 <= n) {   /* every parameter 2 is one lane, left to right */
        const unsigned gl = get16(p + at), id = get16(p + at + 2);
        unsigned sl, al;
        const unsigned char *s, *a;
        if (gl < 4 || at + gl > n)
            break;
        if (id == 2 && len + 6 < sizeof(g_lanes[i].text)) {
            const unsigned char* g = p + at + 4;
            const int take = (s = prm_find(g, gl - 4, 1, &sl)) != 0 && sl >= 1 && s[0] != 0;
            a = take ? prm_find(g, gl - 4, 3, &al) : 0;
            if (!a || al < 2)
                a = prm_find(g, gl - 4, 2, &al);
            len += (unsigned)snprintf(g_lanes[i].text + len, sizeof(g_lanes[i].text) - len, "%s%d%c", len ? "," : "",
                                      a && al >= 2 ? lane_shape((short)get16(a)) : 1, take ? 'h' : 'o');
        }
        at += gl;
    }
    g_lanes[i].text[len] = 0;
    if (g_rg.lanes_on && g_rg.lane == index)
        nav_write();
}

static int car_tz_offset_min(int* out_min)
{
    FILE* f = fopen("/fs/ram3/nbt-aa-trip", "r");
    char line[256];
    int h = -1, m = -1;
    if (!f)
        return 0;
    while (fgets(line, sizeof(line), f)) {
        if (!strncmp(line, "vehicle.time ", 13)) {
            const char* ph = strstr(line, "\"hour\":");
            const char* pm = strstr(line, "\"minute\":");
            if (ph)
                h = atoi(ph + 7);
            if (pm)
                m = atoi(pm + 9);
            break;
        }
    }
    fclose(f);
    if (h < 0 || h > 23 || m < 0 || m > 59)
        return 0;
    {
        const time_t now = time(0);
        struct tm gm;
        int diff;
        if (now <= 1577836800 || gmtime_r(&now, &gm) == 0)
            return 0;
        diff = (h * 60 + m) - (gm.tm_hour * 60 + gm.tm_min);
        if (diff < -720)
            diff += 1440;
        else if (diff > 840)
            diff -= 1440;
        *out_min = ((diff >= 0 ? diff + 7 : diff - 7) / 15) * 15;
        return 1;
    }
}

static void route_guidance(const unsigned char* p, unsigned n)
{
    static const unsigned char units[5] = {3, 5, 1, 7, 6};   /* -> nav.state: km, mi, m, yd, ft */
    unsigned l;
    const unsigned char* v;
    if ((v = prm_find(p, n, 1, &l)) != 0 && l >= 1) {
        if (v[0] != g_rg.state) {
            say("iap2: route guidance state %u", v[0]);
            if (!v[0]) {
                memset(g_man, 0, sizeof(g_man));
                memset(g_lanes, 0, sizeof(g_lanes));
            }
        }
        g_rg.state = v[0];
        if (!GUIDING) {
            g_rg.eta_epoch = 0;
            g_rg.eta_sec = 0;
            g_rg.has_eta_sec = 0;
            g_rg.has_tz = 0;
            g_rg.dest_unit = 0;
            g_rg.dest_dist[0] = 0;
            g_rg.eta_text[0] = 0;
        }
    }
    /* 5 = EstimatedTimeOfArrival (Unix epoch s), 6 = TimeRemainingToDestination (s),
     * 7 = DistanceRemaining (m), 8 = DistanceRemainingDisplayString, 9 = DistanceRemainingDisplayUnits,
     * 21 = DestinationTimeZoneOffsetMinutes (signed int16). */
    if ((v = prm_find(p, n, 5, &l)) != 0 && l >= 4)
        g_rg.eta_epoch = get_uint_be(v, l);
    if ((v = prm_find(p, n, 6, &l)) != 0 && l >= 4) {
        g_rg.eta_sec = get_uint_be(v, l);
        g_rg.has_eta_sec = 1;
    }
    if ((v = prm_find(p, n, 21, &l)) != 0 && l >= 2) {
        g_rg.tz_min = (short)get16(v);
        g_rg.has_tz = 1;
    }
    {
        int tz_min = g_rg.tz_min;
        int has_tz = g_rg.has_tz;
        if (!has_tz && car_tz_offset_min(&tz_min))
            has_tz = 1;
        if (g_rg.eta_epoch > 1577836800) {
            struct tm tm;
            time_t t = (time_t)(has_tz ? g_rg.eta_epoch + (long long)tz_min * 60 : g_rg.eta_epoch);
            if (has_tz ? gmtime_r(&t, &tm) != 0 : localtime_r(&t, &tm) != 0)
                snprintf(g_rg.eta_text, sizeof(g_rg.eta_text), "%02d:%02d", tm.tm_hour, tm.tm_min);
        } else if (g_rg.has_eta_sec && g_rg.eta_sec >= 0) {
            const time_t now = time(0);
            if (now > 1577836800) {
                struct tm tm;
                time_t t = (time_t)(has_tz ? now + (long long)g_rg.eta_sec + (long long)tz_min * 60 : now + (long long)g_rg.eta_sec);
                if (has_tz ? gmtime_r(&t, &tm) != 0 : localtime_r(&t, &tm) != 0)
                    snprintf(g_rg.eta_text, sizeof(g_rg.eta_text), "%02d:%02d", tm.tm_hour, tm.tm_min);
            }
        }
    }
    np_text(p, n, 8, g_rg.dest_dist, sizeof(g_rg.dest_dist));
    if ((v = prm_find(p, n, 9, &l)) != 0 && l >= 1)
        g_rg.dest_unit = v[0] < 5 ? units[v[0]] : 0;
    if (!g_rg.dest_dist[0] && (v = prm_find(p, n, 7, &l)) != 0 && l >= 4) {
        const long long dm = get_uint_be(v, l);
        if (dm >= 1000) {
            if (dm >= 10000)
                snprintf(g_rg.dest_dist, sizeof(g_rg.dest_dist), "%lld", (dm + 500) / 1000);
            else
                snprintf(g_rg.dest_dist, sizeof(g_rg.dest_dist), "%.1f", dm / 1000.0);
            g_rg.dest_unit = 3; /* km */
        } else if (dm >= 0) {
            snprintf(g_rg.dest_dist, sizeof(g_rg.dest_dist), "%lld", dm);
            g_rg.dest_unit = 1; /* m */
        }
    }
    if ((v = prm_find(p, n, 10, &l)) != 0 && l >= 4)
        g_rg.dist = get32(v);
    if ((v = prm_find(p, n, 12, &l)) != 0 && l >= 1)
        g_rg.unit = v[0] < 5 ? units[v[0]] : 0;
    np_text(p, n, 11, g_rg.dist_text, sizeof(g_rg.dist_text));
    if ((v = prm_find(p, n, 13, &l)) != 0 && l >= 2) {
        g_rg.cur = get16(v);
        g_rg.has_next = l >= 4;
        if (g_rg.has_next)
            g_rg.next = get16(v + 2);
    }
    if ((v = prm_find(p, n, 16, &l)) != 0 && l >= 2)
        g_rg.lane = get16(v);
    if ((v = prm_find(p, n, 18, &l)) != 0 && l >= 1)
        g_rg.lanes_on = v[0];
    nav_write();
}

/* StartLocationInformation (fffa): its parameters' ids are the sentences asked for. An iPhone's (iOS 27.0.1, DiPlay
 * PR #157): 0 (which component, a u16), 1, 2, 4 and 8001 (an interval; once a second whatever it says) */
static void location_asked(struct link* l, const unsigned char* p, unsigned n)
{
    unsigned a = 0, kinds = 0, k = 0;
    char ids[80] = "";
    if (!l->loc_offer)
        return;
    while (a + 4 <= n) {
        const unsigned pl = get16(p + a), id = get16(p + a + 2);
        if (pl < 4 || a + pl > n)
            break;
        if (id && id < 32)
            kinds |= 1u << id;
        if (k + 8 < sizeof(ids))
            k += (unsigned)snprintf(ids + k, sizeof(ids) - k, id < 32 ? " %u" : " 0x%x", id);
        a += pl;
    }
    say("%s: location: the iPhone asks for the car's position (components%s, kinds 0x%x%s)", l->name, k ? ids : " none",
        kinds, kinds & ~(unsigned)(LOC_GGA | LOC_RMC | LOC_PASCD | LOC_PAGCD) ? ", some not sent" : "");
    location_request(&l->loc, kinds);
}

static void location_send(struct link* l)
{
    static const unsigned BUSY = 8;   /* Bluetooth: packets still waiting for the iPhone's window: not this second's too */
    /* the same over AirPlay's event connection (wireless iAP2): while the iPhone has more than BUSY messages unanswered,
     * no sentence; the next second's newest go once it has caught up (car 2026-12-19: throttled, 19 pictures a second,
     * it stopped answering for 25 s while the car's 4 sentences a second piled up, 107 messages, until a send was cut) */
    char s[LOC_MAX][LOC_SENTENCE];
    unsigned char b[LOC_SENTENCE + 8];
    const unsigned n = location_due(l->name, &l->loc, s);
    unsigned i;
    if (n && airplay_event_backlog() > (int)BUSY) {
        if (!l->loc_held)
            say("%s: the iPhone is behind (%d messages unanswered): the car's position held back", l->name,
                airplay_event_backlog());
        l->loc_held = 1;
        return;
    }
    if (l->loc_held) {
        l->loc_held = 0;
        say("%s: the iPhone caught up: the car's position goes again", l->name);
    }
    for (i = 0; i < n && l->queued < BUSY; ++i)
        csm_send(l, 0xfffb, b, prm_str(b, 0, 0, s[i]));
}

/* IdentificationRejected (1d03): its parameters are the ones refused, the message lists 6 / 7 with the messages refused in
 * them. 1 = the car's position is among them (22, or fffa / fffb / fffc), 0 = it is not, -1 = not said */
static int location_refused(const unsigned char* p, unsigned n)
{
    unsigned a = 0, i;
    int said = 0, vague = 0;
    while (a + 4 <= n) {
        const unsigned pl = get16(p + a), id = get16(p + a + 2);
        if (pl < 4 || a + pl > n)
            break;
        if (id == 22)
            return 1;
        if (id == 6 || id == 7) {
            if (pl < 6)
                vague = 1;   /* a list as a whole */
            for (i = 4; i + 2 <= pl; i += 2)
                if (get16(p + a + i) >= 0xfffa && get16(p + a + i) <= 0xfffc)
                    return 1;
        }
        said = 1;
        a += pl;
    }
    return said && !vague ? 0 : -1;
}

static void on_message(struct link* l, unsigned id, const unsigned char* p, unsigned n)
{
    unsigned char out[1400], sig[128];
    unsigned at, len, sl;
    const unsigned char* v;
    if (id != 0x5001 && id != 0xae01 && id != 0x5201 && id != 0x5202 && id != 0x5204)
        say("%s: <- %04x (%u bytes)", l->name, id, n + 6);
    if ((id == 0x5201 || id == 0x5202 || id == 0x5204) && l->rg_seen++ < 3) {
        unsigned sl;
        const unsigned char* sv = id == 0x5201 ? prm_find(p, n, 1, &sl) : 0;
        say("%s: <- %04x (%u bytes), route guidance%s%d", l->name, id, n + 6, sv && sl ? ", state " : "",
            sv && sl ? sv[0] : -1);
    }
    switch (id) {
    case 0x5201:   /* route guidance for the instrument cluster (JayJay3071): nav.state for nbt_cluster */
        route_guidance(p, n);
        break;
    case 0x5202:
        manoeuvre(p, n);
        break;
    case 0xae01: {   /* the iPhone's power update, logged when it changes: some iPhones leave USB 0.1 s after our ae03
                      * (1000 mA, charging); offered 500 mA one stayed (start_control) */
        static unsigned char last[64];
        static unsigned last_n = ~0u;
        const unsigned k = n < sizeof(last) ? n : sizeof(last);
        if (k != last_n || memcmp(p, last, k)) {
            say("%s: <- ae01 power update", l->name);
            hexdump("power", p, k);
            memcpy(last, p, k);
            last_n = k;
        }
        break;
    }
    case 0x5204:
        lane_guidance(p, n);
        break;
    case 0x1d00:
        send_identification(l);
        break;
    case 0x1d02:
        say("%s: identification accepted", l->name);
        l->identified = 1;
        break;
    case 0x1d03: {
        unsigned a = 0;
        say("%s: identification REJECTED", l->name);
        while (a + 4 <= n) {
            const unsigned k = get16(p + a);
            say("%s:   parameter %u", l->name, get16(p + a + 2));
            if (k < 4)
                break;
            a += k;
        }
        if (l->q.on && !(l->loc_offer && location_refused(p, n) == 1)) {
            l->q.on = 0;   /* 5003 goes with whatever goes next, and alone when the iPhone names it */
            say("%s: queue: identification again without the choice of a song: no song list", l->name);
            for (v = prm_find(p, n, 6, &len); v && len >= 2 && get16(v) != 0x5003; v += 2)
                len -= 2;
            if (v && len >= 2) {
                send_identification(l);
                break;
            }
        }
        /* the car's position first: without the speed and yaw, then without all of it; not when the iPhone says that
         * something else is refused: the cluster's messages then, the position only if that did not help */
        if (l->loc_offer && (l->basic || location_refused(p, n))) {
            l->loc_less = l->loc_offer & (LOC_PASCD | LOC_PAGCD) ? 1 : 2;
            say("%s: location: identification again without %s", l->name, l->loc_less == 1 ? "the speed and yaw" : "it");
            send_identification(l);
            break;
        }
        if (!l->basic) {   /* once more without the cluster's messages: CarPlay as before, no cluster phone lists */
            l->basic = 1;
            say("%s: identification again without the recent calls / call control messages", l->name);
            send_identification(l);
            break;
        }
        l->failed = 1;
        break;
    }
    case 0xaa00: {
        const unsigned char* cert;
        unsigned cn;
        int r;
        pthread_mutex_lock(&g_chip);
        r = acp_cert(&cert, &cn);
        pthread_mutex_unlock(&g_chip);
        if (r) {
            l->failed = 1;
            break;
        }
        at = prm(out, 0, 0, cert, cn);
        csm_send(l, 0xaa01, out, at);
        break;
    }
    case 0xaa02: {
        int r = -1;
        v = prm_find(p, n, 0, &len);
        if (v) {
            pthread_mutex_lock(&g_chip);
            r = acp_sign(v, len, sig, &sl);
            pthread_mutex_unlock(&g_chip);
        }
        if (r) {
            l->failed = 1;
            break;
        }
        at = prm(out, 0, 0, sig, sl);
        csm_send(l, 0xaa03, out, at);
        break;
    }
    case 0xaa04:
        say("%s: authentication FAILED", l->name);
        l->failed = 1;
        break;
    case 0xaa05:
        say("%s: authentication succeeded", l->name);
        l->authenticated = 1;
        if (l->mode == IAP2_TUNNEL)
            airplay_tunnel_ready();   /* logged: iAP2 now runs over Wi-Fi (cp_airplay.c) */
        if (!l->started)
            start_control(l);
        break;
    case 0x4300: {
        unsigned l2;
        const unsigned char* a;
        if ((v = prm_find(p, n, 0, &len)) != 0 && (a = prm_find(v, len, 0, &l2)) != 0 && l2)
            say("%s: CarPlay available over USB: %s", l->name, a[0] ? "yes" : "no");
        if ((v = prm_find(p, n, 1, &len)) != 0 && (a = prm_find(v, len, 0, &l2)) != 0 && l2)
            say("%s: CarPlay available over Wi-Fi: %s", l->name, a[0] ? "yes" : "no");
        if (l->mode == IAP2_BLUETOOTH && g_opt.wireless_local && !l->carplay_sent) {
            if (!l->start_held_at) {
                l->start_held_at = ms_now();
                say("%s: CarPlayStartSession waits for the iPhone to be on our Wi-Fi", l->name);
                cp_step(STEP_WIFI, "Wireless: iPhone joining the Wi-Fi");
            }
            break;
        }
        carplay_start(l);
        break;
    }
    case 0x5702:   /* RequestAccessoryWiFiConfigurationInformation */
        if (!(l->cp->wireless || l->cp->wireless_offer) || l->wifi_sent >= 5)
            break;
        if (wifi_gated(l) && (!l->peer || l->refused)) {   /* see bt_phone */
            if (!l->wifi_asked_at)
                l->wifi_asked_at = ms_now();
            break;
        }
        ++l->wifi_sent;
        wifi_configuration(l);
        break;
    case 0x4e0d:
        v = prm_find(p, n, 0, &len);
        say("%s: wireless CarPlay %savailable", l->name, v && len && v[0] ? "" : "not ");
        break;
    case 0x4e0e:   /* DeviceTransportIdentifierNotification: the Wi-Fi once more, as xcertplay */
        if (wifi_gated(l) && !l->peer && bt_phone(l, p, n))
            break;
        if (l->refused || !(l->cp->wireless || l->cp->wireless_offer) || l->wifi_after >= 2)
            break;
        ++l->wifi_after;
        wifi_configuration(l);
        break;
    case 0x5001:
        now_playing(l, p, n);
        queue_playing(l, p, n);
        break;
    case 0x4155:
        call_state(l, p, n);
        break;
    case 0x4158:
        communications(l, p, n);
        break;
    case 0x4171:
        lists(l, p, n);
        break;
    case 0xfffa:
        location_asked(l, p, n);
        break;
    case 0xfffc:
        if (l->loc.on)
            say("%s: location: the iPhone stopped asking for the car's position", l->name);
        l->loc.on = 0;
        break;
    default:
        break;
    }
}

static void csm_in(struct link* l, const unsigned char* b, unsigned n)
{
    if (n > sizeof(l->csm) - l->csmn)
        l->csmn = 0;
    memcpy(l->csm + l->csmn, b, n);
    l->csmn += n;
    for (;;) {
        unsigned skip = 0, len;
        while (skip + 1 < l->csmn && !(l->csm[skip] == 0x40 && l->csm[skip + 1] == 0x40))
            ++skip;
        if (skip) {
            memmove(l->csm, l->csm + skip, l->csmn - skip);
            l->csmn -= skip;
        }
        if (l->csmn < 6)
            return;
        len = get16(l->csm + 2);
        if (len < 6) {
            memmove(l->csm, l->csm + 1, --l->csmn);
            continue;
        }
        if (l->csmn < len)
            return;
        on_message(l, get16(l->csm + 4), l->csm + 6, len - 6);
        memmove(l->csm, l->csm + len, l->csmn - len);
        l->csmn -= len;
    }
}

/* our SYN: version 1, 4 outstanding, 65535 bytes, retransmission and acknowledgement timeouts, retransmissions,
 * cumulative acknowledgements, then the sessions: control (10, v2), external accessory (11), file transfer (12, v2).
 * Wired and tunnel: no acknowledgements; Bluetooth: 4000 ms, 500 ms, 4, 3 (xcertplay) */
static int send_syn(struct link* l)
{
    static const unsigned char wired[19] = {1, 4, 0xff, 0xff, 0, 0, 0, 0, 0, 0, 10, 0, 2, 11, 2, 1, 12, 1, 2};
    static const unsigned char bt[19] = {1, 4, 0xff, 0xff, 0x0f, 0xa0, 0x01, 0xf4, 4, 3, 10, 0, 2, 11, 2, 1, 12, 1, 2};
    l->syn_sent++;
    l->syn_at = ms_now();
    return link_packet(l, 0x80, l->sent_seq, 0, l->mode == IAP2_BLUETOOTH ? bt : wired, 19);
}

static void link_in(struct link* l)
{
    for (;;) {
        unsigned skip = 0, len, control, seq, session, pn;
        const unsigned char* pl;
        while (skip + 1 < l->inn && !(l->in[skip] == 0xff && l->in[skip + 1] == 0x5a)) {
            if (l->in[skip] == 0xff && skip + 6 <= l->inn && l->in[skip + 1] == 0x55) {
                skip += 6;   /* the iPhone's marker */
                if (!l->marker_seen) {
                    l->marker_seen = 1;
                    say("%s: the iPhone's marker", l->name);
                    if (l->mode == IAP2_BLUETOOTH && !l->syn_sent)
                        send_syn(l);
                }
                continue;
            }
            ++skip;
        }
        if (skip) {
            memmove(l->in, l->in + skip, l->inn - skip);
            l->inn -= skip;
        }
        if (l->inn < 9)
            return;
        if (csum(l->in, 8) != l->in[8]) {
            memmove(l->in, l->in + 1, --l->inn);
            continue;
        }
        len = get16(l->in + 2);
        control = l->in[4];
        seq = l->in[5];
        session = l->in[7];
        if (len < 9) {
            memmove(l->in, l->in + 1, --l->inn);
            continue;
        }
        if (l->inn < len)
            return;
        pl = l->in + 9;
        pn = len > 9 ? len - 10 : 0;
        if (len > 9 && csum(pl, pn) != pl[pn])
            say("%s: packet %u with a bad payload checksum (ignored)", l->name, seq);
        else if (control & 0x10) {
            say("%s: the iPhone reset the link", l->name);
            l->failed = 1;
        } else {
            if (control & 0x80) {
                if (pn >= 10) {
                    l->peer_window = pl[1] ? pl[1] : 1;
                    l->peer_maxlen = get16(pl + 2);
                    l->peer_acks = pl[9];
                    say("%s: the iPhone's link: %u outstanding, %u bytes, retransmission %u ms, acknowledgement %u ms, "
                        "%u cumulative", l->name, pl[1], l->peer_maxlen, get16(pl + 4), get16(pl + 6), pl[9]);
                }
                l->last_rx = seq;
                l->synced = 1;
                link_packet(l, 0x40, l->sent_seq, 0, 0, 0);
            }
            if (control & 0x40) {
                l->acked = l->in[6];
                if (l->queued)
                    flush(l);
            }
            if ((control & 0x40) && !l->normal && l->synced) {
                l->normal = 1;
                say("%s: link up", l->name);
                cp_step(STEP_IDENTIFY, l->mode == IAP2_WIRED ? "CarPlay: the iPhone is checking the car"
                                                             : "CarPlay: identification and authentication");
            }
            if (control == 0x40 && pn) {
                if (seq == ((l->last_rx + 1) & 0xff)) {
                    l->last_rx = seq;
                    if (session == CONTROL)
                        csm_in(l, pl, pn);
                    else if (session == FILES)
                        queue_file_in(l, pl, pn);
                }
                if (l->peer_acks)
                    link_packet(l, 0x40, l->sent_seq, 0, 0, 0);
            }
        }
        memmove(l->in, l->in + len, l->inn - len);
        l->inn -= len;
    }
}

static volatile int g_bluetooth;   /* its link: 1 = running, 2 = and the only one, the tunnel was not used */

int iap2_run(const struct iap2_io* io, const struct iap2_carplay* cp, int mode)
{
    static const unsigned char marker[6] = {0xff, 0x55, 0x02, 0x00, 0xee, 0x10};
    struct link* l = (struct link*)calloc(1, sizeof(struct link));
    const long long t0 = ms_now();
    int r, unused = 0;
    if (!l)
        return -1;
    l->io = io;
    l->cp = cp;
    l->mode = mode;
    l->name = mode == IAP2_BLUETOOTH ? "iap2-bt" : mode == IAP2_TUNNEL ? "iap2-tunnel" : "iap2";
    /* the tunnel's comes after the screen: not shown (cp_step). Wired: the text of the stage before it again, which
     * also takes the "Trust" question off the page once it was answered */
    cp_step(STEP_LINK, mode == IAP2_WIRED ? "CarPlay: connecting to the iPhone" : "CarPlay: iAP2 link");
    l->sent_seq = l->wire_seq = l->acked = 99;
    l->peer_window = 1;
    l->marker_at = t0;
    l->q.on = location_link(l);   /* the link that stays: the list comes for the whole session */
    if (l->q.on) {
        flag_clear(QUEUE_FILE);   /* of a session that ended without queue_end */
        flag_clear(QUEUE_WAIT);
        unlink(QUEUE_SONG);
        g_np.listed = 0;
    }
    if (wire(l, marker, sizeof(marker)) || (mode != IAP2_BLUETOOTH && send_syn(l))) {
        free(l);
        return -1;
    }
    if (mode == IAP2_BLUETOOTH)
        g_bluetooth = 1;
    while (!g_stop && !l->failed && !usb_gone()) {
        unsigned char b[16384];
        const int n = io->read(io->ctx, b, sizeof(b), (unsigned)location_wait(&l->loc, 300));
        const long long now = ms_now();
        if (n < 0) {
            say("%s: the connection ended", l->name);
            break;
        }
        if (n > 0) {
            if ((unsigned)n > sizeof(l->in) - l->inn)
                l->inn = 0;
            memcpy(l->in + l->inn, b, (unsigned)n);
            l->inn += (unsigned)n;
            link_in(l);
        }
        commands(l);
        queue_step(l, now);
        location_send(l);
        /* nbt_cluster shows the guidance only while nav.state is younger than 15 s; the iPhone sends nothing while
         * nothing changes (standing at a light), so the file is written again every 5 s (car 2026-11-24: the arrow
         * went on and off) */
        if (GUIDING && ms_now() - g_rg.written > 5000)
            nav_write();
        if (l->rg_at && now >= l->rg_at) {
            l->rg_at = 0;
            if (!l->rg_seen && l->authenticated && l->rg_tries < 3) {
                ++l->rg_tries;
                route_guidance_ask(l);
            } else if (!l->rg_seen)
                say("%s: no route guidance from the iPhone on this link", l->name);
        }
        if (l->lists_at && now >= l->lists_at) {
            l->lists_at = 0;
            if (!l->lists_seen) {
                say("%s: no ListUpdate yet: StartListUpdates again", l->name);
                start_lists(l);
            }
        }
        /* the marker once a second until the iPhone's comes: over Bluetooth, and over AirPlay (the iPhone may listen
         * only later; Honda's head unit repeats it once a second over iAPSendMessage, harbour-sailplay PR #1) */
        if (mode != IAP2_WIRED && !l->marker_seen && now - l->marker_at >= 1000) {
            l->marker_at = now;
            wire(l, marker, sizeof(marker));
        }
        if (!l->synced && l->syn_sent && l->syn_sent < 10 &&
            now - l->syn_at > (mode == IAP2_BLUETOOTH ? 1000 : 5000)) {
            send_syn(l);
            say("%s: SYN again", l->name);
        }
        if (!l->identified && now - t0 > 60000) {
            say("%s: no identification within 60 s", l->name);
            if (mode == IAP2_TUNNEL && g_bluetooth)
                g_bluetooth = unused = 2;   /* the iPhone stays there: what that link wrote stays until its own end */
            break;
        }
        if (l->refused && now - l->refused_at >= 1000) {   /* bt_phone: ticked in the menu meanwhile */
            l->refused_at = now;
            if (bt_ticked(l->bt)) {
                say("%s: the iPhone was ticked for wireless: it goes on", l->name);
                l->refused = 0;
                if (mode == IAP2_BLUETOOTH)
                    flag_clear(BT_WAIT_FLAG);
                if (l->start_held_at)
                    l->start_held_at = now, l->start_heard_at = 0;
            }
        }
        /* unticked in the menu while its CarPlay runs: the session ends, as Android Auto's (nbt_native_service.c), and
         * the ticked phones are asked again. aa_bt.c takes away its Bluetooth link only (allexxm2003, issue 249) */
        if (mode == IAP2_TUNNEL && l->peer == 2 && now - l->refused_at >= 1000) {
            l->refused_at = now;
            if (!bt_ticked(l->bt)) {
                say("%s: the iPhone was unticked for wireless: its session ends", l->name);
                wifi_link_session(0);
                g_stop = 1;
            }
        }
        if (l->wifi_asked_at && !l->refused && (l->peer || now - l->wifi_asked_at >= 2000)) {
            if (!l->peer)
                say("%s: no 4e0e 2 s after its 5702: not told apart, taken as ticked", l->name);
            l->wifi_asked_at = 0;
            ++l->wifi_sent;
            wifi_configuration(l);
        }
        if (l->start_held_at && !l->carplay_sent && !l->refused) {
            if (!l->start_heard_at && wifi_link_heard_ms() >= l->start_held_at) {
                l->start_heard_at = now;
                say("%s: the iPhone is on our Wi-Fi (%lld ms after it asked)", l->name, now - l->start_held_at);
            }
            if (!l->start_heard_at && now - l->start_asked_at >= 500) {
                l->start_asked_at = now;
                wifi_link_ask();
            }
            if (iap2_bt_start_now(now, l->start_held_at, l->start_heard_at, wifi_link_lease_ms())) {
                if (!l->start_heard_at)
                    say("%s: the iPhone is not on our Wi-Fi after 15 s: CarPlayStartSession all the same", l->name);
                mdns_reannounce();
                carplay_start(l);
            }
        }
        /* wireless Bluetooth link: if DHCP finished after CarPlayStartSession (car 2026-12-16: iPhone got an IP
         * right after 4301 and never opened port 7000 while /dev/IAP1 stayed open), re-send CarPlayStartSession and
         * re-announce mDNS; give up after 45 s so the session restarts instead of hanging forever */
        if (mode == IAP2_BLUETOOTH && l->carplay_sent) {
            const int act = iap2_bt_start_retry(now, l->carplay_first_at, l->carplay_last_at, wifi_link_lease_ms(),
                                                l->carplay_sent, airplay_sessions());
            if (act == 1) {
                say("%s: no AirPlay connection yet (%lld s after CarPlayStartSession): sending it again", l->name,
                    (now - l->carplay_first_at) / 1000);
                mdns_reannounce();
                carplay_start(l);
            } else if (act < 0) {
                say("%s: no AirPlay connection within %lld s of CarPlayStartSession: restarting", l->name,
                    (now - l->carplay_first_at) / 1000);
                l->start_timed_out = 1;
                break;
            }
        }
    }
    say("%s: over (identification %s, authentication %s, %d CarPlay start(s))", l->name,
        l->identified ? "accepted" : "not accepted", l->authenticated ? "succeeded" : "not succeeded",
        l->carplay_sent);
    if (mode == IAP2_BLUETOOTH ? g_bluetooth == 2 : !unused) {
        flag_clear("/fs/ram3/nbt-aa-media");
        unlink(NAV_STATE);
        g_rg.active = g_rg.guided = 0;
        flag_clear("/fs/ram3/nbt-cp-nowplaying");
        flag_clear("/fs/ram3/nbt-cp-signal");
        flag_clear("/fs/ram3/nbt-cp-call");
        flag_clear("/fs/ram3/nbt-cp-recents");
        flag_clear("/fs/ram3/nbt-cp-favourites");
        memset(&g_rec, 0, sizeof(g_rec));
        memset(&g_fav, 0, sizeof(g_fav));
        g_np.written[0] = 0;
    }
    if (mode == IAP2_BLUETOOTH)
        g_bluetooth = 0;
    /* a phone refused on the car's Bluetooth: no CarPlay coming, start again */
    r = (l->authenticated && !l->start_timed_out && !(l->refused && mode == IAP2_BLUETOOTH)) ? 0 : -1;
    while (l->queued)
        free(l->queue[--l->queued]);
    queue_end(l);
    free(l);
    return r;
}
