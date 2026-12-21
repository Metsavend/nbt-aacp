// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
//
// night_lights.hpp - Color scheme "Automatic (Parking Light) *" (Display, color-scheme "auto-parking", settings.hpp
// kSchemeChoice): the plugin's /fs/ram3/nbt-aa-headlights, which Color scheme's Automatic options follow
// (aa_video_capture.cpp car_night, cp_airplay.c night_wanted, hud_modern_3d.hpp selectTheme: they take "auto-parking"
// as Automatic; '"headlights":' and a digit, 0 = day, anything else = night; nbt_cluster draws again when the file
// changes), with CDS controls.lights' "parking" folded in, so the readers stay as they are and a forced Day / Night
// still wins. Some cars keep controls.headlights 0 with the parking lights on;
// controls.lights '{"lights":{"brights":0,"parking":P,"frontFog":0,"rearFog":0}}' had P 1 with the parking lights and
// with the low beam on one F10 (switch off 0 / parking lights 0 / low beam 1 for headlights, 0 / 1 / 1 for parking).
// The rule car-tested on one F10 (2026-12-19, then a checkbox of its own); with Automatic (Low Beam), the default, the
// plugin writes the file as before and none of this is used. Chosen at the start, the rule can be switched off and on
// again while the plugin runs (rule(): another Color scheme picked since): off, the parking value is kept but not used.
//   parking not known yet (no value, or none with a readable "parking"), or the rule off: the headlights' text as it
//                         came and its '\n', as without the option (only written when a headlights value comes)
//   parking known:        '{"headlights":N}', N = the headlights' number when it is not 0, else 1 with the parking
//                         lights on, else 0 (also when the headlights' value is missing or an error answer)
// Either value may come first. Pure, host-tested (test_night_lights_host.cpp).
#ifndef NBT_NIGHT_LIGHTS_HPP
#define NBT_NIGHT_LIGHTS_HPP

#include <stdio.h>
#include <string.h>

namespace nightlights {

struct Lights {
    char raw[160];    // the last controls.headlights text ("" none yet)
    int headlights;   // its number, -1 none or not readable
    int parking;      // controls.lights' "parking", -1 not known yet
    bool came;        // a controls.headlights value came (raw is it)
    bool on;          // the rule in effect: Color scheme still Automatic (Parking Light)
};

inline void clear(Lights& l) { l.raw[0] = 0; l.headlights = -1; l.parking = -1; l.came = false; l.on = true; }
// the number after "key": in a CDS value ('{"lights":{"brights":0,"parking":1,...}}'), -1 if there is none
inline int field(const char* text, const char* key) {
    if (!text || !key) return -1;
    char k[32];
    const int kn = snprintf(k, sizeof(k), "\"%s\":", key);
    if (kn <= 0 || kn >= (int)sizeof(k)) return -1;
    const char* p = strstr(text, k);
    if (!p) return -1;
    p += kn;
    while (*p == ' ') ++p;
    if (*p < '0' || *p > '9') return -1;
    int n = 0;
    while (*p >= '0' && *p <= '9' && n < 100000) n = n * 10 + (*p++ - '0');
    return n;
}
// a controls.headlights value
inline void headlights(Lights& l, const char* text) {
    snprintf(l.raw, sizeof(l.raw), "%s", text ? text : "");
    l.headlights = field(l.raw, "headlights");
    l.came = true;
}
// a controls.lights value; false: no readable "parking" (nothing changed) or the same as before
inline bool parking(Lights& l, const char* text) {
    const int p = field(text, "parking");
    if (p < 0 || p == l.parking) return false;
    l.parking = p;
    return true;
}
// the Color scheme now (on: still Automatic (Parking Light)); true: the rule changed, the file is due again (written()).
// atStart false (not chosen at the start: controls.lights not subscribed): nothing changes, a change to it waits for the
// next start
inline bool rule(Lights& l, bool atStart, bool on) {
    if (!atStart || on == l.on) return false;
    l.on = on;
    return true;
}
// a value came since clear(): there is a file to write again; none, the readers have no file of this start yet
inline bool written(const Lights& l) { return l.came || l.parking >= 0; }
// what goes into the file, with its '\n'
inline size_t text(const Lights& l, char* out, size_t size) {
    int n;
    out[0] = 0;
    if (!l.on || l.parking < 0)
        n = snprintf(out, size, "%s\n", l.raw);
    else
        n = snprintf(out, size, "{\"headlights\":%d}\n", l.headlights > 0 ? l.headlights : l.parking > 0 ? 1 : 0);
    if (n <= 0) return 0;
    return (size_t)n < size ? (size_t)n : size - 1;
}

}   // namespace nightlights

#endif
