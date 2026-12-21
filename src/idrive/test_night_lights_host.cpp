// Host test of night_lights.hpp, the plugin's headlights file with Color scheme "Automatic (Parking Light)" chosen.
// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
//   g++ -Wall -Wextra -Isrc/idrive src/idrive/test_night_lights_host.cpp -o /tmp/tnl && /tmp/tnl
#include "night_lights.hpp"
#include <stdlib.h>
#include <string.h>

static int g_fail = 0, g_n = 0;
static void check(const char* what, bool ok) { ++g_n; if (!ok) { ++g_fail; printf("FAIL %s\n", what); } }
static bool is(const nightlights::Lights& l, const char* want) {
    char b[200];
    const size_t n = nightlights::text(l, b, sizeof(b));
    return n == strlen(want) && !strcmp(b, want);
}
// what the session and nbt_carplay make of the file (car_night / night_wanted): 1 night, 0 day, -1 unknown
static int reader(const nightlights::Lights& l) {
    char b[200];
    nightlights::text(l, b, sizeof(b));
    const char* p = strstr(b, "\"headlights\":");
    if (!p || p[13] < '0' || p[13] > '9') return -1;
    return atoi(p + 13) != 0 ? 1 : 0;
}
static const char* lights(int parking) {
    static char b[96];
    snprintf(b, sizeof(b), "{\"lights\":{\"brights\":0,\"parking\":%d,\"frontFog\":0,\"rearFog\":0}}", parking);
    return b;
}

int main() {
    nightlights::Lights l;
    nightlights::clear(l);
    check("nothing yet: an empty line, as before", is(l, "\n") && reader(l) == -1);

    // without a parking value: the headlights' text as it came, byte for byte
    nightlights::headlights(l, "{\"headlights\":0}");
    check("headlights 0 as it came", is(l, "{\"headlights\":0}\n") && reader(l) == 0);
    nightlights::headlights(l, "{\"headlights\":1}");
    check("headlights 1 as it came", is(l, "{\"headlights\":1}\n") && reader(l) == 1);
    nightlights::headlights(l, "{\"error\":400}");
    check("an error answer as it came: unknown", is(l, "{\"error\":400}\n") && reader(l) == -1);
    check("a value without parking changes nothing", !nightlights::parking(l, "{\"error\":400}") && l.parking == -1 &&
          !nightlights::parking(l, "{\"lights\":{\"brights\":1}}") && !nightlights::parking(l, "") &&
          !nightlights::parking(l, 0) && !nightlights::parking(l, "{\"parking\":x}") && is(l, "{\"error\":400}\n"));

    // headlights first, then the lights
    nightlights::clear(l);
    nightlights::headlights(l, "{\"headlights\":0}");
    check("parking lights on: night", nightlights::parking(l, lights(1)) && is(l, "{\"headlights\":1}\n") && reader(l) == 1);
    check("the same parking again: no write", !nightlights::parking(l, lights(1)));
    nightlights::headlights(l, "{\"headlights\":1}");
    check("low beam on as well", is(l, "{\"headlights\":1}\n") && reader(l) == 1);
    nightlights::headlights(l, "{\"headlights\":0}");
    check("back to the parking lights", is(l, "{\"headlights\":1}\n") && reader(l) == 1);
    check("all off: day", nightlights::parking(l, lights(0)) && is(l, "{\"headlights\":0}\n") && reader(l) == 0);
    nightlights::headlights(l, "{\"headlights\":1}");
    check("headlights alone still night", is(l, "{\"headlights\":1}\n") && reader(l) == 1);
    check("a lights value without parking keeps the last", !nightlights::parking(l, "{\"error\":400}") && l.parking == 0);

    // the lights first, no headlights value yet
    nightlights::clear(l);
    check("parking lights first: night", nightlights::parking(l, lights(1)) && is(l, "{\"headlights\":1}\n") && reader(l) == 1);
    check("then off: day again", nightlights::parking(l, lights(0)) && is(l, "{\"headlights\":0}\n") && reader(l) == 0);
    nightlights::headlights(l, "{\"headlights\":0}");
    check("then the headlights", is(l, "{\"headlights\":0}\n") && reader(l) == 0);

    // an error answer for the headlights with the parking value known
    nightlights::clear(l);
    nightlights::headlights(l, "{\"error\":400}");
    nightlights::parking(l, lights(1));
    check("error answer, parking lights on: night", is(l, "{\"headlights\":1}\n") && reader(l) == 1);
    nightlights::parking(l, lights(0));
    check("error answer, parking off: day", is(l, "{\"headlights\":0}\n") && reader(l) == 0);

    // chosen at the start, then another Color scheme picked (the menu, or the web menu read again with a value)
    nightlights::clear(l);
    check("a new start: the rule on, nothing written yet", l.on && !nightlights::written(l) &&
          !nightlights::rule(l, true, true));
    nightlights::headlights(l, "{\"headlights\":0}");
    nightlights::parking(l, lights(1));
    check("parking lights on: night", is(l, "{\"headlights\":1}\n") && reader(l) == 1 && nightlights::written(l));
    check("switched away: one change, at once", nightlights::rule(l, true, false) && !l.on && !nightlights::rule(l, true, false));
    check("switched away: the headlights' own text, day", is(l, "{\"headlights\":0}\n") && reader(l) == 0);
    nightlights::headlights(l, "{\"error\":400}");
    check("switched away: an error answer as it came", is(l, "{\"error\":400}\n") && reader(l) == -1);
    nightlights::headlights(l, "{\"headlights\":0}");
    check("switched away: the parking value is kept, not used", nightlights::parking(l, lights(0)) && l.parking == 0 &&
          nightlights::parking(l, lights(1)) && l.parking == 1 && is(l, "{\"headlights\":0}\n") && reader(l) == 0);
    check("switched back: one change, at once", nightlights::rule(l, true, true) && l.on && !nightlights::rule(l, true, true));
    check("switched back: the last parking value folded in again", is(l, "{\"headlights\":1}\n") && reader(l) == 1);
    nightlights::rule(l, true, false);
    nightlights::headlights(l, "{\"headlights\":1}");
    check("switched away: the low beam still night", is(l, "{\"headlights\":1}\n") && reader(l) == 1);
    nightlights::clear(l);
    nightlights::parking(l, lights(1));
    check("switched away before any headlights value: an empty line, unknown",
          nightlights::rule(l, true, false) && nightlights::written(l) && is(l, "\n") && reader(l) == -1);

    // not chosen at the start (controls.lights not subscribed): a pick changes nothing until the next start
    nightlights::clear(l);
    nightlights::headlights(l, "{\"headlights\":0}");
    check("never chosen at the start: no change either way", !nightlights::rule(l, false, false) &&
          !nightlights::rule(l, false, true) && l.on && is(l, "{\"headlights\":0}\n") && reader(l) == 0);

    // parsing
    check("field: the key's number, not the first", nightlights::field(lights(1), "parking") == 1 &&
          nightlights::field("{\"lights\":{\"brights\":1,\"parking\":0}}", "parking") == 0);
    check("field: a space after the colon", nightlights::field("{\"parking\": 2}", "parking") == 2);
    check("field: missing or not a number", nightlights::field("{\"lights\":{}}", "parking") == -1 &&
          nightlights::field("{\"parking\":-1}", "parking") == -1 && nightlights::field("{\"parking\":", "parking") == -1 &&
          nightlights::field("{\"parkingX\":1}", "parking") == -1);
    check("field: no overflow", nightlights::field("{\"parking\":99999999999999999999}", "parking") > 0);
    char big[400];
    memset(big, 'a', sizeof(big));
    big[sizeof(big) - 1] = 0;
    nightlights::clear(l);
    nightlights::headlights(l, big);
    char out[8];
    check("a long value is cut, never overrun", strlen(l.raw) == sizeof(l.raw) - 1 && nightlights::text(l, out, sizeof(out)) == sizeof(out) - 1 &&
          out[sizeof(out) - 1] == 0);
    nightlights::headlights(l, 0);
    check("no text: an empty line, as before", !l.raw[0] && l.headlights == -1 && is(l, "\n") && reader(l) == -1);

    printf("%s: %d checks, %d failed\n", g_fail ? "FAIL" : "PASS", g_n, g_fail);
    return g_fail ? 1 : 0;
}
