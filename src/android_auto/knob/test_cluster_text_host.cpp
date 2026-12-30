// Host test of cluster_text.hpp: the street for the 6WB cluster's top line.
//   - every street Latin-1 can hold goes out byte for byte as nbt_cluster sent it before (its toIso / fitStreet of
//     2026-12-10, copied below);
//   - the rest (Chinese #11 / #38, Korean #71, Romanian #54) in UTF-16BE instead of "????";
//   - a letter and its combining accent as the one letter they make (compose);
//   - with nav-street-name, the street name a road with its cue offers over its road number (preferStreet);
//   - the distance as BMW's guidance rounds and writes it (bmwDistance).
//   g++ -std=gnu++0x -Wall -Wextra -I. test_cluster_text_host.cpp -o /tmp/tc && /tmp/tc
#include "cluster_text.hpp"
#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_fail = 0, g_n = 0;

static std::string hex(const std::string& v) {
    std::string s;
    char b[3];
    for (size_t i = 0; i < v.size(); ++i) { snprintf(b, sizeof(b), "%02x", (unsigned char)v[i]); s += b; }
    return s;
}

static void check(const char* what, const std::string& got, const std::string& want) {
    ++g_n;
    if (got == want) return;
    ++g_fail;
    printf("FAIL %s\n  got  %s\n  want %s\n", what, hex(got).c_str(), hex(want).c_str());
}

// nbt_cluster.cpp before cluster_text.hpp: the street was fitStreet(toIso(road)), sent as [01][it][00]
namespace before {
std::string toIso(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = (unsigned char)s[i];
        if (c < 0x80) { o += (char)c; ++i; continue; }
        unsigned cp = 0; size_t n = 0;
        if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; n = 2; } else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; n = 3; }
        else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; n = 4; } else { ++i; continue; }
        if (i + n > s.size()) break;
        for (size_t k = 1; k < n; ++k) cp = (cp << 6) | ((unsigned char)s[i + k] & 0x3F);
        i += n;
        if (cp >= 0xA0 && cp <= 0xFF) o += (char)cp; else if (cp == 0x20AC) o += (char)0xA4; else o += '?';
    }
    return o;
}
std::string fitStreet(const std::string& isoIn) {
    std::string iso = isoIn;
    const char* longForms[] = { "stra\xDF" "e", "Stra\xDF" "e", "strasse", "Strasse" };
    for (int i = 0; i < 4; ++i) {
        size_t p = iso.find(longForms[i]);
        if (p != std::string::npos) iso.replace(p, strlen(longForms[i]), i % 2 ? "Str." : "str.");
    }
    if (iso.size() <= 15) return iso;
    if (iso.compare(0, 9, "Richtung ") == 0) iso.erase(0, 9);
    if (iso.size() <= 15) return iso;
    size_t cut = iso.rfind(' ', 15);
    if (cut == std::string::npos || cut < 6) cut = 14;
    std::string r = iso.substr(0, cut);
    while (!r.empty() && (r[r.size() - 1] == ' ' || r[r.size() - 1] == '-')) r.erase(r.size() - 1);
    return r;
}
std::string street(const std::string& utf8) { return std::string(1, '\x01') + fitStreet(toIso(utf8)) + std::string(1, '\0'); }
}  // namespace before

static std::string bytes(const char* h) {   // "00 4e 2d" -> bytes
    std::string o;
    unsigned v;
    int n;
    while (sscanf(h, " %2x%n", &v, &n) == 1) { o += (char)v; h += n; }
    return o;
}

int main() {
    // streets Latin-1 holds: exactly as before (German, French, Spanish, Nordic; the short forms, "Richtung", the
    // 15-character cut on words and hard, empty)
    const char* same[] = {
        "", "Hauptstra\xc3\x9f" "e", "Bahnhofstrasse 12", "Richtung Rh\xc3\xb6nstra\xc3\x9f" "e", "Richtung Frankfurt am Main",
        "Calle de Alcal\xc3\xa1", "Kungsgatan", "S\xc3\xb8ndre gate",
        "Rue du Faubourg Saint-Honor\xc3\xa9", "A 66 Frankfurt", "B 40",
        "Alte Leipziger Stra\xc3\x9f" "e",
        "Rua Jos\xc3\xa9 de Alencar n\xc2\xba 12",
    };
    for (size_t i = 0; i < sizeof(same) / sizeof(same[0]); ++i)
        check(same[i], ctext::street(same[i]), before::street(same[i]));
    // since 2026-12-19 (owner): the word that does not fit cut with a point when 3 of its letters fit; spaces at the ends
    // gone (before: whole words only, or a hard cut of a word)
    const char* cut[][2] = {
        { "Avenue des Champs-\xc3\x89lys\xc3\xa9" "es", "Avenue des Cha." },
        { "Donaudampfschifffahrtsgesellschaftsweg", "Donaudampfschi." },
        { "Am Gro\xc3\x9f" "en Wannsee - Nord", "Am Gro\xc3\x9f" "en Wann." },
        { "Pr\xc3\xa4sident-Kennedy-Platz", "Pr\xc3\xa4sident-Kenn." },
        { "ab cdefghijklmnopqr", "ab cdefghijklm." }, { "abcde fghijklmnopqr", "abcde fghijklm." },
        { "  Leerzeichen  vorne und hinten   ", "Leerzeichen" },
    };
    for (size_t i = 0; i < sizeof(cut) / sizeof(cut[0]); ++i)
        check(cut[i][0], ctext::street(cut[i][0]), ctext::coded(ctext::codePoints(cut[i][1])));
    check("Hauptstrasse spelled out", ctext::street("Hauptstra\xc3\x9f" "e"), bytes("01 48 61 75 70 74 73 74 72 2e 00"));

    // the 6WB reads coding 01 as Latin-1 (car 2026-12-13: š and Ž came out as Latin-1's ¨ and ´): Š š Ž ž Œ œ € send
    // the street in UTF-16; ´ (Latin-1 B4) stays one byte
    check("P. Luk\xc5\xa1io g. (car 2026-12-13)", ctext::street("P. Luk\xc5\xa1io g."),
          bytes("00 00 50 00 2e 00 20 00 4c 00 75 00 6b 01 61 00 69 00 6f 00 20 00 67 00 2e 00 00"));
    check("S. \xc5\xbd" "ukausko g. (car 2026-12-13)", ctext::street("S. \xc5\xbd" "ukausko g."),
          bytes("00 00 53 00 2e 00 20 01 7d 00 75 00 6b 00 61 00 75 00 73 00 6b 00 6f 00 20 00 67 00 2e 00 00"));
    check("\xc5\xa0" "ancov\xc3\xa1 (Bratislava)", ctext::street("\xc5\xa0" "ancov\xc3\xa1"),
          bytes("00 01 60 00 61 00 6e 00 63 00 6f 00 76 00 e1 00 00"));
    check("\xc5\xbd" "i\xc5\xbe" "kov", ctext::street("\xc5\xbd" "i\xc5\xbe" "kov"),
          bytes("00 01 7d 00 69 01 7e 00 6b 00 6f 00 76 00 00"));
    check("C\xc5\x93ur", ctext::street("C\xc5\x93ur"), bytes("00 00 43 01 53 00 75 00 72 00 00"));
    check("Preis 5 \xe2\x82\xac", ctext::street("Preis 5 \xe2\x82\xac"),
          bytes("00 00 50 00 72 00 65 00 69 00 73 00 20 00 35 00 20 20 ac 00 00"));
    check("O\xc2\xb4" "Connell", ctext::street("O\xc2\xb4" "Connell"), bytes("01 4f b4 43 6f 6e 6e 65 6c 6c 00"));

    // Chinese (#11, #38): UTF-16BE; a CJK character takes two columns: 7 of them when the name is longer than 15
    check("\xe4\xb8\xad\xe5\xb1\xb1\xe8\xb7\xaf (#38)", ctext::street("\xe4\xb8\xad\xe5\xb1\xb1\xe8\xb7\xaf"),
          bytes("00 4e 2d 5c 71 8d ef 00 00"));
    check("ten CJK characters: the first seven",
          ctext::street("\xe4\xb8\x80\xe4\xba\x8c\xe4\xb8\x89\xe5\x9b\x9b\xe4\xba\x94\xe5\x85\xad\xe4\xb8\x83\xe5\x85\xab"
                        "\xe4\xb9\x9d\xe5\x8d\x81"),
          bytes("00 4e 00 4e 8c 4e 09 56 db 4e 94 51 6d 4e 03 00 00"));
    // Korean (#71): words kept whole, as with Latin ("테헤란로 강남대로" = 8 + 1 + 8 columns: the first word)
    check("\xea\xb0\x95\xeb\x82\xa8\xeb\x8c\x80\xeb\xa1\x9c (#71)", ctext::street("\xea\xb0\x95\xeb\x82\xa8\xeb\x8c\x80\xeb\xa1\x9c"),
          bytes("00 ac 15 b0 a8 b3 00 b8 5c 00 00"));
    check("Korean, two words, 17 columns: the first",
          ctext::street("\xed\x85\x8c\xed\x97\xa4\xeb\x9e\x80\xeb\xa1\x9c \xea\xb0\x95\xeb\x82\xa8\xeb\x8c\x80\xeb\xa1\x9c"),
          bytes("00 d1 4c d5 e4 b7 80 b8 5c 00 00"));
    // Romanian (#54): ă ș ț are not in ISO-8859-15
    check("Str. M\xc4\x83r\xc4\x83\xc8\x99" "e\xc8\x99" "ti (#54)", ctext::street("Str. M\xc4\x83r\xc4\x83\xc8\x99" "e\xc8\x99" "ti"),
          bytes("00 00 53 00 74 00 72 00 2e 00 20 00 4d 01 03 00 72 01 03 02 19 00 65 02 19 00 74 00 69 00 00"));
    check("Romanian, 17 characters: cut on the word as before",
          ctext::street("Bulevardul Ro\xc8\x99u Nou"), bytes("00 00 42 00 75 00 6c 00 65 00 76 00 61 00 72 00 64 00 75 00 6c 00 20 00 52 00 6f 02 19 00 75 00 00"));

    // a letter and a combining accent after it (Google Maps' ć is c + U+0301; the 6WB drew "c?", car 2026-12-25) go as
    // the one letter they make
    check("Petrovic\xcc\x81" "a", ctext::street("Petrovic\xcc\x81" "a"),
          bytes("00 00 50 00 65 00 74 00 72 00 6f 00 76 00 69 01 07 00 61 00 00"));
    check("C\xcc\x81" "ira", ctext::street("C\xcc\x81" "ira"), bytes("00 01 06 00 69 00 72 00 61 00 00"));
    check("Cafe\xcc\x81: Latin-1 again", ctext::street("Cafe\xcc\x81"), bytes("01 43 61 66 e9 00"));
    check("two accents on a letter", ctext::street("Nguye\xcc\x82\xcc\x83n"),
          bytes("00 00 4e 00 67 00 75 00 79 1e c5 00 6e 00 00"));
    check("Cyrillic \xd0\xb8 + breve", ctext::street("\xd0\xb8\xcc\x86"), bytes("00 04 39 00 00"));
    check("no such letter: the accent left out", ctext::street("Aq\xcc\x81" "b"), bytes("01 41 71 62 00"));
    check("the second accent makes none: the first stays", ctext::street("e\xcc\x81\xcc\xb2x"), bytes("01 e9 78 00"));
    check("an accent with nothing before it", ctext::street("\xcc\x81" "Ab \xcc\x81" "c"), bytes("01 41 62 20 63 00"));
    check("an accent alone", ctext::street("\xcc\x81"), bytes("01 00"));
    check("one-character letters as they came", ctext::coded(ctext::compose(ctext::codePoints("\xc4\x87\xc4\x8d\xc5\xa1\xc5\xbe\xc4\x91\xc3\xa9 \xe4\xb8\xad"))),
          bytes("00 01 07 01 0d 01 61 01 7e 01 11 00 e9 00 20 4e 2d 00 00"));
    // ... joined before the street is measured: cut where the same street in one-character letters is
    const int px[] = { ctext::k6wbStreetPx, ctext::k6wbStreetPxPicture };
    for (size_t i = 0; i < 2; ++i) {
        const std::vector<unsigned> two = ctext::fitStreet(ctext::codePoints("Ulica Petrovic\xcc\x81" "a i Petrovic\xcc\x81" "a c\xcc\x81" "c\xcc\x81" "c\xcc\x81" "c\xcc\x81" "c\xcc\x81" "c\xcc\x81"), px[i], ctext::px6wb);
        const std::vector<unsigned> one = ctext::fitStreet(ctext::codePoints("Ulica Petrovi\xc4\x87" "a i Petrovi\xc4\x87" "a \xc4\x87\xc4\x87\xc4\x87\xc4\x87\xc4\x87\xc4\x87"), px[i], ctext::px6wb);
        check("6WB: accents cut as one-character letters", ctext::coded(two), ctext::coded(one));
        check("6WB: ... and it was cut", one.size() < 30 ? "cut" : "whole", "cut");
    }

    // broken input: as toIso, a sequence cut off at the end is left out (the road is cut at 120 bytes) and so is a byte
    // that starts none; outside the BMP '?'
    check("cut-off CJK at the end", ctext::street("\xe4\xb8\xad\xe5\xb1"), bytes("00 4e 2d 00 00"));
    check("stray continuation byte", ctext::street("A\x80" "B"), bytes("01 41 42 00"));
    check("emoji", ctext::street("Caf\xc3\xa9 \xf0\x9f\x98\x80"), bytes("01 43 61 66 e9 20 3f 00"));
    // the colour HUD's street line, 22 columns (Rainer's F11, discussion 56): cut on a word, "Richtung " dropped first
    check("22 columns: cut on a word", ctext::coded(ctext::fitStreet(ctext::codePoints("Zum G\xc3\xbcterbahnhof der Deutschen Bahn AG"), 22)),
          bytes("01 5a 75 6d 20 47 fc 74 65 72 62 61 68 6e 68 6f 66 20 64 65 72 00"));
    check("22 columns: Richtung dropped", ctext::coded(ctext::fitStreet(ctext::codePoints("Richtung Frankfurt am Main Flughafen"), 22)),
          ctext::coded(ctext::codePoints("Frankfurt am Main Flu.")));
    check("22 columns: 22 stay", ctext::coded(ctext::fitStreet(ctext::codePoints("Konstitucijos pr. 7A-1"), 22)),
          bytes("01 4b 6f 6e 73 74 69 74 75 63 69 6a 6f 73 20 70 72 2e 20 37 41 2d 31 00"));
    // nav-street-name (Rainer Tok's, discussion 56): the first part that is more than a road number, as Android Auto's
    // road with its cue appended reads ("road / cue", aa_video_capture.cpp); road numbers alone stay as they were
    const char* const prefer[][2] = {
        { "Road 45 / P\xc3\xa4rnu mnt", "P\xc3\xa4rnu mnt" }, { "E263 / Tartu mnt", "Tartu mnt" },
        { "45 - P\xc3\xa4rnu mnt (E67)", "P\xc3\xa4rnu mnt" }, { "Tee 15; DN1", "Tee 15" }, { "B 40-2 / Route 2a", "B 40-2" },
        { "Road 45", "Road 45" }, { "A 66 Frankfurt", "A 66 Frankfurt" }, { "Hauptstr.", "Hauptstr." }, { "", "" } };
    for (size_t i = 0; i < sizeof(prefer) / sizeof(prefer[0]); ++i)
        check(prefer[i][0], ctext::preferStreet(prefer[i][0]), prefer[i][1]);
    // owner 2026-12-19 (6WA, 18 columns): the word that does not fit cut with a point when 3 of its letters fit; symbols
    // left out and the words after them kept (Waze's two streets of one turn joined with " • ")
    const std::string two = "Pia\xc8\x9b" "a Unirii \xe2\x80\xa2" " Bd. Corneliu Coposu / Bd. M\xc4\x83r\xc4\x83\xc8\x99" "e\xc8\x99ti";
    check("18: cut word", ctext::coded(ctext::fitStreet(ctext::codePoints("Str. Iuliu Hatieganu"), 18)), std::string("\x01") + "Str. Iuliu Hatieg." + '\0');
    check("18: the bullet left out", ctext::coded(ctext::fitStreet(ctext::codePoints(two), 18)),
          ctext::coded(ctext::codePoints("Pia\xc8\x9b" "a Unirii Bd.")));
    check("18: arrows and guillemets left out", ctext::coded(ctext::fitStreet(ctext::codePoints("\xc8\x98os. Olteni\xc8\x9b" "ei \xc2\xbb \xe2\x86\x92 Centru"), 18)),
          ctext::coded(ctext::codePoints("\xc8\x98os. Olteni\xc8\x9b" "ei")));   /* "Cen." would take 19 */
    check("18: fits whole", ctext::coded(ctext::fitStreet(ctext::codePoints("Popesti Leordeni"), 18)), std::string("\x01") + "Popesti Leordeni" + '\0');
    check("18: 2 letters only: the word dropped", ctext::coded(ctext::fitStreet(ctext::codePoints("Bd. Theodor Pallady"), 15)),
          std::string("\x01") + "Bd. Theodor" + '\0');
    check("18: Str. keeps its point", ctext::coded(ctext::fitStreet(ctext::codePoints("Str. Xy Abcdefghijklmnopqrst"), 9)),
          std::string("\x01") + "Str. Xy" + '\0');
    check("one long word cut", ctext::coded(ctext::fitStreet(ctext::codePoints("Abcdefghijklmnopqrstuvwxyz"), 18)),
          std::string("\x01") + "Abcdefghijklmnopq." + '\0');
    // the 6WB's street field in its font's pixels: 298 alone, 205 beside a road sign picture (the owner's F10, 2026-12-22)
    const struct { const char* road; int px; const char* want; } fits[] = {
        { "J. Ti\xc5\xa1kevi\xc4\x8diaus g.", ctext::k6wbStreetPx, "J. Ti\xc5\xa1kevi\xc4\x8diaus g." },   // 224 px; "J. Tiškevičiaus" until then
        { "Vakarinis aplinkkelis", ctext::k6wbStreetPx, "Vakarinis aplinkkelis" },
        { "Abiej\xc5\xb3 Taut\xc5\xb3 Respublikos pl.", ctext::k6wbStreetPx, "Abiej\xc5\xb3 Taut\xc5\xb3 Respubli." },   // 375 px whole
        { "Abiej\xc5\xb3 Taut\xc5\xb3 Respublikos pl.", ctext::k6wbStreetPxPicture, "Abiej\xc5\xb3 Taut\xc5\xb3" },
        { "Wittelsbacherallee MMMMMMMMMM", ctext::k6wbStreetPx, "Wittelsbacherallee" },   // wide letters: fewer of them
        { "iiiiiiiiiiiiiiiiiiiiiiiiiiiiii", ctext::k6wbStreetPx, "iiiiiiiiiiiiiiiiiiiiiiiiiiiiii" },   // 30 narrow ones: 240 px
        { "Đường số 1", ctext::k6wbStreetPx, "Đuong sô 1" },   // "Đ??ng s? 1" in an F10 (discussion 422)
        { "Tạ Quang Bửu", ctext::k6wbStreetPx, "Ta Quang Buu" },   // "T? Quang B?u" on its HUD
        { "Đu\xcc\x9bo\xcc\x9b\xcc\x80ng so\xcc\x82\xcc\x81 1", ctext::k6wbStreetPx, "Đuong sô 1" },   // the same, its accents as characters of their own
        { "ƠơƯư ẠạẤấẶặẸẹỆệỊịỌọỘộỢợỤụỰựỴỵỸỹ", 999, "OoUu AaÂâĂăEeÊêIiOoÔôOoUuUuYyYy" },
        { "ÀàÁáÃãÂâĂăĐđÈèÉéÊêÌìÍíĨĩ", 999, "ÀàÁáÃãÂâĂăĐđÈèÉéÊêÌìÍíĨĩ" }, { "ÒòÓóÕõÔôÙùÚúŨũÝýỲỳ", 999, "ÒòÓóÕõÔôÙùÚúŨũÝýỲỳ" } };
    for (size_t i = 0; i < sizeof(fits) / sizeof(*fits); ++i) {
        const std::vector<unsigned> got = ctext::fitStreet(ctext::codePoints(fits[i].road), fits[i].px, ctext::px6wb);
        char what[96]; snprintf(what, sizeof(what), "6WB, %d px: %s", fits[i].px, fits[i].road);
        check(what, ctext::coded(got), ctext::coded(ctext::codePoints(fits[i].want)));
        check(what, ctext::width(got, got.size(), ctext::px6wb) <= fits[i].px ? "fits" : "too wide", "fits");
    }
    check("Cyrillic kept", ctext::coded(ctext::fitStreet(ctext::codePoints("\xd0\x9b\xd0\xb5\xd0\xbd\xd0\xb8\xd0\xbd\xd0\xb0"), 18)),
          ctext::coded(ctext::codePoints("\xd0\x9b\xd0\xb5\xd0\xbd\xd0\xb8\xd0\xbd\xd0\xb0")));
    check("wide()", std::string(ctext::wide(ctext::street("\xe4\xb8\xad")) ? "1" : "0") +
                    (ctext::wide(ctext::street("Hauptstr.")) ? "1" : "0"), "10");

    // the 6WA HUD's top line holds 21 (car 2026-12-13, #53): same cutting, wider
    const std::string mlk = "Martin Luther King Jr Blvd";   // 26
    check("26 characters, 15 columns", ctext::street(mlk), std::string("\x01") + "Martin Luther" + std::string(1, '\0'));
    check("26 characters, 21 columns", ctext::street(mlk, 21), std::string("\x01") + "Martin Luther King Jr" + std::string(1, '\0'));
    check("19 characters fit 21", ctext::street("Pennsylvania Avenue", 21),
          std::string("\x01") + "Pennsylvania Avenue" + std::string(1, '\0'));
    check("one long word, 21 columns: cut at 20 with a point", ctext::street("Abcdefghijklmnopqrstuvwxyz", 21),
          std::string("\x01") + "Abcdefghijklmnopqrst." + std::string(1, '\0'));

    // the distance as BMW's guidance shows it (docs/2026-12-17-bmw-guidance-behaviour.md section 1, profile 0): every
    // row's first and last metre, worked out by hand from the doc ...
    const struct { long long m; int system; const char* want; } dist[] = {
        {0, 0, "0 m"}, {4, 0, "0 m"}, {5, 0, "10 m"}, {94, 0, "90 m"}, {95, 0, "100 m"}, {974, 0, "950 m"},
        {975, 0, "1.0 km"}, {1049, 0, "1.0 km"}, {1050, 0, "1.1 km"}, {9949, 0, "9.9 km"}, {9950, 0, "10 km"},
        {10499, 0, "10 km"}, {10500, 0, "11 km"}, {123456, 0, "123 km"},
        {0, 1, "0 ft"}, {7, 1, "0 ft"}, {8, 1, "50 ft"}, {53, 1, "150 ft"}, {54, 1, "200 ft"}, {274, 1, "800 ft"},
        {275, 1, "0.2 mi"}, {1609, 1, "1.0 mi"}, {3138, 1, "1.9 mi"}, {3139, 1, "2 mi"}, {160934, 1, "100 mi"},
        {0, 2, "0 yd"}, {4, 2, "0 yd"}, {5, 2, "10 yd"}, {86, 2, "90 yd"}, {87, 2, "100 yd"}, {388, 2, "400 yd"},
        {389, 2, "1/4 mi"}, {805, 2, "1/2 mi"}, {1207, 2, "3/4 mi"}, {1407, 2, "3/4 mi"}, {1408, 2, "1 mi"}, {16093, 2, "10 mi"} };
    for (size_t i = 0; i < sizeof(dist) / sizeof(dist[0]); ++i) {
        const ctext::Distance d = ctext::bmwDistance(dist[i].m, dist[i].system);
        char what[48]; snprintf(what, sizeof(what), "%lld m, system %d", dist[i].m, dist[i].system);
        check(what, d.number + " " + d.unit, dist[i].want);
    }
    // ... and every metre to 300 km against the doc's table as it reads (threshold, step, unit), in floating point; no
    // number is longer than 4 characters (the 6WA's fields, nbt_cluster), so none is ever cut
    const struct { double from, step, per; int kind; const char* unit; } doc[3][4] = {
        { {0, 10, 1, 0, "m"}, {95, 50, 1, 0, "m"}, {975, 100, 100, 1, "km"}, {9950, 1000, 1000, 0, "km"} },
        { {0, 50, 1, 0, "ft"}, {175, 200, 1, 0, "ft"}, {900, 528, 528, 1, "mi"}, {10296, 5280, 5280, 0, "mi"} },
        { {0, 10, 1, 0, "yd"}, {95, 50, 1, 0, "yd"}, {425, 440, 440, 2, "mi"}, {1540, 1760, 1760, 0, "mi"} } };
    for (int s = 0; s < 3; ++s) {
        long long bad = -1, longest = 0;
        for (long long m = 0; m <= 300000 && bad < 0; ++m) {
            const double v = s == 0 ? m : floor(m * 10 / (s == 1 ? 3.048 : 9.144) + 0.5);
            int r = 0;
            while (r < 3 && v >= doc[s][r + 1].from) ++r;
            const long q = (long)floor(floor(v / doc[s][r].step + 0.5) * doc[s][r].step / doc[s][r].per + 0.5);
            char want[24];
            if (doc[s][r].kind == 1) snprintf(want, sizeof(want), "%ld.%ld %s", q / 10, q % 10, doc[s][r].unit);
            else if (doc[s][r].kind == 2 && q == 2) snprintf(want, sizeof(want), "1/2 %s", doc[s][r].unit);
            else if (doc[s][r].kind == 2) snprintf(want, sizeof(want), "%ld/4 %s", q, doc[s][r].unit);
            else snprintf(want, sizeof(want), "%ld %s", q, doc[s][r].unit);
            const ctext::Distance d = ctext::bmwDistance(m, s);
            if (d.number + " " + d.unit != want) bad = m;
            if ((long long)d.number.size() > longest) longest = d.number.size();
        }
        char what[64]; snprintf(what, sizeof(what), "system %d to 300 km: first wrong metre %lld", s, bad);
        check(what, bad < 0 && longest <= 4 ? "ok" : "wrong", "ok");
    }

    // a text command in UTF-16 for the clusters that show boxes for Latin-1 (336)
    const uint8_t in[] = {0, 3, 1, '2', 0xE4, 0}, none[] = {0, 3, 1, 0}, wide[] = {0, 2, 0, 1, 0x61, 0, 0}, stub[] = {0, 2, 1};
    const uint8_t in16[] = {0, 3, 0, 0, '2', 0, 0xE4, 0, 0}, none16[] = {0, 3, 0, 0, 0};
    typedef std::vector<uint8_t> V;
    check("Latin-1 in UTF-16", ctext::inUtf16(V(in, in + sizeof(in))) == V(in16, in16 + sizeof(in16)) ? "ok" : "wrong", "ok");
    check("an empty text", ctext::inUtf16(V(none, none + sizeof(none))) == V(none16, none16 + sizeof(none16)) ? "ok" : "wrong", "ok");
    check("already in UTF-16: as it is", ctext::inUtf16(V(wide, wide + sizeof(wide))) == V(wide, wide + sizeof(wide)) ? "ok" : "wrong", "ok");
    check("too short: as it is", ctext::inUtf16(V(stub, stub + sizeof(stub))) == V(stub, stub + sizeof(stub)) ? "ok" : "wrong", "ok");

    printf("%d of %d checks failed\n", g_fail, g_n);
    return g_fail != 0;
}
