// hud_theme_pack.hpp - Custom user HUD Theme Pack loader (hud-theme.json) for BMW NBT 6WA/6WB/HUD
// C++98-compatible (QNX 6.5.0 GCC 4.4.2). Zero external dependencies, mtime-cached, strictly bounded.
#ifndef NBT_HUD_THEME_PACK_HPP
#define NBT_HUD_THEME_PACK_HPP

#include <ctype.h>
#include <map>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <sys/stat.h>
#include <utility>
#include <vector>

namespace hud3d {

const char* const kCustomThemeFile = "/var/opt/hmi/data/rw/NbtAndroidAutoRT/hud-theme.json";

struct CustomLayer {
    int colorCode;      // -1 = use colorRole, 0..31 = explicit BMW palette index
    char colorRole[16]; // "main", "bevel", "shadow", "road", "lane", "speed", "alert"
    bool isLine;        // true = open stroke (type 1), false = filled polygon (type 3)
    std::vector< std::pair<double, double> > pts;
};

struct CustomThemePack {
    bool loaded;
    time_t mtime;
    long fsize;
    int baseStyle;      // 1=modern, 2=street, 3=hollow, 4=bold
    int showRoad;       // -1=inherit, 0=hide, 1=show
    double scale;       // 0.5..1.4 (default 1.0)
    int hasBevelX;
    double bevelX;
    int hasBevelY;
    double bevelY;
    int lineW;          // 0=inherit, 1..5
    int col[15];        // -1=inherit, 0..31=override
    int fillAsphalt;    // -1=inherit, 0=false, 1=true
    std::map< std::string, std::vector<CustomLayer> > shapes;

    void reset() {
        loaded = false;
        mtime = 0;
        fsize = -1;
        baseStyle = 1;
        showRoad = -1;
        scale = 1.0;
        hasBevelX = 0;
        bevelX = 1.7;
        hasBevelY = 0;
        bevelY = 5.2;
        lineW = 0;
        for (int i = 0; i < 15; ++i) col[i] = -1;
        fillAsphalt = -1;
        shapes.clear();
    }
};

namespace detail {

inline void skipWs(const char*& p) {
    while (*p && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) ++p;
}

inline bool parseStr(const char*& p, std::string& out) {
    skipWs(p);
    if (*p != '"') return false;
    ++p;
    out.clear();
    while (*p && *p != '"') {
        if (*p == '\\' && p[1]) {
            ++p;
            out.push_back(*p);
        } else {
            out.push_back(*p);
        }
        ++p;
        if (out.size() > 64) break;
    }
    while (*p && *p != '"') ++p;
    if (*p == '"') ++p;
    return true;
}

inline bool parseNum(const char*& p, double& out) {
    skipWs(p);
    char* end = 0;
    double v = strtod(p, &end);
    if (end == p) return false;
    p = end;
    out = v;
    return true;
}

inline bool parseBool(const char*& p, bool& out) {
    skipWs(p);
    if (!strncmp(p, "true", 4)) { p += 4; out = true; return true; }
    if (!strncmp(p, "false", 5)) { p += 5; out = false; return true; }
    return false;
}

inline void skipVal(const char*& p);

inline void skipObj(const char*& p) {
    skipWs(p);
    if (*p != '{') return;
    ++p;
    int depth = 1;
    while (*p && depth > 0) {
        if (*p == '"') {
            std::string dummy;
            parseStr(p, dummy);
        } else if (*p == '{') {
            ++depth; ++p;
        } else if (*p == '}') {
            --depth; ++p;
        } else {
            ++p;
        }
    }
}

inline void skipArr(const char*& p) {
    skipWs(p);
    if (*p != '[') return;
    ++p;
    int depth = 1;
    while (*p && depth > 0) {
        if (*p == '"') {
            std::string dummy;
            parseStr(p, dummy);
        } else if (*p == '[') {
            ++depth; ++p;
        } else if (*p == ']') {
            --depth; ++p;
        } else {
            ++p;
        }
    }
}

inline void skipVal(const char*& p) {
    skipWs(p);
    if (*p == '{') skipObj(p);
    else if (*p == '[') skipArr(p);
    else if (*p == '"') { std::string d; parseStr(p, d); }
    else {
        while (*p && *p != ',' && *p != '}' && *p != ']' && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') ++p;
    }
}

inline int colorKeyIndex(const std::string& k) {
    if (k == "arrowMain")    return 0;
    if (k == "arrowBevel")   return 1;
    if (k == "arrowShadow")  return 2;
    if (k == "crossRoad")    return 3;
    if (k == "roadEdge")     return 4;
    if (k == "laneActive")   return 5;
    if (k == "laneInactive") return 6;
    if (k == "laneDivider")  return 7;
    if (k == "laneCarpet")   return 8;
    if (k == "speedRing")    return 9;
    if (k == "speedDisc")    return 10;
    if (k == "speedInk")     return 11;
    if (k == "alertRing")    return 12;
    if (k == "alertFill")    return 13;
    if (k == "alertInk")     return 14;
    return -1;
}

inline void parseColorsObj(const char*& p, CustomThemePack& pack) {
    skipWs(p);
    if (*p != '{') { skipVal(p); return; }
    ++p;
    while (*p) {
        skipWs(p);
        if (*p == '}') { ++p; break; }
        if (*p == ',') { ++p; continue; }
        std::string key;
        if (!parseStr(p, key)) { skipVal(p); continue; }
        skipWs(p);
        if (*p == ':') ++p;
        if (key == "fillAsphalt") {
            bool b = false;
            if (parseBool(p, b)) pack.fillAsphalt = b ? 1 : 0;
            else skipVal(p);
        } else {
            const int idx = colorKeyIndex(key);
            double v = 0.0;
            if (idx >= 0 && parseNum(p, v)) {
                int iv = (int)v;
                if (iv < 0) iv = 0;
                if (iv > 31) iv = 31;
                pack.col[idx] = iv;
            } else {
                skipVal(p);
            }
        }
    }
}

inline bool parseLayerObj(const char*& p, CustomLayer& out) {
    skipWs(p);
    if (*p != '{') { skipVal(p); return false; }
    ++p;
    out.colorCode = -1;
    strcpy(out.colorRole, "main");
    out.isLine = false;
    out.pts.clear();

    while (*p) {
        skipWs(p);
        if (*p == '}') { ++p; break; }
        if (*p == ',') { ++p; continue; }
        std::string key;
        if (!parseStr(p, key)) { skipVal(p); continue; }
        skipWs(p);
        if (*p == ':') ++p;
        skipWs(p);
        if (key == "color") {
            if (*p == '"') {
                std::string role;
                if (parseStr(p, role)) {
                    strncpy(out.colorRole, role.c_str(), sizeof(out.colorRole) - 1);
                    out.colorRole[sizeof(out.colorRole) - 1] = 0;
                    out.colorCode = -1;
                }
            } else {
                double v = 0.0;
                if (parseNum(p, v)) {
                    int iv = (int)v;
                    if (iv < 0) iv = 0;
                    if (iv > 31) iv = 31;
                    out.colorCode = iv;
                } else skipVal(p);
            }
        } else if (key == "mode") {
            std::string m;
            if (parseStr(p, m)) out.isLine = (m == "line" || m == "stroke");
            else skipVal(p);
        } else if (key == "pts") {
            if (*p == '[') {
                ++p;
                while (*p) {
                    skipWs(p);
                    if (*p == ']') { ++p; break; }
                    if (*p == ',') { ++p; continue; }
                    if (*p == '[') {
                        ++p;
                        double x = 0.0, y = 0.0;
                        bool okX = parseNum(p, x);
                        skipWs(p);
                        if (*p == ',') ++p;
                        bool okY = parseNum(p, y);
                        while (*p && *p != ']') ++p;
                        if (*p == ']') ++p;
                        if (okX && okY && out.pts.size() < 32) {
                            if (x < -20.0) x = -20.0;
                            if (x > 120.0) x = 120.0;
                            if (y < -20.0) y = -20.0;
                            if (y > 120.0) y = 120.0;
                            out.pts.push_back(std::make_pair(x, y));
                        }
                    } else {
                        skipVal(p);
                    }
                }
            } else {
                skipVal(p);
            }
        } else {
            skipVal(p);
        }
    }
    return out.pts.size() >= (out.isLine ? 2u : 3u);
}

inline void parseShapesObj(const char*& p, CustomThemePack& pack) {
    skipWs(p);
    if (*p != '{') { skipVal(p); return; }
    ++p;
    while (*p) {
        skipWs(p);
        if (*p == '}') { ++p; break; }
        if (*p == ',') { ++p; continue; }
        std::string shapeName;
        if (!parseStr(p, shapeName)) { skipVal(p); continue; }
        skipWs(p);
        if (*p == ':') ++p;
        skipWs(p);
        if (*p == '[') {
            ++p;
            std::vector<CustomLayer> layers;
            while (*p) {
                skipWs(p);
                if (*p == ']') { ++p; break; }
                if (*p == ',') { ++p; continue; }
                CustomLayer lay;
                if (parseLayerObj(p, lay) && layers.size() < 24)
                    layers.push_back(lay);
            }
            if (!layers.empty() && pack.shapes.size() < 16)
                pack.shapes[shapeName] = layers;
        } else {
            skipVal(p);
        }
    }
}

} // namespace detail

inline const CustomThemePack& getCustomThemePack() {
    static CustomThemePack cache;
    static bool init = false;
    if (!init) { cache.reset(); init = true; }

    struct stat st;
    if (stat(kCustomThemeFile, &st) != 0 || st.st_size <= 0 || st.st_size > 32768) {
        if (cache.loaded) cache.reset();
        return cache;
    }
    if (cache.loaded && cache.mtime == st.st_mtime && cache.fsize == (long)st.st_size)
        return cache;

    cache.reset();
    FILE* f = fopen(kCustomThemeFile, "rb");
    if (!f) return cache;
    std::vector<char> buf((size_t)st.st_size + 1, 0);
    const size_t n = fread(&buf[0], 1, (size_t)st.st_size, f);
    fclose(f);
    buf[n] = 0;

    const char* p = &buf[0];
    detail::skipWs(p);
    if (*p != '{') return cache;
    ++p;
    while (*p) {
        detail::skipWs(p);
        if (*p == '}') { ++p; break; }
        if (*p == ',') { ++p; continue; }
        std::string key;
        if (!detail::parseStr(p, key)) { detail::skipVal(p); continue; }
        detail::skipWs(p);
        if (*p == ':') ++p;
        detail::skipWs(p);
        if (key == "base") {
            std::string b;
            if (detail::parseStr(p, b)) {
                if (b == "street") cache.baseStyle = 2;
                else if (b == "hollow") cache.baseStyle = 3;
                else if (b == "bold") cache.baseStyle = 4;
                else cache.baseStyle = 1;
            } else detail::skipVal(p);
        } else if (key == "showRoad") {
            bool b = true;
            if (detail::parseBool(p, b)) cache.showRoad = b ? 1 : 0;
            else detail::skipVal(p);
        } else if (key == "hollow") {
            bool b = false;
            if (detail::parseBool(p, b) && b) cache.baseStyle = 3;
        } else if (key == "bold") {
            bool b = false;
            if (detail::parseBool(p, b) && b) cache.baseStyle = 4;
        } else if (key == "scale") {
            double v = 1.0;
            if (detail::parseNum(p, v)) {
                if (v < 0.5) v = 0.5;
                if (v > 1.4) v = 1.4;
                cache.scale = v;
            } else detail::skipVal(p);
        } else if (key == "bevelX") {
            double v = 1.7;
            if (detail::parseNum(p, v)) {
                if (v < -8.0) v = -8.0;
                if (v > 8.0) v = 8.0;
                cache.hasBevelX = 1;
                cache.bevelX = v;
            } else detail::skipVal(p);
        } else if (key == "bevelY") {
            double v = 5.2;
            if (detail::parseNum(p, v)) {
                if (v < 0.0) v = 0.0;
                if (v > 12.0) v = 12.0;
                cache.hasBevelY = 1;
                cache.bevelY = v;
            } else detail::skipVal(p);
        } else if (key == "lineWidth") {
            double v = 2.0;
            if (detail::parseNum(p, v)) {
                int iv = (int)v;
                if (iv < 1) iv = 1;
                if (iv > 5) iv = 5;
                cache.lineW = iv;
            } else detail::skipVal(p);
        } else if (key == "colors") {
            detail::parseColorsObj(p, cache);
        } else if (key == "shapes") {
            detail::parseShapesObj(p, cache);
        } else {
            detail::skipVal(p);
        }
    }
    cache.mtime = st.st_mtime;
    cache.fsize = (long)st.st_size;
    cache.loaded = true;
    return cache;
}

inline const char* customShapeKeyForType(int type) {
    if ((type >= 32 && type <= 35) || (type >= 43 && type <= 46)) return "roundabout";
    if (type >= 39 && type <= 42) return "destination";
    if (type == 11) return "uturn_left";
    if (type == 12) return "uturn_right";
    switch (type) {
        case 5: case 15: case 23: case 25: case 27: return "slight_left";
        case 6: case 16: case 24: case 26: case 28: return "slight_right";
        case 7: case 13: case 17: case 19:          return "left";
        case 8: case 14: case 18: case 20:          return "right";
        case 9:                                     return "sharp_left";
        case 10:                                    return "sharp_right";
        default:                                    return "straight";
    }
}

} // namespace hud3d

#endif
