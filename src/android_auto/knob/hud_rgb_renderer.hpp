/* hud_rgb_renderer.hpp - Car-verified 16-colour BMW F11/F15 HUD Vector Theme & Config (0x04/0x05).
 *
 * Car-verified F11 full-colour HUD hardware palette (0x00..0x0F on 0x04/0x05, photo 2026-12-14):
 *   0x04 (also 0x00,0x01,0x0C,0x0F) = Pure bright white
 *   0x02 (also 0x0B)                = Vivid BMW amber-orange
 *   0x05, 0x06                      = Traffic-sign bright red / red-orange
 *   0x03, 0x08                      = Deep dark crimson (opaque dark ink / night 3D shadow)
 *   0x07, 0x0E                      = Light silver-grey (day 3D sculpted bevel)
 *   0x0D                            = Soft cool grey (dimmed inactive lanes, dividers, cross-road shadow)
 *   0x09, 0x0A                      = Black / cutout
 *
 * Theme override file (optional, easy to wire to iDrive Settings later):
 *   /var/opt/hmi/data/rw/NbtAndroidAutoRT/hud-theme
 *     - absent or "day"   -> Modern Day theme (white + silver 3D arrow, grey/amber lanes, red/white signs)
 *     - "night"           -> BMW Amber Night theme (two-tone amber 3D arrow, grey/amber lanes, red/silver signs)
 *     - "auto"            -> Follows /fs/ram3/nbt-aa-headlights & color-scheme automatically
 *     - key=value lines   -> Fine-grained per-element palette overrides (e.g. arrow=2, lane_active=5, etc.)
 */
#ifndef HUD_RGB_RENDERER_HPP
#define HUD_RGB_RENDERER_HPP

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

namespace hudvec {

static const char* const kThemeFile       = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/hud-theme";
static const char* const kColorSchemeFile = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/color-scheme";
static const char* const kHeadlightsFile  = "/fs/ram3/nbt-aa-headlights";

struct Theme {
    const char* name;
    uint8_t arrowMain;      // Foreground 3D arrow body
    uint8_t arrowBevel;     // 3D drop-bevel / edge highlight
    uint8_t crossRoad;      // Subtle intersecting cross-road behind turn arrow
    uint8_t laneActive;     // Recommended lane arrows
    uint8_t laneInactive;   // Non-recommended lane arrows
    uint8_t laneDivider;    // Vertical dashed lane divider ticks
    uint8_t speedRing;      // Outer red ring of speed-limit sign
    uint8_t speedDisc;      // Inner white/silver disc of speed-limit sign
    uint8_t speedInkOuter;  // Proven opaque dark crimson digit stroke
    uint8_t speedInkCore;   // Black inner core stroke
    uint8_t alertRing;      // Outer red triangle of camera/hazard alert
    uint8_t alertFill;      // Inner white/silver triangle fill
    uint8_t alertInk;       // Camera / exclamation glyph ink
};

inline Theme modernDay() {
    Theme t;
    t.name          = "modern-day";
    t.arrowMain     = 0x04;  // Pure bright white top 3D face
    t.arrowBevel    = 0x0D;  // Distinct cool slate-grey 3D extruded underside/wall
    t.crossRoad     = 0x0D;  // Soft cool grey 3D perspective road lines
    t.laneActive    = 0x02;  // Vivid BMW amber-orange
    t.laneInactive  = 0x0D;  // Soft cool grey
    t.laneDivider   = 0x0D;  // Soft cool grey
    t.speedRing     = 0x05;  // Bright traffic-sign red
    t.speedDisc     = 0x04;  // Pure white disc
    t.speedInkOuter = 0x09;  // Car-verified opaque jet-black on F11 HUD
    t.speedInkCore  = 0x09;  // Pure jet-black
    t.alertRing     = 0x05;  // Bright traffic-sign red
    t.alertFill     = 0x04;  // Pure white interior
    t.alertInk      = 0x09;  // Pure jet-black camera icon
    return t;
}

inline Theme amberNight() {
    Theme t;
    t.name          = "amber-night";
    t.arrowMain     = 0x02;  // Vivid BMW amber-orange top 3D face
    t.arrowBevel    = 0x03;  // Deep crimson-amber 3D extruded underside/wall
    t.crossRoad     = 0x0D;  // Soft dimmed grey 3D road lines
    t.laneActive    = 0x02;  // Vivid BMW amber-orange
    t.laneInactive  = 0x0D;  // Soft dimmed grey
    t.laneDivider   = 0x0D;  // Soft dimmed grey
    t.speedRing     = 0x05;  // Traffic-sign red
    t.speedDisc     = 0x07;  // Warm silver-white disc for night comfort
    t.speedInkOuter = 0x09;  // Pure jet-black
    t.speedInkCore  = 0x09;
    t.alertRing     = 0x05;
    t.alertFill     = 0x07;
    t.alertInk      = 0x09;
    return t;
}

inline bool isCarNight() {
    FILE* cf = fopen(kColorSchemeFile, "r");
    if (cf) {
        char b[32] = "";
        if (fgets(b, sizeof(b), cf)) {
            fclose(cf);
            if (!strncmp(b, "night", 5)) return true;
            if (!strncmp(b, "day", 3)) return false;
        } else {
            fclose(cf);
        }
    }
    FILE* hf = fopen(kHeadlightsFile, "r");
    if (!hf) return false;
    char b[96] = "";
    const size_t n = fread(b, 1, sizeof(b) - 1, hf);
    fclose(hf);
    b[n] = 0;
    const char* p = strstr(b, "\"headlights\":");
    if (!p) return false;
    return atoi(p + 13) != 0;
}

inline uint8_t parseCol(const char* v, uint8_t defVal) {
    char* end = 0;
    long c = strtol(v, &end, 0);
    if (end == v || c < 0 || c > 15) return defVal;
    return (uint8_t)c;
}

inline Theme loadTheme() {
    Theme t = modernDay();
    FILE* f = fopen(kThemeFile, "r");
    if (!f) return t;
    char line[96];
    while (fgets(line, sizeof(line), f)) {
        size_t l = strlen(line);
        while (l > 0 && (line[l - 1] == '\n' || line[l - 1] == '\r' || line[l - 1] == ' ')) line[--l] = 0;
        if (l == 0 || line[0] == '#') continue;
        if (!strcmp(line, "night")) t = amberNight();
        else if (!strcmp(line, "day")) t = modernDay();
        else if (!strcmp(line, "auto")) t = isCarNight() ? amberNight() : modernDay();
        else if (!strncmp(line, "arrow=", 6))         t.arrowMain    = parseCol(line + 6, t.arrowMain);
        else if (!strncmp(line, "bevel=", 6))         t.arrowBevel   = parseCol(line + 6, t.arrowBevel);
        else if (!strncmp(line, "crossroad=", 10))    t.crossRoad    = parseCol(line + 10, t.crossRoad);
        else if (!strncmp(line, "lane_active=", 12))  t.laneActive   = parseCol(line + 12, t.laneActive);
        else if (!strncmp(line, "lane_inactive=", 14))t.laneInactive = parseCol(line + 14, t.laneInactive);
        else if (!strncmp(line, "lane_div=", 9))      t.laneDivider  = parseCol(line + 9, t.laneDivider);
        else if (!strncmp(line, "speed_ring=", 11))   t.speedRing    = parseCol(line + 11, t.speedRing);
        else if (!strncmp(line, "speed_disc=", 11))   t.speedDisc    = parseCol(line + 11, t.speedDisc);
        else if (!strncmp(line, "alert_ring=", 11))   t.alertRing    = parseCol(line + 11, t.alertRing);
        else if (!strncmp(line, "alert_fill=", 11))   t.alertFill    = parseCol(line + 11, t.alertFill);
    }
    fclose(f);
    return t;
}

inline int themeKey(const Theme& t) {
    return ((int)t.arrowMain << 16) | ((int)t.arrowBevel << 8) | (int)t.laneActive;
}

} // namespace hudvec

#endif
