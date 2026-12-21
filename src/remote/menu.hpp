// menu.hpp - the plugin's menu in the browser (the Settings page): the values of its controls, and what a click on one does.
// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
//
// The page draws the menu out of the XML iDrive has it from (NbtAndroidAuto.xml in the slot): pages, texts, order. Which control
// writes what is in src/idrive/settings.hpp, the plugin's own list. So a new page, row or setting is on the web page as soon as iDrive
// has it. Only here: buttons that do something (kButtons). A control that nothing here knows is greyed.
#ifndef NBT_REMOTE_MENU_HPP
#define NBT_REMOTE_MENU_HPP

#include <time.h>
#include <string>
#include "../idrive/settings.hpp"
#include "web.hpp"

namespace menu {

typedef std::string Str;
struct Button { unsigned action; const char* does; };
// by the XML's action: "back" is the page's own matter
const Button kButtons[] = { { settings::kResetYes, "reset" }, { settings::kResetNo, "back" }, { settings::kRebootNo, "back" }, { 81, "reboot" }, { 1053, "slot" }, { 1055, "back" } };
const unsigned kNotHere[] = { 3100 };   // components: Dead reckoning (live values and a reset of its own)

inline Str item(const Str& all, unsigned key, const Str& value) { return (all.empty() ? "" : ",") + ("\"" + web::num((long long)key) + "\":" + value); }

// {"values":{action: 0 / 1 or a gauge's value}, "gauges":{action:[name, unit]}, "buttons":{action: what it does},
//  "greyed":[components], "hidden":[components], "texts":{model: text}}; running: the slot in use or 0
inline Str json(char running) {
    using namespace settings;
    Str values, gauges, buttons, grey, hide, texts;
    for (int i = 0; i < kBoxCount; ++i) values += item(values, kBoxes[i].action, boxTicked(i) ? "1" : "0");
    for (int c = 0; c < kChoiceCount; ++c) {
        const int now = choiceGet(kChoices[c]);
        for (int i = 0; i < kChoices[c].n; ++i) values += item(values, kChoices[c].firstAction + i, i == now ? "1" : "0");
    }
    values += item(values, kGainAction, web::num((long long)(kGainMin + choiceGet(kGain) * kGainStep)));
    values += item(values, kDpiAction, web::num((long long)(kDpiMin + choiceGet(dpiChoice()) * kDpiStep)));
    gauges += item(gauges, kGainAction, "[" + web::Json::quote(kGain.name) + ",\" dB\"]");
    gauges += item(gauges, kDpiAction, "[" + web::Json::quote(kDpi.name) + ",\"\"]");
    for (size_t i = 0; i < sizeof(kButtons) / sizeof(kButtons[0]); ++i) buttons += item(buttons, kButtons[i].action, web::Json::quote(kButtons[i].does));
    for (size_t i = 0; i < sizeof(kNotHere) / sizeof(kNotHere[0]); ++i) grey += (grey.empty() ? "" : ",") + web::num((long long)kNotHere[i]);
    for (int i = 0; i < kGreyedCount; ++i) if (greyed(kGreyed[i].checkbox)) grey += "," + web::num((long long)kGreyed[i].checkbox);
    for (int i = 0; i < kOneClusterCount; ++i) if (hidden(kOneCluster[i].row)) hide += (hide.empty() ? "" : ",") + web::num((long long)kOneCluster[i].row);
    const char other = slotOther(running);
    if (!slotHas(other, kSlotMain)) grey += "," + web::num((long long)kAboutButton);
    char line[4][96];
    for (int i = 0; i < 2; ++i) { slotLine((char)('a' + i), running, line[0], sizeof(line[0])); texts += item(texts, kAboutSlotModel[i], web::Json::quote(line[0])); }
    const Str name(1, (char)(other - 'a' + 'A'));
    texts += item(texts, kAboutButtonModel, web::Json::quote("Reboot and use slot " + name));
    texts += item(texts, kSlotAskModel, web::Json::quote("Reboot head unit and use slot " + name + "?"));
    if (loggingLines(line)) for (int i = 0; i < 4; ++i) texts += item(texts, kLogModel[i], web::Json::quote(line[i]));
    return "{\"values\":{" + values + "},\"gauges\":{" + gauges + "},\"buttons\":{" + buttons + "},\"greyed\":[" + grey + "],\"hidden\":[" + hide + "],\"texts\":{" + texts + "}}";
}

// native_service's status: an Android Auto session is running
inline bool androidSession() {
    char b[160];
    struct stat st;
    const int fd = settings::openRam("/fs/ram3/nbt-aa-state");
    if (fd < 0) return false;
    const ssize_t n = fstat(fd, &st) == 0 && time(0) - st.st_mtime <= 8 ? read(fd, b, sizeof(b) - 1) : 0;
    close(fd);
    b[n > 0 ? n : 0] = 0;
    return strstr(b, "state=running") && strstr(b, "kind=android");
}

enum Did { kUnknown, kDone, kWebServer, kReboot };   // kWebServer: its flag changed, what runs is to be made to fit it
// live: a gauge while it is moved
inline Did act(unsigned action, int value, bool live, char running) {
    using namespace settings;
    for (int i = 0; i < kBoxCount; ++i) if (kBoxes[i].action == action) {
        boxSet(i, value != 0);
        return kBoxes[i].flag == kFlagWebServer ? kWebServer : kDone;
    }
    for (int c = 0; c < kChoiceCount; ++c) if (action >= kChoices[c].firstAction && action < kChoices[c].firstAction + kChoices[c].n) {
        choiceSet(kChoices[c], (int)(action - kChoices[c].firstAction));
        return kDone;
    }
    if (action == kGainAction) {
        const int i = gaugeStep(value, kGainMin, kGainStep, kGain.n);
        if (live) writeGainLive(i);
        else { choiceSet(kGain, i); ramFile(kGainLive, false); }
        return kDone;
    }
    if (action == kDpiAction) {
        const Choice c = dpiChoice();
        const int before = choiceGet(c), i = gaugeStep(value, kDpiMin, kDpiStep, c.n);
        if (live) return kDone;
        choiceSet(c, i);
        if (i != before && androidSession()) ramFile(kReconnectFile, true);
        return kDone;
    }
    if (action == kResetYes) {
        const bool web = flagSet(kFlagWebServer);
        if (resetAll() && androidSession()) ramFile(kReconnectFile, true);
        return web ? kWebServer : kDone;
    }
    if (action == 81) return kReboot;
    if (action == 1053) {
        const char other = slotOther(running);
        if (!slotHas(other, kSlotMain)) return kUnknown;
        slotChoose(other);
        return kReboot;
    }
    return kUnknown;
}

}   // namespace menu
#endif
