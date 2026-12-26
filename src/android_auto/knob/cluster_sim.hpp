#pragma once
// Live MOST graphics recorder for the WebUI Cluster & HUD Simulator.
// Captures the exact vector primitives (0x204/0x20E/0x210/0x218/0x219/0x21B/0x21D/0x220/0x227)
// sent by nbt_cluster to both the Cluster (term 0) and HUD (term 1) terminals, and writes a
// compact JSON snapshot to /fs/ram3/nbt-cluster-sim.json only when the frame changes.
// C++98 compatible (QNX 6.5.0 GCC 4.4.2).

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

namespace csim {

static const char* const kSimFile = "/fs/ram3/nbt-cluster-sim.json";
static const char* const kSimTmp  = "/fs/ram3/nbt-cluster-sim.tmp";

struct Shape {
    uint8_t type;      // 2 = stroke (or 1-pt circle), 3 = filled polygon
    uint8_t fc;        // fill colour index (0x21B)
    uint8_t lc;        // line colour index (0x218)
    uint8_t lw;        // line width (0x219)
    std::vector<int16_t> pts; // flat [x0, y0, x1, y1, ...]
};

struct Inst {
    bool vis;
    bool touched;
    uint8_t fc, lc, lw;
    int barVal;
    bool hasBar;
    std::string text;
    std::vector<Shape> shapes;
    Inst() : vis(false), touched(false), fc(0x04), lc(0x04), lw(1), barVal(0), hasBar(false) {}
};

struct State {
    Inst term[2][64];  // [0]=cluster, [1]=hud; instances 0..63
    std::string hw;
    bool hasHud;
    int hudLayout;
    int navW, navH;
    unsigned seq;
    bool dirty;
    long long lastFlushMs;
    State() : hw("6wb"), hasHud(false), hudLayout(0), navW(0), navH(0), seq(0), dirty(false), lastFlushMs(0) {}
};

inline State& st() {
    static State s;
    return s;
}

inline void setMeta(const char* hw, bool hasHud, int hudLayout, int navW, int navH) {
    State& s = st();
    std::string nhw = hw ? hw : "6wb";
    if (s.hw != nhw || s.hasHud != hasHud || s.hudLayout != hudLayout || s.navW != navW || s.navH != navH) {
        s.hw = nhw;
        s.hasHud = hasHud;
        s.hudLayout = hudLayout;
        s.navW = navW;
        s.navH = navH;
        s.dirty = true;
    }
}

inline std::string decodeText(const std::vector<uint8_t>& d) {
    if (d.size() < 3) return "";
    const uint8_t enc = d[2];
    std::string out;
    if (enc == 1) { // Latin-1 -> UTF-8
        for (size_t i = 3; i < d.size() && d[i] != 0; ++i) {
            const uint8_t c = d[i];
            if (c < 0x80) out.push_back((char)c);
            else {
                out.push_back((char)(0xC0 | (c >> 6)));
                out.push_back((char)(0x80 | (c & 0x3F)));
            }
        }
    } else if (enc == 0) { // UTF-16BE -> UTF-8
        for (size_t i = 3; i + 1 < d.size(); i += 2) {
            const unsigned cp = ((unsigned)d[i] << 8) | d[i + 1];
            if (cp == 0) break;
            if (cp < 0x80) out.push_back((char)cp);
            else if (cp < 0x800) {
                out.push_back((char)(0xC0 | (cp >> 6)));
                out.push_back((char)(0x80 | (cp & 0x3F)));
            } else {
                out.push_back((char)(0xE0 | (cp >> 12)));
                out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
                out.push_back((char)(0x80 | (cp & 0x3F)));
            }
        }
    }
    return out;
}

inline void record(bool hud, uint16_t fkt, const std::vector<uint8_t>& d) {
    if (d.size() < 2) return;
    const unsigned inst = ((unsigned)d[0] << 8) | d[1];
    if (inst >= 64) return;
    State& s = st();
    Inst& in = s.term[hud ? 1 : 0][inst];
    switch (fkt) {
        case 0x204: // visible
            if (d.size() >= 3) {
                in.vis = (d[2] != 0);
                in.touched = true;
                s.dirty = true;
            }
            break;
        case 0x20E: // swapInst(old, new)
            if (d.size() >= 4) {
                const unsigned nw = ((unsigned)d[2] << 8) | d[3];
                in.vis = false;
                in.touched = true;
                if (nw < 64) {
                    s.term[hud ? 1 : 0][nw].vis = true;
                    s.term[hud ? 1 : 0][nw].touched = true;
                }
                s.dirty = true;
            }
            break;
        case 0x220: // clearInst
            in.shapes.clear();
            in.touched = true;
            s.dirty = true;
            break;
        case 0x21B: // fillColour
            if (d.size() >= 3) in.fc = d[2];
            break;
        case 0x218: // lineColour
            if (d.size() >= 3) in.lc = d[2];
            break;
        case 0x219: // lineWidth
            if (d.size() >= 3) in.lw = d[2];
            break;
        case 0x210: // text
            in.text = decodeText(d);
            in.touched = true;
            s.dirty = true;
            break;
        case 0x227: // bar
            if (d.size() >= 6) {
                in.barVal = ((int)d[4] << 8) | (int)d[5];
                in.hasBar = true;
                in.touched = true;
                s.dirty = true;
            }
            break;
        case 0x21D: // polyline / polygon
            if (d.size() >= 6 && in.shapes.size() < 256) {
                Shape sh;
                sh.type = d[4];
                sh.fc = in.fc;
                sh.lc = in.lc;
                sh.lw = in.lw;
                const size_t n = d[5];
                sh.pts.reserve(n * 2);
                for (size_t i = 0; i < n && 6 + i * 4 + 3 < d.size(); ++i) {
                    const size_t at = 6 + i * 4;
                    sh.pts.push_back((int16_t)(((unsigned)d[at] << 8) | d[at + 1]));
                    sh.pts.push_back((int16_t)(((unsigned)d[at + 2] << 8) | d[at + 3]));
                }
                in.shapes.push_back(sh);
                in.touched = true;
                s.dirty = true;
            }
            break;
        default:
            break;
    }
}

inline void jsonEsc(std::string& out, const std::string& v) {
    out.push_back('"');
    for (size_t i = 0; i < v.size(); ++i) {
        const unsigned char c = (unsigned char)v[i];
        if (c == '"' || c == '\\') { out.push_back('\\'); out.push_back((char)c); }
        else if (c < 0x20) {
            char b[8]; snprintf(b, sizeof(b), "\\u%04x", c); out += b;
        } else out.push_back((char)c);
    }
    out.push_back('"');
}

inline void dumpTerm(std::string& out, const Inst* arr) {
    out += "{";
    bool first = true;
    char b[64];
    for (int i = 0; i < 64; ++i) {
        const Inst& in = arr[i];
        if (!in.touched) continue;
        if (!in.vis && in.shapes.empty() && in.text.empty() && !in.hasBar) continue;
        if (!first) out += ",";
        first = false;
        snprintf(b, sizeof(b), "\"%d\":{\"v\":%d", i, in.vis ? 1 : 0);
        out += b;
        if (!in.text.empty()) {
            out += ",\"t\":";
            jsonEsc(out, in.text);
        }
        if (in.hasBar) {
            snprintf(b, sizeof(b), ",\"b\":%d", in.barVal);
            out += b;
        }
        if (!in.shapes.empty()) {
            out += ",\"s\":[";
            for (size_t j = 0; j < in.shapes.size(); ++j) {
                const Shape& sh = in.shapes[j];
                if (j) out += ",";
                snprintf(b, sizeof(b), "[%u,%u,%u,%u,[", (unsigned)sh.type, (unsigned)sh.fc, (unsigned)sh.lc, (unsigned)sh.lw);
                out += b;
                for (size_t k = 0; k < sh.pts.size(); ++k) {
                    if (k) out.push_back(',');
                    snprintf(b, sizeof(b), "%d", (int)sh.pts[k]);
                    out += b;
                }
                out += "]]";
            }
            out += "]";
        }
        out += "}";
    }
    out += "}";
}

inline void flush(long long nowMs, bool force = false) {
    State& s = st();
    if (!s.dirty) return;
    if (!force && nowMs - s.lastFlushMs < 200) return;
    s.dirty = false;
    s.lastFlushMs = nowMs;
    ++s.seq;
    std::string out;
    out.reserve(4096);
    char hdr[160];
    snprintf(hdr, sizeof(hdr), "{\"seq\":%u,\"hw\":\"%s\",\"hud\":%d,\"style\":%d,\"w\":%d,\"h\":%d,\"c\":",
             s.seq, s.hw.c_str(), s.hasHud ? 1 : 0, s.hudLayout, s.navW, s.navH);
    out += hdr;
    dumpTerm(out, s.term[0]);
    out += ",\"u\":";
    dumpTerm(out, s.term[1]);
    out += "}\n";
    FILE* f = fopen(kSimTmp, "wb");
    if (!f) return;
    fwrite(out.data(), 1, out.size(), f);
    fclose(f);
    rename(kSimTmp, kSimFile);
}

} // namespace csim
