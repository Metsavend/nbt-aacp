// hud_modern_3d.hpp - Modern 3D perspective HUD renderer + live HUD top-line formatter
// Ported from PR #73 (Rainer Tok, BMW F11/F15 6WA full-colour windscreen HUD).
// Included by nbt_cluster.cpp after Pt, P(), polyline(), colour(), lineWidth(), clearInst(),
// g_inst, g_item, g_xf, and struct Lane are declared.
#ifndef NBT_HUD_MODERN_3D_HPP
#define NBT_HUD_MODERN_3D_HPP

#include <algorithm>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <unistd.h>
#include <vector>
#include "hud_theme_pack.hpp"

namespace hud3d {

const char* const kModern3dFlag   = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/hud-modern-3d";
const char* const kHudTopModeFile = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/hud-top-mode";
const char* const kColorScheme    = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/color-scheme";
const char* const kHeadlights     = "/fs/ram3/nbt-aa-headlights";
const double kPi = 3.14159265358979323846;

struct Theme {
    uint8_t arrowMain;
    uint8_t arrowBevel;
    uint8_t arrowShadow;
    uint8_t crossRoad;
    uint8_t roadEdge;
    uint8_t laneActive;
    uint8_t laneInactive;
    uint8_t laneDivider;
    uint8_t laneCarpet;
    uint8_t speedRing;
    uint8_t speedDisc;
    uint8_t speedInk;
    uint8_t alertRing;
    uint8_t alertFill;
    uint8_t alertInk;
    bool fillAsphalt;
};

inline Theme modernDay() {
    Theme t;
    t.arrowMain    = 0x04; // pure bright white 3D top face
    t.arrowBevel   = 0x0D; // cool slate-grey 3D extruded underside/wall
    t.arrowShadow  = 0x0D; // drop shadow / asphalt roadbed
    t.crossRoad    = 0x0D; // converging 3D perspective road lines
    t.roadEdge     = 0x0D; // inner curb highlight
    t.laneActive   = 0x02; // vivid BMW amber-orange
    t.laneInactive = 0x0D; // soft cool grey
    t.laneDivider  = 0x0D; // dashed grey lane dividers
    t.laneCarpet   = 0x0D; // active lane guide rail
    t.speedRing    = 0x05; // traffic-sign red
    t.speedDisc    = 0x04; // white disc
    t.speedInk     = 0x09; // opaque jet-black digits
    t.alertRing    = 0x05; // traffic-sign red triangle
    t.alertFill    = 0x04; // white interior
    t.alertInk     = 0x09; // jet-black camera icon
    t.fillAsphalt  = false;
    return t;
}

inline Theme amberNight() {
    Theme t = modernDay();
    t.arrowMain    = 0x02; // BMW amber-orange top 3D face
    t.arrowBevel   = 0x0D; // subtle slate-grey 3D wall
    t.laneActive   = 0x04; // bright white active lane against amber
    return t;
}

inline Theme selectTheme() {
    FILE* f = fopen(kColorScheme, "r");
    if (f) {
        char buf[24] = {0};
        if (fgets(buf, sizeof(buf), f)) {
            fclose(f);
            if (!strncmp(buf, "day", 3)) return modernDay();
            if (!strncmp(buf, "night", 5)) return amberNight();
        } else {
            fclose(f);
        }
    }
    f = fopen(kHeadlights, "r");
    if (f) {
        char buf[64] = {0};
        if (fgets(buf, sizeof(buf), f)) {
            const char* p = strstr(buf, "headlights");
            if (p) {
                while (*p && *p != ':') ++p;
                if (*p == ':' && atoi(p + 1) > 0) { fclose(f); return amberNight(); }
            }
        }
        fclose(f);
    }
    return modernDay();
}

// HUD layout mode from hud-modern-3d: 0=Regular (BMW 6WA), 1=Modern 3D, 2=Street 3D, 3=Sport Hollow, 4=Minimal Bold, 5=Custom Theme Pack
inline int readHudLayout() {
    FILE* f = fopen(kModern3dFlag, "r");
    if (!f) return 0;
    char buf[24] = {0};
    if (!fgets(buf, sizeof(buf), f)) buf[0] = 0;
    fclose(f);
    if (!strncmp(buf, "regular", 7) || buf[0] == '0') return 0;
    if (!strncmp(buf, "street", 6) || buf[0] == '2') return 2;
    if (!strncmp(buf, "hollow", 6) || buf[0] == '3') return 3;
    if (!strncmp(buf, "bold", 4) || buf[0] == '4') return 4;
    if (!strncmp(buf, "custom", 6) || buf[0] == '5') return 5;
    return 1; // "modern", "1", or empty legacy checkbox file
}

// HUD top-line mode from hud-top-mode: 0=street, 1=eta-dist, 2=eta-time, 3=off, 4=time-dist, 5=time-dist-fuel
inline int readTopMode() {
    FILE* f = fopen(kHudTopModeFile, "r");
    if (!f) return 0;
    char buf[32] = {0};
    if (!fgets(buf, sizeof(buf), f)) buf[0] = 0;
    fclose(f);
    if (!strncmp(buf, "time-dist-fuel", 14)) return 5;
    if (!strncmp(buf, "time-dist", 9)) return 4;
    if (!strncmp(buf, "eta-dist", 8)) return 1;
    if (!strncmp(buf, "eta-time", 8) || !strncmp(buf, "eta", 3)) return 2;
    if (!strncmp(buf, "off", 3)) return 3;
    return 0;
}

// Read BMW live fuel range (km) from /fs/ram3/nbt-aa-trip ("sensors.fuel {"fuel":{"range":833,...}}").
// Returns -1.0 if not available yet.
inline double readCarFuelRangeKm() {
    FILE* f = fopen("/fs/ram3/nbt-aa-trip", "r");
    if (!f) return -1.0;
    char line[256];
    double rangeKm = -1.0;
    while (fgets(line, sizeof(line), f)) {
        if (!strncmp(line, "sensors.fuel ", 13)) {
            const char* p = strstr(line, "\"range\":");
            if (p) {
                char* e = 0;
                double v = strtod(p + 8, &e);
                if (e != p + 8 && v >= 0.0 && v < 3000.0) rangeKm = v;
            }
            break;
        }
    }
    fclose(f);
    return rangeKm;
}

inline std::string formatEtaMin(long long sec) {
    if (sec <= 0) return "";
    if (sec < 60) return "<1 min";
    const long long mins = (sec + 30) / 60;
    char b[24];
    if (mins >= 60) snprintf(b, sizeof(b), "%lldh %lldm", mins / 60, mins % 60);
    else snprintf(b, sizeof(b), "%lld min", mins);
    return b;
}

inline std::string formatEtaCompact(long long sec) {
    if (sec <= 0) return "";
    if (sec < 60) return "<1m";
    const long long mins = (sec + 30) / 60;
    char b[24];
    if (mins >= 60) snprintf(b, sizeof(b), "%lldh%02lld", mins / 60, mins % 60);
    else snprintf(b, sizeof(b), "%lldm", mins);
    return b;
}

inline std::string formatTopLine(int mode, const std::string& etaText, long long etaSec,
                                 const std::string& destDist, const std::string& destUnit) {
    if (mode == 3) return "";
    const std::string minStr = formatEtaMin(etaSec);
    if (mode == 2) { // ETA + time (arrival clock + remaining duration)
        if (!etaText.empty() && !minStr.empty()) return etaText + "  " + minStr;
        if (!etaText.empty()) return etaText;
        return minStr;
    }
    if (mode == 5) { // Time + distance + fuel range margin (e.g. "18m 8.6km +140km" or "2h10 290km -50km")
        std::string dd = destDist;
        for (size_t i = 0; i < dd.size(); ++i) if (dd[i] == ',') dd[i] = '.';
        const std::string tStr = formatEtaCompact(etaSec);
        const std::string dStr = (!dd.empty() && !destUnit.empty()) ? (dd + destUnit) : dd;
        std::string fuelStr;
        const double rangeKm = readCarFuelRangeKm();
        if (rangeKm >= 0.0 && !dd.empty()) {
            const double val = atof(dd.c_str());
            const bool imperial = (destUnit == "mi" || destUnit == "ft" || destUnit == "yd");
            double tripInUnit = 0.0;
            if (destUnit == "km") tripInUnit = val;
            else if (destUnit == "m") tripInUnit = val / 1000.0;
            else if (destUnit == "mi") tripInUnit = val;
            else if (destUnit == "ft") tripInUnit = val / 5280.0;
            else if (destUnit == "yd") tripInUnit = val / 1760.0;
            else tripInUnit = val;
            const double rangeInUnit = imperial ? (rangeKm * 0.621371) : rangeKm;
            const long long margin = (long long)floor(rangeInUnit - tripInUnit + 0.5);
            char fb[24];
            snprintf(fb, sizeof(fb), "%s%lld%s", margin >= 0 ? "+" : "", margin, imperial ? "mi" : "km");
            fuelStr = fb;
        }
        std::string out;
        if (!tStr.empty()) out += tStr;
        if (!dStr.empty()) { if (!out.empty()) out += " "; out += dStr; }
        if (!fuelStr.empty()) { if (!out.empty()) out += " "; out += fuelStr; }
        return out;
    }
    if (mode == 4) { // Time + distance (remaining duration + remaining distance)
        std::string dd = destDist;
        for (size_t i = 0; i < dd.size(); ++i) if (dd[i] == ',') dd[i] = '.';
        const std::string distStr = (!dd.empty() && !destUnit.empty()) ? (dd + " " + destUnit) : dd;
        if (!minStr.empty() && !distStr.empty()) return minStr + "  " + distStr;
        if (!distStr.empty()) return distStr;
        return minStr;
    }
    if (mode == 1) { // ETA + distance
        std::string dd = destDist;
        for (size_t i = 0; i < dd.size(); ++i) if (dd[i] == ',') dd[i] = '.';
        const std::string distStr = (!dd.empty() && !destUnit.empty()) ? (dd + " " + destUnit) : dd;
        if (!etaText.empty() && !distStr.empty()) return etaText + "  " + distStr;
        if (!minStr.empty() && !distStr.empty()) return minStr + "  " + distStr;
        if (!distStr.empty()) return distStr;
        return !etaText.empty() ? etaText : minStr;
    }
    return "";
}

struct V { double x, y; };
inline V mkV(double x, double y) { V v; v.x = x; v.y = y; return v; }
inline V normV(V a) { double l = hypot(a.x, a.y); return l > 1e-6 ? mkV(a.x / l, a.y / l) : mkV(0.0, -1.0); }

struct RawCoordsGuard {
    bool prev;
    RawCoordsGuard() : prev(g_xf) { g_xf = false; }
    ~RawCoordsGuard() { g_xf = prev; }
};

inline void drawDisc(double cx, double cy, double r) {
    std::vector<Pt> q;
    for (int i = 0; i < 24; ++i) {
        const double a = i * (2.0 * kPi / 24.0);
        q.push_back(P(cx + sin(a) * r, cy - cos(a) * r));
    }
    polyline(q, 3);
}

inline void drawRect(double x0, double y0, double x1, double y1) {
    std::vector<Pt> q;
    q.push_back(P(x0, y0)); q.push_back(P(x1, y0));
    q.push_back(P(x1, y1)); q.push_back(P(x0, y1));
    polyline(q, 3);
}

inline void strokeSeg(double x0, double y0, double x1, double y1, double halfW) {
    V d = normV(mkV(x1 - x0, y1 - y0));
    V l = mkV(-d.y * halfW, d.x * halfW);
    std::vector<Pt> q;
    q.push_back(P(x0 + l.x, y0 + l.y)); q.push_back(P(x1 + l.x, y1 + l.y));
    q.push_back(P(x1 - l.x, y1 - l.y)); q.push_back(P(x0 - l.x, y0 - l.y));
    polyline(q, 3);
}

inline void drawRoundedChain(const double* pts, int n, double x0, double y0, double sc, double halfW) {
    for (int i = 0; i + 1 < n; ++i) {
        strokeSeg(x0 + pts[i * 2] * sc,     y0 + pts[i * 2 + 1] * sc,
                  x0 + pts[(i + 1) * 2] * sc, y0 + pts[(i + 1) * 2 + 1] * sc, halfW);
    }
}

inline void drawFilledGlyph(char c, double x0, double y0, double sc, double halfW) {
    // Smooth rounded BMW/DIN-style vector digits on a 4 x 8 grid
    static const double d0[] = { 2.0,0.0, 3.3,0.4, 4.0,1.6, 4.0,6.4, 3.3,7.6, 2.0,8.0, 0.7,7.6, 0.0,6.4, 0.0,1.6, 0.7,0.4, 2.0,0.0 };
    static const double d1[] = { 0.8,1.5, 2.3,0.0, 2.3,8.0 };
    static const double d2[] = { 0.2,1.9, 0.9,0.5, 2.1,0.0, 3.4,0.5, 4.0,1.6, 3.8,2.9, 2.7,4.3, 0.1,7.9, 4.0,7.9 };
    static const double d3a[] = { 0.3,1.3, 1.1,0.3, 2.2,0.0, 3.4,0.5, 3.9,1.6, 3.5,2.9, 2.5,3.7, 1.5,3.8 };
    static const double d3b[] = { 2.5,3.7, 3.6,4.5, 4.0,5.8, 3.5,7.3, 2.2,8.0, 0.9,7.6, 0.2,6.6 };
    static const double d4a[] = { 3.2,8.0, 3.2,0.0, 0.0,5.4, 4.1,5.4 };
    static const double d5[] = { 3.8,0.1, 0.7,0.1, 0.4,3.6, 1.5,3.0, 2.8,3.1, 3.8,4.1, 4.0,5.6, 3.5,7.2, 2.2,8.0, 0.9,7.6, 0.2,6.6 };
    static const double d6[] = { 3.6,1.1, 2.6,0.1, 1.4,0.3, 0.4,1.6, 0.0,3.8, 0.1,6.2, 0.9,7.6, 2.1,8.0, 3.4,7.4, 4.0,6.0, 3.7,4.5, 2.7,3.6, 1.4,3.6, 0.3,4.5 };
    static const double d7[] = { 0.1,0.1, 4.0,0.1, 1.4,8.0 };
    static const double d8a[] = { 2.0,3.8, 0.9,3.3, 0.3,2.2, 0.6,0.9, 1.5,0.1, 2.5,0.1, 3.4,0.9, 3.7,2.2, 3.1,3.3, 2.0,3.8 };
    static const double d8b[] = { 2.0,3.8, 3.3,4.4, 4.0,5.7, 3.6,7.2, 2.5,8.0, 1.5,8.0, 0.4,7.2, 0.0,5.7, 0.7,4.4, 2.0,3.8 };
    static const double d9[] = { 0.4,6.9, 1.4,7.9, 2.6,7.7, 3.6,6.4, 4.0,4.2, 3.9,1.8, 3.1,0.4, 1.9,0.0, 0.6,0.6, 0.0,2.0, 0.3,3.5, 1.3,4.4, 2.6,4.4, 3.7,3.5 };

    switch (c) {
        case '0': drawRoundedChain(d0, 11, x0, y0, sc, halfW); break;
        case '1': drawRoundedChain(d1,  3, x0, y0, sc, halfW); break;
        case '2': drawRoundedChain(d2,  9, x0, y0, sc, halfW); break;
        case '3': drawRoundedChain(d3a, 8, x0, y0, sc, halfW); drawRoundedChain(d3b, 7, x0, y0, sc, halfW); break;
        case '4': drawRoundedChain(d4a, 4, x0, y0, sc, halfW); break;
        case '5': drawRoundedChain(d5, 11, x0, y0, sc, halfW); break;
        case '6': drawRoundedChain(d6, 14, x0, y0, sc, halfW); break;
        case '7': drawRoundedChain(d7,  3, x0, y0, sc, halfW); break;
        case '8': drawRoundedChain(d8a,10, x0, y0, sc, halfW); drawRoundedChain(d8b,10, x0, y0, sc, halfW); break;
        case '9': drawRoundedChain(d9, 14, x0, y0, sc, halfW); break;
        default: break;
    }
}

inline void drawSpeedSign(double cx, double cy, double r, int limit, const Theme& th) {
    if (limit <= 0) return;
    RawCoordsGuard raw;
    colour(g_inst, th.speedRing);
    drawDisc(cx, cy, r);
    colour(g_inst, th.speedDisc);
    drawDisc(cx, cy, r * 0.83);

    char num[8]; snprintf(num, sizeof(num), "%d", limit);
    const size_t len = strlen(num);
    const double h = (len >= 3) ? r * 0.74 : r * 0.94;
    const double sc = h / 8.0, dw = 4.0 * sc, gap = sc * (len >= 3 ? 1.25 : 1.65);
    const double hw = std::max(0.55, h * 0.056);
    const double total = len * dw + (len > 1 ? (len - 1) * gap : 0.0);

    colour(g_inst, th.speedInk);
    double x0 = cx - total * 0.5;
    for (size_t k = 0; k < len; ++k, x0 += dw + gap) {
        const double xShift = (num[k] == '1') ? -0.4 * sc : 0.0;
        drawFilledGlyph(num[k], x0 + xShift, cy - h * 0.5, sc, hw);
    }
}

inline void drawCameraAlert(double cx, double cy, double r, const Theme& th) {
    RawCoordsGuard raw;
    colour(g_inst, th.alertRing);
    {
        std::vector<Pt> tri;
        tri.push_back(P(cx, cy - r * 0.96));
        tri.push_back(P(cx + r * 0.98, cy + r * 0.80));
        tri.push_back(P(cx - r * 0.98, cy + r * 0.80));
        polyline(tri, 3);
    }
    colour(g_inst, th.alertFill);
    {
        std::vector<Pt> inner;
        inner.push_back(P(cx, cy - r * 0.46));
        inner.push_back(P(cx + r * 0.62, cy + r * 0.58));
        inner.push_back(P(cx - r * 0.62, cy + r * 0.58));
        polyline(inner, 3);
    }
    colour(g_inst, th.alertInk);
    drawRect(cx - r * 0.25, cy + r * 0.06, cx + r * 0.20, cy + r * 0.37);
    drawRect(cx + r * 0.20, cy + r * 0.12, cx + r * 0.31, cy + r * 0.25);
    drawRect(cx - r * 0.05, cy + r * 0.37, cx + r * 0.05, cy + r * 0.54);
    colour(g_inst, th.alertFill);
    drawRect(cx - r * 0.09, cy + r * 0.15, cx + r * 0.06, cy + r * 0.28);
}

inline V lanePrj3d(double u, double v, double cx, double yBase, double hFull, double dCam) {
    const double p = dCam / (dCam + v);
    const double p1 = dCam / (dCam + 1.0);
    const double yn = (1.0 - p) / (1.0 - p1);
    return mkV(cx + u * p, yBase - yn * hFull);
}

inline void laneQuad3d(double u0a, double u0b, double v0, double u1a, double u1b, double v1,
                       double cx, double yBase, double hFull, double dCam, double ox = 0.0, double oy = 0.0) {
    V a = lanePrj3d(u0a, v0, cx, yBase, hFull, dCam);
    V b = lanePrj3d(u0b, v0, cx, yBase, hFull, dCam);
    V c = lanePrj3d(u1b, v1, cx, yBase, hFull, dCam);
    V d = lanePrj3d(u1a, v1, cx, yBase, hFull, dCam);
    std::vector<Pt> q;
    q.push_back(P(a.x + ox, a.y + oy)); q.push_back(P(b.x + ox, b.y + oy));
    q.push_back(P(c.x + ox, c.y + oy)); q.push_back(P(d.x + ox, d.y + oy));
    polyline(q, 3);
}

inline void drawChevronHead2d(V neckC, V dir, V perp, double headLen, double headHalfW, double sweepBack, double ox = 0.0, double oy = 0.0) {
    V tip = mkV(neckC.x + dir.x * headLen + ox, neckC.y + dir.y * headLen + oy);
    V notch = mkV(neckC.x + dir.x * (headLen * 0.16) + ox, neckC.y + dir.y * (headLen * 0.16) + oy);
    V wingL = mkV(neckC.x - dir.x * sweepBack + perp.x * headHalfW + ox,
                  neckC.y - dir.y * sweepBack + perp.y * headHalfW + oy);
    V wingR = mkV(neckC.x - dir.x * sweepBack - perp.x * headHalfW + ox,
                  neckC.y - dir.y * sweepBack - perp.y * headHalfW + oy);
    V midL  = mkV(neckC.x + dir.x * (headLen * 0.34) + perp.x * (headHalfW * 0.56) + ox,
                  neckC.y + dir.y * (headLen * 0.34) + perp.y * (headHalfW * 0.56) + oy);
    V midR  = mkV(neckC.x + dir.x * (headLen * 0.34) - perp.x * (headHalfW * 0.56) + ox,
                  neckC.y + dir.y * (headLen * 0.34) - perp.y * (headHalfW * 0.56) + oy);
    // Two pure convex quads forming an aerodynamic BMW ID6/ID7 swept chevron head
    std::vector<Pt> qL;
    qL.push_back(P(notch.x, notch.y));
    qL.push_back(P(tip.x, tip.y));
    qL.push_back(P(midL.x, midL.y));
    qL.push_back(P(wingL.x, wingL.y));
    polyline(qL, 3);

    std::vector<Pt> qR;
    qR.push_back(P(notch.x, notch.y));
    qR.push_back(P(wingR.x, wingR.y));
    qR.push_back(P(midR.x, midR.y));
    qR.push_back(P(tip.x, tip.y));
    polyline(qR, 3);
}

inline void drawLanes3d(const std::vector<Lane>& lanes, double xLeft, double xRight,
                        double yBase, double yTop, const Theme& th, int style = 1) {
    if (lanes.empty()) return;
    RawCoordsGuard raw;
    static const double ang[10] = { 0, 0, -45, 45, -90, 90, -135, 135, 0, 0 };
    const size_t cnt = lanes.size() < 5 ? lanes.size() : 5;
    const double hFull = yBase - yTop;
    const bool giant = (hFull > 50.0);
    const double span = xRight - xLeft;
    const double cx = (xLeft + xRight) * 0.5;

    // True 3D perspective ID6/ID7 lane guidance for Modern 3D (style 1) & Street 3D (style 2)
    if (giant && (style == 1 || style == 2)) {
        const bool streetView = (style == 2);
        const double dCam = streetView ? 0.36 : 0.56;

        const double maxLaneU = streetView ? 40.0 : 33.0;
        const double laneU = cnt <= 1 ? maxLaneU : std::min(maxLaneU, (span * 1.04) / (double)cnt);
        const double uStart = -laneU * ((double)cnt - 1.0) * 0.5;
        const double uOuter = laneU * (double)cnt * 0.5 + 3.0;

        // 1. Shaded dark-asphalt 3D highway roadbed (6WB Cluster) + crisp converging curbs
        if (th.fillAsphalt) {
            colour(g_inst, th.arrowShadow);
            laneQuad3d(-uOuter, uOuter, 0.0, -uOuter * 0.96, uOuter * 0.96, 0.97, cx, yBase, hFull, dCam);
        }

        // 2. Active lane ID6 illuminated highlight carpet on the roadbed
        for (size_t i = 0; i < cnt; ++i) {
            if (!lanes[i].take) continue;
            const double ul = uStart + i * laneU;
            const double halfC = laneU * 0.44;
            colour(g_inst, th.laneCarpet);
            laneQuad3d(ul - halfC, ul + halfC, 0.01, ul - halfC * 0.95, ul + halfC * 0.95, 0.95, cx, yBase, hFull, dCam);
        }

        // 3. Outer highway curb rails (metallic silver on 6WB Cluster, sleek bronze/grey on HUD)
        colour(g_inst, th.fillAsphalt ? th.roadEdge : th.crossRoad);
        laneQuad3d(-uOuter - 2.6, -uOuter, 0.0, -uOuter * 0.96 - 2.4, -uOuter * 0.96, 0.97, cx, yBase, hFull, dCam);
        laneQuad3d( uOuter,  uOuter + 2.6, 0.0,  uOuter * 0.96,  uOuter * 0.96 + 2.4, 0.97, cx, yBase, hFull, dCam);

        // 4. Converging 3D dashed lane dividers (3 crisp dashes per divider for fast MOST tx)
        if (cnt >= 2) {
            colour(g_inst, th.fillAsphalt ? th.roadEdge : th.laneDivider);
            static const double dashes[3][2] = { {0.04, 0.22}, {0.36, 0.57}, {0.71, 0.93} };
            for (size_t i = 0; i + 1 < cnt; ++i) {
                const double ud = uStart + (i + 0.5) * laneU;
                for (int k = 0; k < 3; ++k)
                    laneQuad3d(ud - 1.1, ud + 1.1, dashes[k][0], ud - 0.95, ud + 0.95, dashes[k][1], cx, yBase, hFull, dCam);
            }
        }

        // 5. Sculpted 3D swept-chevron lane arrows (tapered ribbon + extruded 3D bevel on active lanes!)
        for (size_t i = 0; i < cnt; ++i) {
            const double ul = uStart + i * laneU;
            const bool take = lanes[i].take;
            const int sh = (lanes[i].shape >= 1 && lanes[i].shape <= 9) ? lanes[i].shape : 1;
            const double hwBot = take ? std::min(6.4, laneU * 0.24) : std::min(4.2, laneU * 0.16);
            const double hwTop = hwBot * 0.78;
            const double hhw   = take ? std::min(13.2, laneU * 0.44) : std::min(8.8, laneU * 0.32);

            for (int pass = (take ? 0 : 1); pass < 2; ++pass) {
                const double ox = (pass == 0) ? 1.4 : 0.0;
                const double oy = (pass == 0) ? (streetView ? 4.6 : 3.6) : 0.0;
                colour(g_inst, pass == 0 ? (th.fillAsphalt ? th.arrowBevel : th.arrowShadow)
                                         : (take ? th.laneActive : th.laneInactive));

                if (sh == 1 || sh == 8 || sh == 9) {
                    const double vStemTop = take ? 0.60 : 0.54;
                    const double vTip     = take ? 0.93 : 0.82;
                    const double vSweep   = take ? 0.48 : 0.44;
                    laneQuad3d(ul - hwBot, ul + hwBot, 0.04, ul - hwTop, ul + hwTop, vStemTop + 0.04, cx, yBase, hFull, dCam, ox, oy);
                    V tip   = lanePrj3d(ul, vTip, cx, yBase, hFull, dCam);
                    V notch = lanePrj3d(ul, vStemTop + 0.05, cx, yBase, hFull, dCam);
                    V wingL = lanePrj3d(ul - hhw, vSweep, cx, yBase, hFull, dCam);
                    V wingR = lanePrj3d(ul + hhw, vSweep, cx, yBase, hFull, dCam);
                    std::vector<Pt> qL;
                    qL.push_back(P(notch.x + ox, notch.y + oy)); qL.push_back(P(tip.x + ox, tip.y + oy));
                    qL.push_back(P(wingL.x + ox, wingL.y + oy));
                    polyline(qL, 3);
                    std::vector<Pt> qR;
                    qR.push_back(P(notch.x + ox, notch.y + oy)); qR.push_back(P(wingR.x + ox, wingR.y + oy));
                    qR.push_back(P(tip.x + ox, tip.y + oy));
                    polyline(qR, 3);
                } else {
                    const double rad = ang[sh] * kPi / 180.0;
                    const double su = sin(rad), cv = cos(rad);
                    const double vKnee = 0.40;
                    laneQuad3d(ul - hwBot, ul + hwBot, 0.04, ul - hwTop, ul + hwTop, vKnee, cx, yBase, hFull, dCam, ox, oy);
                    const double armU = std::min(18.0, laneU * 0.62);
                    const double armV = 0.25;
                    V k0 = lanePrj3d(ul, vKnee, cx, yBase, hFull, dCam);
                    V k1 = lanePrj3d(ul + su * armU, vKnee + cv * armV, cx, yBase, hFull, dCam);
                    const double dx = k1.x - k0.x, dy = k1.y - k0.y;
                    const double len = sqrt(dx * dx + dy * dy);
                    if (len > 0.5) {
                        V dir = mkV(dx / len, dy / len);
                        V perp = mkV(-dir.y, dir.x);
                        const double sw = take ? 3.5 : 2.3;
                        const double hl = take ? 11.5 : 8.0;
                        const double hh = take ? 8.4 : 5.6;
                        strokeSeg(k0.x + ox, k0.y + oy, k1.x + ox + dir.x * 1.5, k1.y + oy + dir.y * 1.5, sw);
                        drawChevronHead2d(k1, dir, perp, hl * 0.80, hh, hl * 0.26, ox, oy);
                    }
                }
            }
        }
        return;
    }

    const double maxStep = giant ? 24.0 : 16.5;
    const double step = cnt <= 1 ? 0.0 : std::min(maxStep, span / (double)(cnt - 1));
    const double x0 = cx - step * (cnt - 1) * 0.5;
    const double sc = std::min(1.75, std::max(1.0, hFull / 42.0));

    if (cnt >= 2) {
        colour(g_inst, th.laneDivider);
        const double dw = giant ? 1.0 : 0.65;
        for (size_t i = 0; i + 1 < cnt; ++i) {
            const double dx = x0 + (i + 0.5) * step;
            if (giant) {
                drawRect(dx - dw, yBase - hFull * 0.88, dx + dw, yBase - hFull * 0.68);
                drawRect(dx - dw, yBase - hFull * 0.54, dx + dw, yBase - hFull * 0.34);
                drawRect(dx - dw, yBase - hFull * 0.20, dx + dw, yBase - hFull * 0.02);
            } else {
                drawRect(dx - dw, yBase - hFull * 0.80, dx + dw, yBase - hFull * 0.50);
                drawRect(dx - dw, yBase - hFull * 0.34, dx + dw, yBase - hFull * 0.06);
            }
        }
    }

    for (size_t i = 0; i < cnt; ++i) {
        const double lx = x0 + i * step;
        const bool take = lanes[i].take;
        const int sh = (lanes[i].shape >= 1 && lanes[i].shape <= 9) ? lanes[i].shape : 1;
        colour(g_inst, take ? th.laneActive : th.laneInactive);

        const double hw = (take ? 2.4 : 1.7) * sc;
        const double hl = (take ? 8.0 : 6.2) * sc;
        const double hhw = (take ? 5.6 : 4.2) * sc;
        const double knee = yBase - hFull * 0.45;
        const double arm = std::min(hFull * 0.36, (step > 0 ? step * 0.44 : 16.0));

        if (sh == 1 || sh == 8 || sh == 9) {
            const double tipY = yTop + (take ? 0.0 : hFull * 0.10);
            drawRect(lx - hw, tipY + hl * 0.85, lx + hw, yBase);
            std::vector<Pt> head;
            head.push_back(P(lx, tipY));
            head.push_back(P(lx + hhw, tipY + hl));
            head.push_back(P(lx - hhw, tipY + hl));
            polyline(head, 3);
        } else {
            const double rad = ang[sh] * kPi / 180.0;
            const double dx = sin(rad), dy = -cos(rad);
            const double tx = lx + dx * arm, ty = knee + dy * arm;
            strokeSeg(lx, yBase, lx, knee, hw);
            strokeSeg(lx, knee, tx, ty, hw);
            const double px = -dy, py = dx;
            std::vector<Pt> head;
            head.push_back(P(tx + dx * hl * 0.65, ty + dy * hl * 0.65));
            head.push_back(P(tx - dx * hl * 0.25 + px * hhw, ty - dy * hl * 0.25 + py * hhw));
            head.push_back(P(tx - dx * hl * 0.25 - px * hhw, ty - dy * hl * 0.25 - py * hhw));
            polyline(head, 3);
        }
    }
}

// 3D perspective road-plane projection (Modern 3D: dCam=0.54 sleek 3:1 depth, Street 3D: deep wide-angle AR dCam=0.33)
inline V proj3d(double u, double v, double cx, double yTop, double yBot, bool streetView = false) {
    const double dCam = streetView ? 0.33 : 0.54;
    const double p = dCam / (dCam + v);
    const double p1 = dCam / (dCam + 1.0);
    const double yn = (1.0 - p) / (1.0 - p1);
    return mkV(cx + u * p, yBot - yn * (yBot - yTop));
}

inline void drawWorldQuad3d(double u0a, double u0b, double v0, double u1a, double u1b, double v1,
                            double cx, double yTop, double yBot, bool streetView = false) {
    V a = proj3d(u0a, v0, cx, yTop, yBot, streetView), b = proj3d(u0b, v0, cx, yTop, yBot, streetView);
    V c = proj3d(u1b, v1, cx, yTop, yBot, streetView), d = proj3d(u1a, v1, cx, yTop, yBot, streetView);
    std::vector<Pt> q;
    q.push_back(P(a.x, a.y)); q.push_back(P(b.x, b.y));
    q.push_back(P(c.x, c.y)); q.push_back(P(d.x, d.y));
    polyline(q, 3);
}

struct Ribbon3d {
    std::vector<V> sideL;
    std::vector<V> sideR;
    V headL[4];
    V headR[4];
    std::vector<V> outline;
    bool ok;
};

inline Ribbon3d buildRibbon3d(const std::vector<V>& wpath, double halfW, double headLenU, double headHalfU,
                              double cx, double yTop, double yBot, bool streetView = false) {
    Ribbon3d rb;
    rb.ok = false;
    const double vToU = streetView ? 115.0 : 82.0;
    std::vector<V> clean;
    for (size_t i = 0; i < wpath.size(); ++i) {
        if (clean.empty() || fabs(wpath[i].x - clean.back().x) > 0.015 || fabs((wpath[i].y - clean.back().y) * vToU) > 0.04)
            clean.push_back(wpath[i]);
    }
    const size_t n = clean.size();
    if (n < 2) return rb;

    std::vector<V> wL, wR;
    for (size_t i = 0; i < n; ++i) {
        // Gentle luxury taper: 16% wider near driver at bottom, narrowing cleanly into the arrowhead neck
        const double tFrac = (double)i / (double)(n - 1);
        const double localHalfW = halfW * (1.14 - 0.22 * tFrac);
        V d1 = i > 0 ? normV(mkV(clean[i].x - clean[i - 1].x, (clean[i].y - clean[i - 1].y) * vToU))
                     : normV(mkV(clean[1].x - clean[0].x, (clean[1].y - clean[0].y) * vToU));
        V d2 = i + 1 < n ? normV(mkV(clean[i + 1].x - clean[i].x, (clean[i + 1].y - clean[i].y) * vToU)) : d1;
        V l1 = mkV(-d1.y, d1.x), l2 = mkV(-d2.y, d2.x);
        V ml = normV(mkV(l1.x + l2.x, l1.y + l2.y));
        double c = ml.x * l1.x + ml.y * l1.y;
        const double minC = streetView ? 0.44 : 0.46;
        if (c < minC) c = minC;
        const double k = localHalfW / c;
        wL.push_back(mkV(clean[i].x + ml.x * k, clean[i].y + (ml.y * k) / vToU));
        wR.push_back(mkV(clean[i].x - ml.x * k, clean[i].y - (ml.y * k) / vToU));
    }

    // Extend stem slightly forward and build aerodynamic BMW ID6/ID7 swept-back barbed chevron in perspective screen space
    // so horizontal 90-deg turns never suffer from radial p(v) wing distortion!
    V dEnd = normV(mkV(clean[n - 1].x - clean[n - 2].x, (clean[n - 1].y - clean[n - 2].y) * vToU));
    V neckBase = clean[n - 1];

    for (size_t i = 0; i < n; ++i) {
        rb.sideL.push_back(proj3d(wL[i].x, wL[i].y, cx, yTop, yBot, streetView));
        rb.sideR.push_back(proj3d(wR[i].x, wR[i].y, cx, yTop, yBot, streetView));
    }

    V pCenter = proj3d(neckBase.x, neckBase.y, cx, yTop, yBot, streetView);
    V pAhead  = proj3d(neckBase.x + dEnd.x * 3.0, neckBase.y + (dEnd.y * 3.0) / vToU, cx, yTop, yBot, streetView);
    V dirS    = normV(mkV(pAhead.x - pCenter.x, pAhead.y - pCenter.y));
    V leftS   = mkV(dirS.y, -dirS.x); // screen-space left normal (+y is down, so (dir.y, -dir.x) aligns with sideL!)

    V rawInL  = rb.sideL.back();
    V rawInR  = rb.sideR.back();
    V pNeck   = mkV(0.5 * (rawInL.x + rawInR.x), 0.5 * (rawInL.y + rawInR.y));
    const double neckSpan = sqrt((rawInL.x - rawInR.x) * (rawInL.x - rawInR.x) +
                                 (rawInL.y - rawInR.y) * (rawInL.y - rawInR.y));
    const double neckHalfPx = std::max(2.4, 0.5 * neckSpan);

    // Proportional ID6/ID7 chevron wings & tip scaled to local projected ribbon neck width
    const double wingRatio  = std::min(2.65, std::max(2.05, headHalfU / std::max(1.0, halfW * 0.92)));
    const double headHalfPx = std::min(22.0, std::max(6.8, neckHalfPx * wingRatio));
    const double headLenPx  = headHalfPx * (1.24 - 0.10 * fabs(dirS.y)); // slight natural perspective foreshortening when pointing up
    const double sweepPx    = headLenPx * 0.28;
    const double notchPx    = headLenPx * 0.18;

    // Square off the ribbon's last corners slightly forward into the chevron notch for a seamless joint
    rb.sideL.back() = mkV(pNeck.x + leftS.x * neckHalfPx + dirS.x * (notchPx * 0.45),
                          pNeck.y + leftS.y * neckHalfPx + dirS.y * (notchPx * 0.45));
    rb.sideR.back() = mkV(pNeck.x - leftS.x * neckHalfPx + dirS.x * (notchPx * 0.45),
                          pNeck.y - leftS.y * neckHalfPx + dirS.y * (notchPx * 0.45));

    V pNotch = mkV(pNeck.x + dirS.x * notchPx, pNeck.y + dirS.y * notchPx);
    V pTip   = mkV(pNeck.x + dirS.x * headLenPx, pNeck.y + dirS.y * headLenPx);
    V pWingL = mkV(pNeck.x - dirS.x * sweepPx + leftS.x * headHalfPx,
                   pNeck.y - dirS.y * sweepPx + leftS.y * headHalfPx);
    V pWingR = mkV(pNeck.x - dirS.x * sweepPx - leftS.x * headHalfPx,
                   pNeck.y - dirS.y * sweepPx - leftS.y * headHalfPx);
    V pInL   = rb.sideL.back();
    V pInR   = rb.sideR.back();

    // Convex quad Left blade & Right blade
    rb.headL[0] = pNotch; rb.headL[1] = pInL;   rb.headL[2] = pWingL; rb.headL[3] = pTip;
    rb.headR[0] = pNotch; rb.headR[1] = pTip;   rb.headR[2] = pWingR; rb.headR[3] = pInR;

    // Clean perimeter outline for Sport Hollow (style 3)
    for (size_t i = 0; i < rb.sideL.size(); ++i) rb.outline.push_back(rb.sideL[i]);
    rb.outline.push_back(pWingL);
    rb.outline.push_back(pTip);
    rb.outline.push_back(pWingR);
    for (size_t i = rb.sideR.size(); i-- > 0;) rb.outline.push_back(rb.sideR[i]);

    rb.ok = true;
    return rb;
}

inline void drawOutlinePoly(const std::vector<V>& poly, uint8_t col, double halfW) {
    if (poly.size() < 3) return;
    colour(g_inst, col);
    for (size_t i = 0; i < poly.size(); ++i) {
        const V& a = poly[i];
        const V& b = poly[(i + 1) % poly.size()];
        strokeSeg(a.x, a.y, b.x, b.y, halfW);
    }
}

inline V shiftPersp(V p, double dxBase, double dzBase, double yTop, double yBot) {
    double t = (yBot > yTop + 1.0) ? ((p.y - yTop) / (yBot - yTop)) : 0.5;
    if (t < 0.0) t = 0.0;
    if (t > 1.0) t = 1.0;
    // Perspective thickness: thicker right in front of the driver, sleek & fine in the distance!
    const double s = 0.40 + 0.68 * t;
    return mkV(p.x + dxBase * s, p.y + dzBase * s);
}

inline void fillQuadV(V a, V b, V c, V d) {
    std::vector<Pt> q;
    q.push_back(P(a.x, a.y)); q.push_back(P(b.x, b.y));
    q.push_back(P(c.x, c.y)); q.push_back(P(d.x, d.y));
    polyline(q, 3);
}

inline void drawRibbonQuads(const Ribbon3d& rb, double dxBase, double dzBase, double yTop, double yBot) {
    for (size_t i = 0; i + 1 < rb.sideL.size(); ++i) {
        fillQuadV(shiftPersp(rb.sideL[i],     dxBase, dzBase, yTop, yBot),
                  shiftPersp(rb.sideL[i + 1], dxBase, dzBase, yTop, yBot),
                  shiftPersp(rb.sideR[i + 1], dxBase, dzBase, yTop, yBot),
                  shiftPersp(rb.sideR[i],     dxBase, dzBase, yTop, yBot));
    }
    fillQuadV(shiftPersp(rb.headL[0], dxBase, dzBase, yTop, yBot),
              shiftPersp(rb.headL[1], dxBase, dzBase, yTop, yBot),
              shiftPersp(rb.headL[2], dxBase, dzBase, yTop, yBot),
              shiftPersp(rb.headL[3], dxBase, dzBase, yTop, yBot));
    fillQuadV(shiftPersp(rb.headR[0], dxBase, dzBase, yTop, yBot),
              shiftPersp(rb.headR[1], dxBase, dzBase, yTop, yBot),
              shiftPersp(rb.headR[2], dxBase, dzBase, yTop, yBot),
              shiftPersp(rb.headR[3], dxBase, dzBase, yTop, yBot));
}

inline void drawRibbon3d(const Ribbon3d& rb, double dxWall, double dzWall, double yTop, double yBot,
                         const Theme& th, int style = 1) {
    if (!rb.ok) return;
    if (style == 3) { // Sport Hollow (M-HUD glowing outline)
        drawOutlinePoly(rb.outline, th.arrowMain, 1.85);
        return;
    }
    if (style == 4) { // Minimal Bold 2D (pure flat high-contrast icon, no 3D bevel)
        colour(g_inst, th.arrowMain);
        drawRibbonQuads(rb, 0.0, 0.0, yTop, yBot);
        return;
    }

    // Layer 1: Perspective-tapered 3D extruded underside + visible outer vertical walls (fast <25-quad MOST path!)
    colour(g_inst, th.arrowBevel);
    drawRibbonQuads(rb, dxWall, dzWall, yTop, yBot);
    for (size_t i = 0; i < rb.outline.size(); ++i) {
        const V& a = rb.outline[i];
        const V& b = rb.outline[(i + 1) % rb.outline.size()];
        V as = shiftPersp(a, dxWall, dzWall, yTop, yBot);
        V bs = shiftPersp(b, dxWall, dzWall, yTop, yBot);
        // Cull back-facing or degenerate micro-walls to keep MOST packet count minimal
        const double area2 = (b.x - a.x) * (as.y - a.y) - (b.y - a.y) * (as.x - a.x);
        if (area2 > 3.0)
            fillQuadV(a, b, bs, as);
    }

    // Layer 2: Pure bright specular top ribbon
    colour(g_inst, th.arrowMain);
    drawRibbonQuads(rb, 0.0, 0.0, yTop, yBot);
}

inline void drawPerspectiveRoad3d(double cx, double yTop, double yBot, bool showCross, double vCross, const Theme& th,
                                  bool streetView = false, double uScale = 1.0) {
    const double uIn  = (streetView ? 51.0 : 34.0) * uScale;
    const double uOut = (streetView ? 55.5 : 37.8) * uScale;
    const double uCrossMax = (streetView ? 128.0 : 78.0) * uScale;
    const double vGap0 = vCross - (streetView ? 0.085 : 0.075);
    const double vGap1 = vCross + (streetView ? 0.085 : 0.075);

    // 1. BMW ID6/ID7 shaded dark-asphalt 3D roadbed surface (on 6WB Cluster; omitted on glass HUD to stay transparent)
    if (th.fillAsphalt) {
        colour(g_inst, th.arrowShadow);
        drawWorldQuad3d(-uIn, uIn, 0.01, -uIn * 0.94, uIn * 0.94, 0.98, cx, yTop, yBot, streetView);
        if (showCross)
            drawWorldQuad3d(-uCrossMax, uCrossMax, vGap0, -uCrossMax, uCrossMax, vGap1, cx, yTop, yBot, streetView);
    }

    // 2. Crisp converging highway curbs + continuing road ahead past intersections
    colour(g_inst, th.fillAsphalt ? th.roadEdge : th.crossRoad);
    if (showCross) {
        drawWorldQuad3d(-uOut, -uIn, 0.01, -uOut * 0.98, -uIn * 0.98, vGap0, cx, yTop, yBot, streetView);
        drawWorldQuad3d( uIn,  uOut, 0.01,  uIn * 0.98,  uOut * 0.98, vGap0, cx, yTop, yBot, streetView);
        drawWorldQuad3d(-uOut * 0.98, -uIn * 0.98, vGap1, -uOut * 0.93, -uIn * 0.93, 0.98, cx, yTop, yBot, streetView);
        drawWorldQuad3d( uIn * 0.98,  uOut * 0.98, vGap1,  uIn * 0.93,  uOut * 0.93, 0.98, cx, yTop, yBot, streetView);
        // Cross-street curb edges branching left & right
        const double cThk = streetView ? 0.022 : 0.020;
        drawWorldQuad3d(-uCrossMax, -uIn * 0.98, vGap0 - cThk, -uCrossMax, -uIn * 0.98, vGap0, cx, yTop, yBot, streetView);
        drawWorldQuad3d(-uCrossMax, -uIn * 0.98, vGap1,        -uCrossMax, -uIn * 0.98, vGap1 + cThk, cx, yTop, yBot, streetView);
        drawWorldQuad3d( uIn * 0.98,  uCrossMax, vGap0 - cThk,  uIn * 0.98,  uCrossMax, vGap0, cx, yTop, yBot, streetView);
        drawWorldQuad3d( uIn * 0.98,  uCrossMax, vGap1,         uIn * 0.98,  uCrossMax, vGap1 + cThk, cx, yTop, yBot, streetView);
    } else {
        drawWorldQuad3d(-uOut, -uIn, 0.01, -uOut * 0.94, -uIn * 0.94, 0.98, cx, yTop, yBot, streetView);
        drawWorldQuad3d( uIn,  uOut, 0.01,  uIn * 0.94,  uOut * 0.94, 0.98, cx, yTop, yBot, streetView);
    }

    // 3. Perspective center road markings (continuing beyond the turn into the horizon!)
    if (streetView || th.fillAsphalt) {
        colour(g_inst, th.laneDivider);
        if (showCross) {
            drawWorldQuad3d(-1.3, 1.3, vGap1 + 0.05, -1.1, 1.1, 0.94, cx, yTop, yBot, streetView);
        } else {
            drawWorldQuad3d(-1.3, 1.3, 0.68, -1.1, 1.1, 0.94, cx, yTop, yBot, streetView);
        }
    }
}

inline int inferRoundaboutExitNum(bool hasAngle, long long angle, const std::string& exits, int exitNum) {
    if (exitNum >= 1 && exitNum <= 9) return exitNum;
    if (!hasAngle) return 0;
    if (!exits.empty()) {
        int count = 0;
        for (size_t i = 0; i < exits.size();) {
            const double a = atof(exits.c_str() + i);
            if (a > 5.0 && a <= (double)angle + 15.0) ++count;
            const size_t e = exits.find(',', i);
            if (e == std::string::npos) break;
            i = e + 1;
        }
        return (count >= 1 && count <= 9) ? count : 0;
    }
    if (angle >= 35 && angle < 135) return 1;
    if (angle >= 135 && angle < 225) return 2;
    if (angle >= 225 && angle < 315) return 3;
    if (angle >= 315) return 4;
    return 0;
}

inline uint8_t resolveLayerColor(const CustomLayer& lay, const Theme& th) {
    if (lay.colorCode >= 0 && lay.colorCode <= 31) return (uint8_t)lay.colorCode;
    if (!strcmp(lay.colorRole, "bevel"))  return th.arrowBevel;
    if (!strcmp(lay.colorRole, "shadow")) return th.arrowShadow;
    if (!strcmp(lay.colorRole, "road"))   return th.crossRoad;
    if (!strcmp(lay.colorRole, "lane"))   return th.laneActive;
    if (!strcmp(lay.colorRole, "speed"))  return th.speedRing;
    if (!strcmp(lay.colorRole, "alert"))  return th.alertRing;
    return th.arrowMain;
}

inline void drawCustomShapeLayers(const std::vector<CustomLayer>& layers, double cx, double yTop, double yBot,
                                  double uScale, const Theme& th) {
    const double hBox = (yBot - yTop) * 0.92;
    const double wBox = hBox * uScale;
    const double x0 = cx - wBox * 0.5;
    const double y0 = (yTop + yBot) * 0.5 - hBox * 0.5;
    for (size_t i = 0; i < layers.size(); ++i) {
        const CustomLayer& lay = layers[i];
        if (lay.pts.size() < (lay.isLine ? 2u : 3u)) continue;
        colour(g_inst, resolveLayerColor(lay, th));
        std::vector<Pt> poly;
        poly.reserve(lay.pts.size());
        for (size_t k = 0; k < lay.pts.size(); ++k) {
            const double px = x0 + (lay.pts[k].first / 100.0) * wBox;
            const double py = y0 + (lay.pts[k].second / 100.0) * hBox;
            poly.push_back(P(px, py));
        }
        polyline(poly, lay.isLine ? 1 : 3);
    }
}

inline void drawManeuver3d(int type, bool hasAngle, long long angle, const std::string& exits, int exitNum,
                           double cx, double yTop, double yBot, const Theme& th, int style = 1, double uScale = 1.0,
                           const CustomThemePack* customPack = 0) {
    RawCoordsGuard raw;
    if (customPack && customPack->loaded) {
        uScale *= customPack->scale;
        std::map< std::string, std::vector<CustomLayer> >::const_iterator bgIt = customPack->shapes.find("background");
        if (bgIt != customPack->shapes.end() && !bgIt->second.empty())
            drawCustomShapeLayers(bgIt->second, cx, yTop, yBot, uScale, th);
        const char* skey = customShapeKeyForType(type);
        std::map< std::string, std::vector<CustomLayer> >::const_iterator it = customPack->shapes.find(skey);
        if (it != customPack->shapes.end() && !it->second.empty()) {
            const bool streetRoad = (style == 2);
            const bool wantRoad = (customPack->showRoad == 1) || (customPack->showRoad < 0 && style != 3 && style != 4);
            if (wantRoad && (bgIt == customPack->shapes.end() || bgIt->second.empty()))
                drawPerspectiveRoad3d(cx, yTop, yBot, false, 0.48, th, streetRoad, uScale);
            drawCustomShapeLayers(it->second, cx, yTop, yBot, uScale, th);
            return;
        }
    }
    const bool streetView = (style == 2);
    const bool hollow = (style == 3);
    const bool bold2d = (style == 4);
    const double dxW = (customPack && customPack->loaded && customPack->hasBevelX) ? customPack->bevelX : (streetView ? 1.6 : 1.7);
    const double dzW = (customPack && customPack->loaded && customPack->hasBevelY) ? customPack->bevelY : (streetView ? 6.8 : 5.2);
    const double boldBoost = bold2d ? 1.22 : 1.0;
    const bool allowRoad = (customPack && customPack->loaded && customPack->showRoad >= 0) ? (customPack->showRoad == 1) : (!hollow && !bold2d);

    // 1. Roundabout: 3D extruded ring + subtle central island + sculpted swept-chevron exit ribbon + centered exit number!
    if ((type >= 32 && type <= 35) || (type >= 43 && type <= 46)) {
        const bool cw = (type == 32 || type == 33 || type == 43 || type == 44); // left-hand traffic (clockwise)
        double exitDeg;
        if (hasAngle && (angle > 0 || !exits.empty())) {
            exitDeg = cw ? (double)angle - 180.0 : 180.0 - (double)angle;
        } else if (exitNum >= 1) {
            // Waze / apps without roundabout exit angle: infer standard 4-way geometry (1=right, 2=straight, 3=left, 4+=U-turn)
            const double stdDeg = (exitNum == 1) ? 90.0 : (exitNum == 2) ? 0.0 : (exitNum == 3) ? -90.0 : -165.0;
            exitDeg = cw ? -stdDeg : stdDeg;
        } else {
            exitDeg = cw ? -90.0 : 90.0;
        }
        const double vc    = streetView ? 0.38 : 0.45;
        const double rInW  = (streetView ? 46.0 : (bold2d ? 33.0 : 31.0)) * uScale;
        const double rOutW = (streetView ? 64.0 : (bold2d ? 47.0 : 44.0)) * uScale;
        const double rMidU = 0.5 * (rInW + rOutW);
        const double rInV  = streetView ? 0.165 : (bold2d ? 0.175 : 0.165);
        const double rOutV = streetView ? 0.245 : (bold2d ? 0.255 : 0.242);
        const double rMidV = 0.5 * (rInV + rOutV);

        if (streetView || th.fillAsphalt) {
            if (th.fillAsphalt) {
                colour(g_inst, th.arrowShadow);
                drawWorldQuad3d(-26.0 * uScale, 26.0 * uScale, 0.0, -21.0 * uScale, 21.0 * uScale, vc - rInV, cx, yTop, yBot, streetView);
            }
            colour(g_inst, th.fillAsphalt ? th.roadEdge : th.crossRoad);
            drawWorldQuad3d(-29.5 * uScale, -26.0 * uScale, 0.0, -23.5 * uScale, -21.0 * uScale, vc - rOutV + 0.02, cx, yTop, yBot, streetView);
            drawWorldQuad3d( 26.0 * uScale,  29.5 * uScale, 0.0,  21.0 * uScale,  23.5 * uScale, vc - rOutV + 0.02, cx, yTop, yBot, streetView);
        }

        // Dimmed side-exit stubs
        if (!exits.empty() && !hollow && !bold2d) {
            colour(g_inst, th.fillAsphalt ? th.roadEdge : th.crossRoad);
            const double stubU = (streetView ? 22.0 : 14.5) * uScale;
            const double stubV = streetView ? 0.15 : 0.13;
            for (size_t i = 0; i < exits.size();) {
                const double d = (180.0 - atof(exits.c_str() + i)) * kPi / 180.0;
                const double su = sin(d), cv = cos(d);
                V p0 = proj3d(su * (rOutW - 1.0), vc + cv * rOutV, cx, yTop, yBot, streetView);
                V p1 = proj3d(su * (rOutW + stubU), vc + cv * (rOutV + stubV), cx, yTop, yBot, streetView);
                strokeSeg(p0.x, p0.y, p1.x, p1.y, streetView ? 2.8 : 2.4);
                const size_t e = exits.find(',', i);
                if (e == std::string::npos) break;
                i = e + 1;
            }
        }

        // Smooth 18-segment roundabout ring constructed out of pure convex quads (fast MOST tx!)
        if (hollow) {
            std::vector<V> rOut, rIn;
            for (int i = 0; i < 18; ++i) {
                const double a = i * (2.0 * kPi / 18.0);
                rOut.push_back(proj3d(sin(a) * rOutW, vc + cos(a) * rOutV, cx, yTop, yBot, false));
                rIn.push_back(proj3d(sin(a) * rInW, vc + cos(a) * rInV, cx, yTop, yBot, false));
            }
            drawOutlinePoly(rOut, th.crossRoad, 1.4);
            drawOutlinePoly(rIn, th.crossRoad, 1.4);
        } else {
            colour(g_inst, th.fillAsphalt ? th.arrowBevel : th.crossRoad);
            for (int i = 0; i < 18; ++i) {
                const double a0 = i * (2.0 * kPi / 18.0), a1 = (i + 1) * (2.0 * kPi / 18.0);
                V o0 = proj3d(sin(a0) * rOutW, vc + cos(a0) * rOutV, cx, yTop, yBot, streetView);
                V o1 = proj3d(sin(a1) * rOutW, vc + cos(a1) * rOutV, cx, yTop, yBot, streetView);
                V i1 = proj3d(sin(a1) * rInW,  vc + cos(a1) * rInV,  cx, yTop, yBot, streetView);
                V i0 = proj3d(sin(a0) * rInW,  vc + cos(a0) * rInV,  cx, yTop, yBot, streetView);
                fillQuadV(o0, o1, i1, i0);
            }
        }

        double startDeg = cw ? -180.0 : 180.0;
        double endDeg = exitDeg;
        if (!cw) {
            while (endDeg > 165.0) endDeg -= 360.0;
            while (endDeg < -195.0) endDeg += 360.0;
        } else {
            while (endDeg < -165.0) endDeg += 360.0;
            while (endDeg > 195.0) endDeg -= 360.0;
        }
        const double sweep = endDeg - startDeg;
        const int steps = std::max(5, (int)(fabs(sweep) / 22.0) + 1);

        std::vector<V> pathW;
        pathW.push_back(mkV(0.0, 0.0));
        for (int i = 0; i <= steps; ++i) {
            const double deg = startDeg + sweep * ((double)i / (double)steps);
            const double r = deg * kPi / 180.0;
            pathW.push_back(mkV(sin(r) * rMidU, vc + cos(r) * rMidV));
        }
        const double er = endDeg * kPi / 180.0;
        const double exitArmU = (streetView ? 14.0 : 10.5) * uScale;
        const double exitArmV = streetView ? 0.11 : 0.105;
        pathW.push_back(mkV(sin(er) * (rOutW + exitArmU), vc + cos(er) * (rOutV + exitArmV)));

        Ribbon3d activeRb = buildRibbon3d(pathW, (streetView ? 8.5 : (bold2d ? 6.6 : 5.8)) * uScale,
                                          (streetView ? 25.0 : (bold2d ? 20.0 : 17.5)) * uScale,
                                          (streetView ? 22.0 : (bold2d ? 18.0 : 15.5)) * uScale,
                                          cx, yTop, yBot, streetView);
        drawRibbon3d(activeRb, dxW, dzW, yTop, yBot, th, style);

        // Centered roundabout exit number (1..9) inside the ring when known
        const int exn = inferRoundaboutExitNum(hasAngle, angle, exits, exitNum);
        if (exn >= 1 && exn <= 9) {
            V center = proj3d(0.0, vc, cx, yTop, yBot, streetView);
            const double sc = bold2d ? 1.45 : 1.28;
            const double dw = 4.0 * sc, dh = 8.0 * sc;
            const double xShift = (exn == 1) ? -0.45 * sc : 0.0;
            colour(g_inst, th.arrowMain);
            drawFilledGlyph((char)('0' + exn), center.x - dw * 0.5 + xShift, center.y - dh * 0.5 + 1.0, sc, bold2d ? 1.1 : 0.98);
        }
        return;
    }

    // 2. Destination flag
    if (type >= 39 && type <= 42) {
        if (allowRoad)
            drawPerspectiveRoad3d(cx, yTop, yBot, false, 0.5, th, streetView, uScale);
        const int startPass = (hollow || bold2d) ? 1 : 0;
        for (int pass = startPass; pass < 2; ++pass) {
            const double ox = pass == 0 ? dxW : 0.0, oy = pass == 0 ? dzW : 0.0;
            colour(g_inst, pass == 0 ? th.arrowBevel : th.arrowMain);
            drawRect(cx - 10.0 + ox, yTop + 6.0 + oy, cx - 5.5 + ox, yBot - 4.0 + oy);
            std::vector<Pt> flag;
            flag.push_back(P(cx - 5.5 + ox, yTop + 6.0 + oy));
            flag.push_back(P(cx + 23.0 + ox, yTop + 16.5 + oy));
            flag.push_back(P(cx - 5.5 + ox, yTop + 27.0 + oy));
            polyline(flag, 3);
        }
        return;
    }

    // 3. U-turn (7-segment smooth arch + pure convex quads = fast MOST tx & zero concave artifacts!)
    if (type == 11 || type == 12) {
        const double s = (type == 11) ? -1.0 : 1.0;
        if (allowRoad)
            drawPerspectiveRoad3d(cx, yTop, yBot, false, 0.5, th, streetView, uScale);
        std::vector<V> wpath;
        const double rU = (streetView ? 28.0 : 20.0) * uScale;
        const double vArch = streetView ? 0.46 : 0.55;
        wpath.push_back(mkV(-s * rU, 0.0));
        wpath.push_back(mkV(-s * rU, vArch));
        for (int k = 1; k <= 7; ++k) {
            const double a = k * (kPi / 7.0);
            wpath.push_back(mkV(-s * cos(a) * rU, vArch + sin(a) * (streetView ? 0.21 : 0.24)));
        }
        wpath.push_back(mkV(s * rU, streetView ? 0.17 : 0.22));
        Ribbon3d rb = buildRibbon3d(wpath, (streetView ? 10.8 : 7.8) * boldBoost * uScale,
                                    (streetView ? 29.0 : 21.0) * boldBoost * uScale,
                                    (streetView ? 25.5 : 19.0) * boldBoost * uScale,
                                    cx, yTop, yBot, streetView);
        drawRibbon3d(rb, dxW, dzW, yTop, yBot, th, style);
        return;
    }

    // 4. Turn & Straight Arrows (ID6/ID7 wide sculptural curve + swept barbed chevron head)
    double angDeg = 0.0;
    switch (type) {
        case 5: case 15: case 23: case 25: case 27: angDeg = -45.0; break;
        case 6: case 16: case 24: case 26: case 28: angDeg =  45.0; break;
        case 7: case 13: case 17: case 19:          angDeg = -90.0; break;
        case 8: case 14: case 18: case 20:          angDeg =  90.0; break;
        case 9:                                     angDeg = -125.0; break;
        case 10:                                    angDeg =  125.0; break;
        default:                                    angDeg = 0.0; break;
    }

    const bool isTurn = fabs(angDeg) > 1.0;
    const double vTurn = streetView ? 0.40 : 0.48;
    if (allowRoad)
        drawPerspectiveRoad3d(cx, yTop, yBot, isTurn && fabs(angDeg) >= 75.0, vTurn, th, streetView, uScale);

    std::vector<V> wpath;
    if (!isTurn) {
        const double v0 = streetView ? 0.02 : 0.0;
        const double v1 = 0.62;
        wpath.push_back(mkV(0.0, v0));
        wpath.push_back(mkV(0.0, v1));
        Ribbon3d rb = buildRibbon3d(wpath, (streetView ? 15.0 : 10.6) * boldBoost * uScale,
                                    (streetView ? 41.0 : 29.0) * boldBoost * uScale,
                                    (streetView ? 37.0 : 26.0) * boldBoost * uScale,
                                    cx, yTop, yBot, streetView);
        drawRibbon3d(rb, dxW, dzW, yTop, yBot, th, style);
    } else {
        const double s = (angDeg < 0.0) ? -1.0 : 1.0;
        const double absA = fabs(angDeg);
        const double aRad = absA * kPi / 180.0;
        const double rU = (streetView ? (absA >= 75.0 ? 27.0 : 19.5) : (absA >= 75.0 ? 18.5 : 13.5)) * uScale;
        const double rV = streetView ? (absA >= 75.0 ? 0.175 : 0.15) : (absA >= 75.0 ? 0.21 : 0.17);
        const double vStartCurve = vTurn - rV;

        const double v0 = streetView ? 0.02 : 0.0;
        wpath.push_back(mkV(0.0, v0));
        wpath.push_back(mkV(0.0, vStartCurve));

        const int cSteps = 6;
        for (int step = 1; step <= cSteps; ++step) {
            const double t = (aRad * step) / (double)cSteps;
            const double u = s * rU * (1.0 - cos(t));
            const double v = vStartCurve + sin(t) * rV;
            wpath.push_back(mkV(u, v));
        }
        V last = wpath.back();
        const double du = sin(angDeg * kPi / 180.0);
        const double dv = cos(angDeg * kPi / 180.0);
        const double armU = (streetView ? (absA >= 75.0 ? 22.0 : 19.0) : (absA >= 75.0 ? 15.5 : 13.5)) * uScale;
        const double armV = streetView ? 0.17 : 0.16;
        wpath.push_back(mkV(last.x + du * armU, last.y + dv * armV));

        const double headSpan = (streetView ? 34.0 : (absA >= 75.0 ? 25.0 : 22.5)) * boldBoost * uScale;
        Ribbon3d rb = buildRibbon3d(wpath, (streetView ? 13.2 : 9.6) * boldBoost * uScale,
                                    (streetView ? 37.0 : 27.0) * boldBoost * uScale, headSpan,
                                    cx, yTop, yBot, streetView);
        drawRibbon3d(rb, dxW, dzW, yTop, yBot, th, style);
    }
}

inline void renderScene(unsigned target, int big, bool hasAngle, long long angle,
                        const std::string& curExits, int exitNum, const std::vector<Lane>& lanes,
                        int speedLimit, bool alert, bool showBigLanes, int style = 1, bool is6wb = false, bool is6wbHud = false,
                        bool isPlain6wa = false, bool customBadges = false,
                        double signX = 120.0, double signY = 54.0, double signR = 22.0,
                        double alertX = 120.0, double alertY = 66.0, double alertR = 18.5) {
    Theme th = selectTheme();
    if (isPlain6wa) {
        // Plain F30/F31/F34/F25 6WA visible hardware palette (verified live via paletteSquares):
        // Only 0x02 (amber/yellow), 0x03 (dark grey), 0x04 (white), 0x0B (bright red) render visibly;
        // 0x05, 0x09, 0x0D are transparent/invisible on F30 6WA.
        th.arrowMain    = 0x04;
        th.arrowBevel   = 0x03;
        th.arrowShadow  = 0x03;
        th.crossRoad    = 0x03;
        th.roadEdge     = 0x03;
        th.laneActive   = 0x02;
        th.laneInactive = 0x03;
        th.laneDivider  = 0x03;
        th.laneCarpet   = 0x03;
        th.speedRing    = 0x0B;
        th.speedDisc    = 0x04;
        th.speedInk     = 0x03;
        th.alertRing    = 0x0B;
        th.alertFill    = 0x04;
        th.alertInk     = 0x03;
        th.fillAsphalt  = false;
    } else if (is6wb) {
        if (!is6wbHud) {
            // 6WB Cluster 5-shade luxury palette (verified live on real 6WB software in NBTemu):
            // 0x04=bright white, 0x02=metallic silver, 0x06=mid slate grey, 0x03=deep charcoal asphalt, 0x0B=BMW orange, 0x09=black
            th.arrowMain    = 0x04;
            th.arrowBevel   = 0x06;
            th.arrowShadow  = 0x03;
            th.crossRoad    = 0x03;
            th.roadEdge     = 0x02;
            th.laneActive   = 0x0B;
            th.laneInactive = 0x02;
            th.laneDivider  = 0x06;
            th.laneCarpet   = 0x06;
            th.speedRing    = 0x0B;
            th.speedDisc    = 0x04;
            th.speedInk     = 0x09;
            th.alertRing    = 0x0B;
            th.alertFill    = 0x04;
            th.alertInk     = 0x09;
            th.fillAsphalt  = true;
        } else {
            // 6WB Windscreen HUD palette:
            // 0x04=bright white, 0x0B=vivid BMW orange, 0x03=dimmed bronze 3D shadow/curbs, 0x09=opaque black
            th.arrowMain    = 0x04;
            th.arrowBevel   = 0x03;
            th.arrowShadow  = 0x03;
            th.crossRoad    = 0x03;
            th.roadEdge     = 0x03;
            th.laneActive   = 0x0B;
            th.laneInactive = 0x04;
            th.laneDivider  = 0x03;
            th.laneCarpet   = 0x03;
            th.speedRing    = 0x05;
            th.speedDisc    = 0x07;
            th.speedInk     = 0x09;
            th.alertRing    = 0x05;
            th.alertFill    = 0x07;
            th.alertInk     = 0x09;
            th.fillAsphalt  = false;
        }
    }
    clearInst(target);
    g_inst = target;
    g_item = 0;

    const CustomThemePack* customPack = 0;
    if (style == 5) {
        const CustomThemePack& cp = getCustomThemePack();
        if (cp.loaded) {
            customPack = &cp;
            style = cp.baseStyle;
            if (cp.col[0]  >= 0) th.arrowMain    = (uint8_t)cp.col[0];
            if (cp.col[1]  >= 0) th.arrowBevel   = (uint8_t)cp.col[1];
            if (cp.col[2]  >= 0) th.arrowShadow  = (uint8_t)cp.col[2];
            if (cp.col[3]  >= 0) th.crossRoad    = (uint8_t)cp.col[3];
            if (cp.col[4]  >= 0) th.roadEdge     = (uint8_t)cp.col[4];
            if (cp.col[5]  >= 0) th.laneActive   = (uint8_t)cp.col[5];
            if (cp.col[6]  >= 0) th.laneInactive = (uint8_t)cp.col[6];
            if (cp.col[7]  >= 0) th.laneDivider  = (uint8_t)cp.col[7];
            if (cp.col[8]  >= 0) th.laneCarpet   = (uint8_t)cp.col[8];
            if (cp.col[9]  >= 0) th.speedRing    = (uint8_t)cp.col[9];
            if (cp.col[10] >= 0) th.speedDisc    = (uint8_t)cp.col[10];
            if (cp.col[11] >= 0) th.speedInk     = (uint8_t)cp.col[11];
            if (cp.col[12] >= 0) th.alertRing    = (uint8_t)cp.col[12];
            if (cp.col[13] >= 0) th.alertFill    = (uint8_t)cp.col[13];
            if (cp.col[14] >= 0) th.alertInk     = (uint8_t)cp.col[14];
            if (cp.fillAsphalt >= 0) th.fillAsphalt = (cp.fillAsphalt == 1);
        } else {
            style = 1; // fallback to Modern 3D if no hud-theme.json uploaded yet
        }
    }
    lineWidth(target, (customPack && customPack->lineW > 0) ? customPack->lineW : 2);

    const bool streetView = (style == 2);
    const bool hasSpeed = speedLimit > 0;
    const bool hasBadges = hasSpeed || alert;
    const bool isRbt = (big >= 32 && big <= 35) || (big >= 43 && big <= 46);
    const double arrowCx = hasBadges ? (isRbt ? 47.0 : 55.0) : 84.0;
    const double uScale = hasBadges ? (isRbt ? (streetView ? 0.58 : 0.68) : (streetView ? 0.68 : 0.78)) : 1.0;

    if (big == -1) {
        /* Speed-limit / alert only (cruising without active route) */
    } else if (showBigLanes && !lanes.empty()) {
        /* Keep main 3D turn arrow in upper area and show compact lane arrows strip neatly underneath */
        drawManeuver3d(big, hasAngle, angle, curExits, exitNum, arrowCx,
                       streetView ? 6.0 : 5.0, 80.0, th, style, uScale * 0.84, customPack);
        const double lHalf = hasBadges ? 43.0 : 66.0;
        const double lLeft = std::max(6.0, arrowCx - lHalf);
        const double lRight = hasBadges ? std::min(94.0, arrowCx + lHalf) : std::min(162.0, arrowCx + lHalf);
        drawLanes3d(lanes, lLeft, lRight, 114.0, 87.0, th, style);
    } else {
        drawManeuver3d(big, hasAngle, angle, curExits, exitNum, arrowCx,
                       streetView ? 12.0 : 8.0, streetView ? 112.0 : 108.0, th, style, uScale, customPack);
    }

    const bool prevTuneXf = g_tuneXf;
    g_tuneXf = false;
    if (customBadges) {
        if (hasSpeed && signR > 0.0) drawSpeedSign(signX, signY, signR, speedLimit, th);
        if (alert && alertR > 0.0) drawCameraAlert(alertX, alertY, alertR, th);
    } else if (hasSpeed && alert) {
        drawSpeedSign(120.0, 24.0, 20.0, speedLimit, th);
        drawCameraAlert(120.0, 66.0, 18.5, th);
    } else if (hasSpeed) {
        drawSpeedSign(120.0, 54.0, 23.5, speedLimit, th);
    } else if (alert) {
        drawCameraAlert(120.0, 54.0, 22.5, th);
    }
    g_tuneXf = prevTuneXf;
}

} // namespace hud3d

#endif
