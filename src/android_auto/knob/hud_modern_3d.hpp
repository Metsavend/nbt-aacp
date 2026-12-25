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

namespace hud3d {

const char* const kModern3dFlag   = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/hud-modern-3d";
const char* const kHudTopModeFile = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/hud-top-mode";
const char* const kColorScheme    = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/color-scheme";
const char* const kHeadlights     = "/fs/ram3/nbt-aa-headlights";
const double kPi = 3.14159265358979323846;

struct Theme {
    uint8_t arrowMain;
    uint8_t arrowBevel;
    uint8_t crossRoad;
    uint8_t laneActive;
    uint8_t laneInactive;
    uint8_t laneDivider;
    uint8_t speedRing;
    uint8_t speedDisc;
    uint8_t speedInk;
    uint8_t alertRing;
    uint8_t alertFill;
    uint8_t alertInk;
};

inline Theme modernDay() {
    Theme t;
    t.arrowMain    = 0x04; // pure bright white 3D top face
    t.arrowBevel   = 0x0D; // cool slate-grey 3D extruded underside/wall
    t.crossRoad    = 0x0D; // converging 3D perspective road lines
    t.laneActive   = 0x02; // vivid BMW amber-orange
    t.laneInactive = 0x0D; // soft cool grey
    t.laneDivider  = 0x0D; // dashed grey lane dividers
    t.speedRing    = 0x05; // traffic-sign red
    t.speedDisc    = 0x04; // white disc
    t.speedInk     = 0x09; // opaque jet-black digits
    t.alertRing    = 0x05; // traffic-sign red triangle
    t.alertFill    = 0x04; // white interior
    t.alertInk     = 0x09; // jet-black camera icon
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

// HUD layout mode from hud-modern-3d: 0=Regular (BMW 6WA), 1=Modern 3D, 2=Street 3D, 3=Sport Hollow, 4=Minimal Bold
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
    if (sec < 0) return "";
    if (sec < 60) return "<1 min";
    const long long mins = (sec + 30) / 60;
    char b[24];
    if (mins >= 60) snprintf(b, sizeof(b), "%lldh %lldm", mins / 60, mins % 60);
    else snprintf(b, sizeof(b), "%lld min", mins);
    return b;
}

inline std::string formatEtaCompact(long long sec) {
    if (sec < 0) return "";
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
    for (int i = 0; i < 18; ++i) {
        const double a = i * (2.0 * kPi / 18.0);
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

    // True 3D perspective lane guidance for Modern 3D (style 1) & Street 3D (style 2)
    if (giant && (style == 1 || style == 2)) {
        const bool streetView = (style == 2);
        const double dCam = streetView ? 0.46 : 0.78;

        const double maxLaneU = streetView ? 30.0 : 25.0;
        const double laneU = cnt <= 1 ? maxLaneU : std::min(maxLaneU, (span * 0.96) / (double)cnt);
        const double uStart = -laneU * ((double)cnt - 1.0) * 0.5;
        const double uOuter = laneU * (double)cnt * 0.5 + 3.0;

        // 1. Converging 3D highway outer edges
        colour(g_inst, th.crossRoad);
        laneQuad3d(-uOuter - 2.6, -uOuter, 0.0, -uOuter - 2.4, -uOuter, 0.96, cx, yBase, hFull, dCam);
        laneQuad3d( uOuter,  uOuter + 2.6, 0.0,  uOuter,  uOuter + 2.4, 0.96, cx, yBase, hFull, dCam);

        // 2. Converging 3D dashed lane dividers
        if (cnt >= 2) {
            colour(g_inst, th.laneDivider);
            static const double dashes[3][2] = { {0.03, 0.17}, {0.31, 0.48}, {0.64, 0.84} };
            for (size_t i = 0; i + 1 < cnt; ++i) {
                const double ud = uStart + (i + 0.5) * laneU;
                for (int k = 0; k < 3; ++k)
                    laneQuad3d(ud - 1.1, ud + 1.1, dashes[k][0], ud - 1.0, ud + 1.0, dashes[k][1], cx, yBase, hFull, dCam);
            }
        }

        // 3. 3D perspective lane arrows (with 3D extruded bevel shadow on active lanes!)
        for (size_t i = 0; i < cnt; ++i) {
            const double ul = uStart + i * laneU;
            const bool take = lanes[i].take;
            const int sh = (lanes[i].shape >= 1 && lanes[i].shape <= 9) ? lanes[i].shape : 1;
            const double hw = take ? std::min(5.2, laneU * 0.23) : std::min(3.6, laneU * 0.16);
            const double hhw = take ? std::min(10.5, laneU * 0.45) : std::min(7.5, laneU * 0.34);

            for (int pass = (take ? 0 : 1); pass < 2; ++pass) {
                const double ox = (pass == 0) ? 1.2 : 0.0;
                const double oy = (pass == 0) ? (streetView ? 4.2 : 3.2) : 0.0;
                colour(g_inst, pass == 0 ? th.arrowBevel : (take ? th.laneActive : th.laneInactive));

                if (sh == 1 || sh == 8 || sh == 9) {
                    const double vStemTop = take ? 0.62 : 0.56;
                    const double vTip = take ? 0.92 : 0.82;
                    laneQuad3d(ul - hw, ul + hw, 0.02, ul - hw, ul + hw, vStemTop, cx, yBase, hFull, dCam, ox, oy);
                    V t0 = lanePrj3d(ul, vTip, cx, yBase, hFull, dCam);
                    V t1 = lanePrj3d(ul + hhw, vStemTop - 0.02, cx, yBase, hFull, dCam);
                    V t2 = lanePrj3d(ul - hhw, vStemTop - 0.02, cx, yBase, hFull, dCam);
                    std::vector<Pt> head;
                    head.push_back(P(t0.x + ox, t0.y + oy));
                    head.push_back(P(t1.x + ox, t1.y + oy));
                    head.push_back(P(t2.x + ox, t2.y + oy));
                    polyline(head, 3);
                } else {
                    const double rad = ang[sh] * kPi / 180.0;
                    const double su = sin(rad), cv = cos(rad);
                    const double vKnee = 0.42;
                    laneQuad3d(ul - hw, ul + hw, 0.02, ul - hw, ul + hw, vKnee, cx, yBase, hFull, dCam, ox, oy);
                    const double armU = std::min(16.0, laneU * 0.68);
                    const double armV = 0.24;
                    V k0 = lanePrj3d(ul, vKnee, cx, yBase, hFull, dCam);
                    V k1 = lanePrj3d(ul + su * armU, vKnee + cv * armV, cx, yBase, hFull, dCam);
                    const double dx = k1.x - k0.x, dy = k1.y - k0.y;
                    const double len = sqrt(dx * dx + dy * dy);
                    if (len > 0.5) {
                        const double ux = dx / len, uy = dy / len;
                        const double px = -uy, py = ux;
                        const double sw = take ? 3.2 : 2.3;
                        const double hl = take ? 9.5 : 7.0;
                        const double hh = take ? 6.8 : 5.0;
                        strokeSeg(k0.x + ox, k0.y + oy, k1.x + ox, k1.y + oy, sw);
                        std::vector<Pt> head;
                        head.push_back(P(k1.x + ox + ux * hl * 0.72, k1.y + oy + uy * hl * 0.72));
                        head.push_back(P(k1.x + ox - ux * hl * 0.22 + px * hh, k1.y + oy - uy * hl * 0.22 + py * hh));
                        head.push_back(P(k1.x + ox - ux * hl * 0.22 - px * hh, k1.y + oy - uy * hl * 0.22 - py * hh));
                        polyline(head, 3);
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

// 3D perspective road-plane projection (Modern 3D: dCam=0.72, Street 3D: deep windscreen AR dCam=0.34)
inline V proj3d(double u, double v, double cx, double yTop, double yBot, bool streetView = false) {
    const double dCam = streetView ? 0.34 : 0.72;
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

inline std::vector<V> buildArrowPoly3d(const std::vector<V>& wpath, double halfW, double headLenU, double headHalfU,
                                       double cx, double yTop, double yBot, bool streetView = false) {
    const double vToU = streetView ? 115.0 : 82.0;
    std::vector<V> clean;
    for (size_t i = 0; i < wpath.size(); ++i) {
        if (clean.empty() || fabs(wpath[i].x - clean.back().x) > 0.02 || fabs((wpath[i].y - clean.back().y) * vToU) > 0.05)
            clean.push_back(wpath[i]);
    }
    const size_t n = clean.size();
    std::vector<V> out;
    if (n < 2) return out;

    std::vector<V> sideL, sideR;
    for (size_t i = 0; i < n; ++i) {
        V d1 = i > 0 ? normV(mkV(clean[i].x - clean[i - 1].x, (clean[i].y - clean[i - 1].y) * vToU))
                     : normV(mkV(clean[1].x - clean[0].x, (clean[1].y - clean[0].y) * vToU));
        V d2 = i + 1 < n ? normV(mkV(clean[i + 1].x - clean[i].x, (clean[i + 1].y - clean[i].y) * vToU)) : d1;
        V l1 = mkV(-d1.y, d1.x), l2 = mkV(-d2.y, d2.x);
        V ml = normV(mkV(l1.x + l2.x, l1.y + l2.y));
        double c = ml.x * l1.x + ml.y * l1.y;
        const double minC = streetView ? 0.42 : 0.45;
        if (c < minC) c = minC;
        const double k = halfW / c;
        sideL.push_back(mkV(clean[i].x + ml.x * k, clean[i].y + (ml.y * k) / vToU));
        sideR.push_back(mkV(clean[i].x - ml.x * k, clean[i].y - (ml.y * k) / vToU));
    }
    V dEnd = normV(mkV(clean[n - 1].x - clean[n - 2].x, (clean[n - 1].y - clean[n - 2].y) * vToU));
    V lEnd = mkV(-dEnd.y, dEnd.x);
    V tipW  = mkV(clean[n - 1].x + dEnd.x * headLenU,  clean[n - 1].y + (dEnd.y * headLenU) / vToU);
    V wingL = mkV(clean[n - 1].x + lEnd.x * headHalfU, clean[n - 1].y + (lEnd.y * headHalfU) / vToU);
    V wingR = mkV(clean[n - 1].x - lEnd.x * headHalfU, clean[n - 1].y - (lEnd.y * headHalfU) / vToU);

    std::vector<V> wpoly;
    for (size_t i = 0; i < sideL.size(); ++i) wpoly.push_back(sideL[i]);
    wpoly.push_back(wingL);
    wpoly.push_back(tipW);
    wpoly.push_back(wingR);
    for (size_t i = sideR.size(); i-- > 0;) wpoly.push_back(sideR[i]);

    for (size_t i = 0; i < wpoly.size(); ++i)
        out.push_back(proj3d(wpoly[i].x, wpoly[i].y, cx, yTop, yBot, streetView));
    return out;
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

inline void drawExtrudedPoly3d(const std::vector<V>& top, double dxWall, double dzWall, uint8_t bevelCol, uint8_t topCol,
                              int style = 1) {
    if (top.size() < 3) return;
    if (style == 3) { // Sport Hollow (M-HUD glowing outline, filled polygons only so 6WA & HUD both render cleanly)
        drawOutlinePoly(top, topCol, 1.85);
        return;
    }
    if (style == 4) { // Minimal Bold 2D (pure flat high-contrast icon, no 3D bevel)
        colour(g_inst, topCol);
        std::vector<Pt> topPts;
        for (size_t i = 0; i < top.size(); ++i)
            topPts.push_back(P(top[i].x, top[i].y));
        polyline(topPts, 3);
        return;
    }
    colour(g_inst, bevelCol);
    std::vector<Pt> botPts;
    for (size_t i = 0; i < top.size(); ++i)
        botPts.push_back(P(top[i].x + dxWall, top[i].y + dzWall));
    polyline(botPts, 3);

    for (size_t i = 0; i < top.size(); ++i) {
        const V& a = top[i];
        const V& b = top[(i + 1) % top.size()];
        const double ex = b.x - a.x, ey = b.y - a.y;
        if (ey * dxWall - ex * dzWall > 1.5) {
            std::vector<Pt> wall;
            wall.push_back(P(a.x, a.y));
            wall.push_back(P(b.x, b.y));
            wall.push_back(P(b.x + dxWall, b.y + dzWall));
            wall.push_back(P(a.x + dxWall, a.y + dzWall));
            polyline(wall, 3);
        }
    }

    colour(g_inst, topCol);
    std::vector<Pt> topPts;
    for (size_t i = 0; i < top.size(); ++i)
        topPts.push_back(P(top[i].x, top[i].y));
    polyline(topPts, 3);
}

inline void drawPerspectiveRoad3d(double cx, double yTop, double yBot, bool showCross, double vCross, uint8_t roadCol,
                                  bool streetView = false, double uScale = 1.0) {
    colour(g_inst, roadCol);
    if (streetView) {
        drawWorldQuad3d(-38.0 * uScale, -32.5 * uScale, 0.0, -38.0 * uScale, -32.5 * uScale, 0.96, cx, yTop, yBot, true);
        drawWorldQuad3d( 32.5 * uScale,  38.0 * uScale, 0.0,  32.5 * uScale,  38.0 * uScale, 0.96, cx, yTop, yBot, true);
        if (showCross) {
            drawWorldQuad3d(-92.0 * uScale, -36.0 * uScale, vCross - 0.06, -92.0 * uScale, -36.0 * uScale, vCross + 0.06, cx, yTop, yBot, true);
            drawWorldQuad3d( 36.0 * uScale,  92.0 * uScale, vCross - 0.06,  36.0 * uScale,  92.0 * uScale, vCross + 0.06, cx, yTop, yBot, true);
        }
        return;
    }
    drawWorldQuad3d(-21.5, -17.5, 0.02, -20.5, -17.0, 0.96, cx, yTop, yBot, false);
    drawWorldQuad3d( 17.5,  21.5, 0.02,  17.0,  20.5, 0.96, cx, yTop, yBot, false);
    if (showCross) {
        drawWorldQuad3d(-52.0, -20.5, vCross - 0.055, -52.0, -20.5, vCross + 0.055, cx, yTop, yBot, false);
        drawWorldQuad3d( 20.5,  52.0, vCross - 0.055,  20.5,  52.0, vCross + 0.055, cx, yTop, yBot, false);
    }
}

inline int inferRoundaboutExitNum(bool hasAngle, long long angle, const std::string& exits, int exitNum) {
    if (exitNum >= 1 && exitNum <= 9) return exitNum;
    if (!hasAngle || exits.empty()) return 0;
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

inline void drawManeuver3d(int type, bool hasAngle, long long angle, const std::string& exits, int exitNum,
                           double cx, double yTop, double yBot, const Theme& th, int style = 1, double uScale = 1.0) {
    RawCoordsGuard raw;
    const bool streetView = (style == 2);
    const bool hollow = (style == 3);
    const bool bold2d = (style == 4);
    const double dxW = streetView ? 1.4 : 1.5;
    const double dzW = streetView ? 6.5 : 4.5;
    const double boldBoost = bold2d ? 1.24 : 1.0;

    // 1. Roundabout: circular dimmed full ring + bright active entry -> arc -> exit arrow + centered exit number!
    if ((type >= 32 && type <= 35) || (type >= 43 && type <= 46)) {
        const bool cw = (type == 32 || type == 33 || type == 43 || type == 44); // left-hand traffic (clockwise)
        double exitDeg = hasAngle ? (cw ? (double)angle - 180.0 : 180.0 - (double)angle) : (cw ? -90.0 : 90.0);
        const double vc    = streetView ? 0.42 : 0.50;
        const double rInW  = (streetView ? 26.0 : (bold2d ? 22.5 : 19.5)) * uScale;
        const double rOutW = (streetView ? 38.0 : (bold2d ? 33.5 : 28.0)) * uScale;
        const double rMidU = 0.5 * (rInW + rOutW);
        const double rInV  = streetView ? 0.14 : (bold2d ? 0.165 : 0.145);
        const double rOutV = streetView ? 0.21 : (bold2d ? 0.245 : 0.215);
        const double rMidV = 0.5 * (rInV + rOutV);

        if (streetView) {
            colour(g_inst, th.crossRoad);
            drawWorldQuad3d(-26.0 * uScale, -21.5 * uScale, 0.0, -20.0 * uScale, -16.5 * uScale, vc - rOutV, cx, yTop, yBot, true);
            drawWorldQuad3d( 21.5 * uScale,  26.0 * uScale, 0.0,  16.5 * uScale,  20.0 * uScale, vc - rOutV, cx, yTop, yBot, true);
        }

        // Dimmed side-exit stubs (omitted in Minimal Bold / Hollow for maximum cleanliness)
        if (!exits.empty() && !hollow && !bold2d) {
            colour(g_inst, th.crossRoad);
            const double stubU = (streetView ? 20.0 : 12.0) * uScale;
            const double stubV = streetView ? 0.15 : 0.12;
            for (size_t i = 0; i < exits.size();) {
                const double d = (180.0 - atof(exits.c_str() + i)) * kPi / 180.0;
                const double su = sin(d), cv = cos(d);
                V p0 = proj3d(su * (rOutW - 1.0), vc + cv * rOutV, cx, yTop, yBot, streetView);
                V p1 = proj3d(su * (rOutW + stubU), vc + cv * (rOutV + stubV), cx, yTop, yBot, streetView);
                strokeSeg(p0.x, p0.y, p1.x, p1.y, streetView ? 2.4 : 2.2);
                const size_t e = exits.find(',', i);
                if (e == std::string::npos) break;
                i = e + 1;
            }
        }

        // Full roundabout ring in dimmed road colour
        if (hollow) {
            std::vector<V> rOut, rIn;
            for (int i = 0; i < 24; ++i) {
                const double a = i * (2.0 * kPi / 24.0);
                rOut.push_back(proj3d(sin(a) * rOutW, vc + cos(a) * rOutV, cx, yTop, yBot, false));
                rIn.push_back(proj3d(sin(a) * rInW, vc + cos(a) * rInV, cx, yTop, yBot, false));
            }
            drawOutlinePoly(rOut, th.crossRoad, 1.4);
            drawOutlinePoly(rIn, th.crossRoad, 1.4);
        } else {
            colour(g_inst, th.crossRoad);
            for (int half = 0; half < 2; ++half) {
                std::vector<Pt> poly;
                for (int i = 0; i <= 12; ++i) {
                    const double a = (half * 12 + i) * (kPi / 12.0);
                    V p = proj3d(sin(a) * rOutW, vc + cos(a) * rOutV, cx, yTop, yBot, streetView);
                    poly.push_back(P(p.x, p.y));
                }
                for (int i = 12; i >= 0; --i) {
                    const double a = (half * 12 + i) * (kPi / 12.0);
                    V p = proj3d(sin(a) * rInW, vc + cos(a) * rInV, cx, yTop, yBot, streetView);
                    poly.push_back(P(p.x, p.y));
                }
                polyline(poly, 3);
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
        const int steps = std::max(4, (int)(fabs(sweep) / 22.0) + 1);

        std::vector<V> pathW;
        pathW.push_back(mkV(0.0, 0.0));
        for (int i = 0; i <= steps; ++i) {
            const double deg = startDeg + sweep * ((double)i / (double)steps);
            const double r = deg * kPi / 180.0;
            pathW.push_back(mkV(sin(r) * rMidU, vc + cos(r) * rMidV));
        }
        const double er = endDeg * kPi / 180.0;
        const double exitArmU = (streetView ? 20.0 : 12.5) * uScale;
        const double exitArmV = streetView ? 0.15 : 0.13;
        pathW.push_back(mkV(sin(er) * (rOutW + exitArmU), vc + cos(er) * (rOutV + exitArmV)));

        std::vector<V> activePoly = buildArrowPoly3d(pathW, (streetView ? 7.2 : (bold2d ? 6.0 : 4.8)) * uScale,
                                                     (streetView ? 21.0 : (bold2d ? 17.0 : 14.0)) * uScale,
                                                     (streetView ? 20.0 : (bold2d ? 16.0 : 13.0)) * uScale,
                                                     cx, yTop, yBot, streetView);
        drawExtrudedPoly3d(activePoly, dxW, dzW, th.arrowBevel, th.arrowMain, style);

        // Centered roundabout exit number (1..9) inside the ring when known
        const int exn = inferRoundaboutExitNum(hasAngle, angle, exits, exitNum);
        if (exn >= 1 && exn <= 9) {
            V center = proj3d(0.0, vc, cx, yTop, yBot, streetView);
            const double sc = bold2d ? 1.45 : 1.25;
            const double dw = 4.0 * sc, dh = 8.0 * sc;
            const double xShift = (exn == 1) ? -0.45 * sc : 0.0;
            colour(g_inst, th.arrowMain);
            drawFilledGlyph((char)('0' + exn), center.x - dw * 0.5 + xShift, center.y - dh * 0.5 + 1.0, sc, bold2d ? 1.1 : 0.95);
        }
        return;
    }

    // 2. Destination flag
    if (type >= 39 && type <= 42) {
        if (!hollow && !bold2d)
            drawPerspectiveRoad3d(cx, yTop, yBot, false, 0.5, th.crossRoad, streetView, uScale);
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

    // 3. U-turn
    if (type == 11 || type == 12) {
        const double s = (type == 11) ? -1.0 : 1.0;
        if (!hollow && !bold2d)
            drawPerspectiveRoad3d(cx, yTop, yBot, false, 0.5, th.crossRoad, streetView, uScale);
        std::vector<V> wpath;
        const double rU = (streetView ? 24.0 : 17.5) * uScale;
        const double vArch = streetView ? 0.48 : 0.58;
        wpath.push_back(mkV(-s * rU, 0.0));
        wpath.push_back(mkV(-s * rU, vArch));
        for (int k = 1; k <= 5; ++k) {
            const double a = k * (kPi / 5.0);
            wpath.push_back(mkV(-s * cos(a) * rU, vArch + sin(a) * (streetView ? 0.20 : 0.24)));
        }
        wpath.push_back(mkV(s * rU, streetView ? 0.16 : 0.22));
        std::vector<V> topPoly = buildArrowPoly3d(wpath, (streetView ? 10.0 : 7.0) * boldBoost * uScale,
                                                  (streetView ? 25.0 : 18.0) * boldBoost * uScale,
                                                  (streetView ? 23.0 : 17.0) * boldBoost * uScale,
                                                  cx, yTop, yBot, streetView);
        drawExtrudedPoly3d(topPoly, dxW, dzW, th.arrowBevel, th.arrowMain, style);
        return;
    }

    // 4. Turn & Straight Arrows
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
    const double vTurn = streetView ? 0.40 : 0.50;
    if (!hollow && !bold2d)
        drawPerspectiveRoad3d(cx, yTop, yBot, isTurn && fabs(angDeg) >= 75.0, vTurn, th.crossRoad, streetView, uScale);

    std::vector<V> wpath;
    if (!isTurn) {
        wpath.push_back(mkV(0.0, streetView ? 0.02 : 0.0));
        wpath.push_back(mkV(0.0, 0.62));
        std::vector<V> topPoly = buildArrowPoly3d(wpath, (streetView ? 13.5 : 9.2) * boldBoost * uScale,
                                                  (streetView ? 36.0 : 24.0) * boldBoost * uScale,
                                                  (streetView ? 34.0 : 22.0) * boldBoost * uScale,
                                                  cx, yTop, yBot, streetView);
        drawExtrudedPoly3d(topPoly, dxW, dzW, th.arrowBevel, th.arrowMain, style);
    } else {
        const double s = (angDeg < 0.0) ? -1.0 : 1.0;
        const double absA = fabs(angDeg);
        const double aRad = absA * kPi / 180.0;
        const double rU = (streetView ? (absA >= 75.0 ? 22.0 : 16.0) : (absA >= 75.0 ? 15.0 : 11.0)) * uScale;
        const double rV = streetView ? (absA >= 75.0 ? 0.16 : 0.14) : (absA >= 75.0 ? 0.20 : 0.16);
        const double vStartCurve = vTurn - rV;

        wpath.push_back(mkV(0.0, streetView ? 0.02 : 0.0));
        wpath.push_back(mkV(0.0, vStartCurve));
        const int cSteps = streetView ? 7 : 6;
        for (int step = 1; step <= cSteps; ++step) {
            const double t = (aRad * step) / (double)cSteps;
            const double u = s * rU * (1.0 - cos(t));
            const double v = vStartCurve + sin(t) * rV;
            wpath.push_back(mkV(u, v));
        }
        V last = wpath.back();
        const double du = sin(angDeg * kPi / 180.0);
        const double dv = cos(angDeg * kPi / 180.0);
        const double armU = (streetView ? (absA >= 75.0 ? 32.0 : 26.0) : (absA >= 75.0 ? 19.0 : 16.0)) * uScale;
        wpath.push_back(mkV(last.x + du * armU, last.y + dv * (streetView ? 0.24 : 0.22)));

        const double headSpan = (streetView ? 29.0 : (absA >= 75.0 ? 21.0 : 19.0)) * boldBoost * uScale;
        std::vector<V> topPoly = buildArrowPoly3d(wpath, (streetView ? 12.0 : 8.4) * boldBoost * uScale,
                                                  (streetView ? 31.0 : 22.0) * boldBoost * uScale, headSpan,
                                                  cx, yTop, yBot, streetView);
        drawExtrudedPoly3d(topPoly, dxW, dzW, th.arrowBevel, th.arrowMain, style);
    }
}

inline void renderScene(unsigned target, int big, bool hasAngle, long long angle,
                        const std::string& curExits, int exitNum, const std::vector<Lane>& lanes,
                        int speedLimit, bool alert, bool showBigLanes, int style = 1, bool is6wb = false) {
    Theme th = selectTheme();
    if (is6wb) {
        // 6WB cluster + 6WB HUD palette (verified via 20-colour NBTemu palette grid):
        // 0x04=bright white (both), 0x0B=vivid BMW orange (BOTH cluster & HUD!),
        // 0x03=dark slate grey (cluster) / dimmed bronze shadow (HUD), 0x09=opaque black
        th.arrowMain    = 0x04;
        th.arrowBevel   = 0x03;
        th.crossRoad    = 0x03;
        th.laneActive   = 0x0B;
        th.laneInactive = 0x04;
        th.laneDivider  = 0x03;
        th.speedRing    = 0x0B;
        th.speedDisc    = 0x04;
        th.speedInk     = 0x09;
        th.alertRing    = 0x0B;
        th.alertFill    = 0x04;
        th.alertInk     = 0x09;
    }
    clearInst(target);
    g_inst = target;
    g_item = 0;
    lineWidth(target, 2);

    const bool streetView = (style == 2);
    const bool hasSpeed = speedLimit > 0;
    const bool hasBadges = hasSpeed || alert;
    const bool manyLanes = showBigLanes && lanes.size() >= 4;
    const double arrowCx = hasBadges ? 58.0 : 84.0;
    const double uScale = (hasBadges && (streetView || style == 4)) ? 0.78 : 1.0;

    if (big == -1) {
        /* Speed-limit / alert only (cruising without active route) */
    } else if (showBigLanes && !lanes.empty()) {
        const double lLeft = 24.0;
        const double lRight = hasBadges ? (manyLanes ? 94.0 : 92.0) : 140.0;
        drawLanes3d(lanes, lLeft, lRight, 110.0, 16.0, th, style);
    } else {
        drawManeuver3d(big, hasAngle, angle, curExits, exitNum, arrowCx,
                       streetView ? 14.0 : 8.0, streetView ? 112.0 : 108.0, th, style, uScale);
    }

    if (hasSpeed && alert) {
        drawSpeedSign(120.0, 27.0, 21.5, speedLimit, th);
        drawCameraAlert(120.0, 85.0, 21.0, th);
    } else if (hasSpeed) {
        drawSpeedSign(120.0, 58.0, 24.5, speedLimit, th);
    } else if (alert) {
        drawCameraAlert(120.0, 59.0, 24.0, th);
    }
}

} // namespace hud3d

#endif
