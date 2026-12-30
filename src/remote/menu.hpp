// menu.hpp - the plugin's menu in the browser (the Settings page): the values of its controls, and what a click on one does.
// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
//
// The page draws the menu out of the XML iDrive has it from (NbtAndroidAuto.xml in the slot): pages, texts, order. Which control
// writes what is in src/idrive/settings.hpp, the plugin's own list. So a new page, row or setting is on the web page as soon as iDrive
// has it. Only here: buttons that do something (kButtons). A control that nothing here knows is greyed ("Manage Bluetooth
// devices": iDrive's own page). The XML's lists are filled here as the plugin fills them: a row with a value (settings.hpp
// kChoices: it opens its selection page), a selection page's options and the devices of Connections (src/idrive/devices.hpp).
#ifndef NBT_REMOTE_MENU_HPP
#define NBT_REMOTE_MENU_HPP

#include <time.h>
#include <string>
#include "../idrive/devices.hpp"
#include "web.hpp"

namespace menu {

typedef std::string Str;
struct Button { unsigned action; const char* does; };
// by the XML's action: "back" is the page's own matter
const Button kButtons[] = { { settings::kResetYes, "reset" }, { settings::kResetNo, "back" }, { settings::kRebootNo, "back" }, { 81, "reboot" }, { 1053, "slot" }, { 1055, "back" },
                            { 4473, "uninstall" }, { 4474, "back" }, { settings::kForgetOk, "forget" } };
const unsigned kNotHere[] = { 3100 };   // components: Dead reckoning (live values and a reset of its own)

inline Str item(const Str& all, unsigned key, const Str& value) { return (all.empty() ? "" : ",") + ("\"" + web::num((long long)key) + "\":" + value); }

// a device list's rows: [ticked, text]
inline Str deviceRows(unsigned list) {
    Str rows;
    char label[160];
    if (list == settings::kBtList) {
        devices::Bt b[devices::kMaxBt];
        const int n = devices::btList(b, devices::kMaxBt);
        for (int i = 0; i < n; ++i) { devices::btLabel(b, n, i, label, sizeof(label)); rows += Str(i ? "," : "") + "[" + (b[i].on ? "1" : "0") + "," + web::Json::quote(label) + "]"; }
        return rows;
    }
    devices::Usb u[devices::kMaxUsb];
    const int n = devices::usbList(u, devices::kMaxUsb);
    for (int i = 0; i < n; ++i) {
        devices::usbLabel(u[i], label, sizeof(label));
        rows += Str(i ? "," : "") + "[" + ((list == settings::kForgetList ? u[i].forget : u[i].on) ? "1" : "0") + "," + web::Json::quote(label) + "]";
    }
    return rows;
}

// {"values":{action: 0 / 1 or a gauge's value}, "gauges":{action:[name, unit]}, "buttons":{action: what it does},
//  "greyed":[components], "texts":{model: text},
//  "lists":{list component: {"opens": page, "rows":[[name, value]]} or {"action": its action, "rows":[[ticked, text, what it does (if any)] ...]}
//           or, a selection page's, {"action": its action, "one": 1, "rows":[[chosen, name, what it does (if any)] ...]}}};
// running: the slot in use or 0
inline Str json(char running) {
    using namespace settings;
    Str values, gauges, buttons, grey, texts, lists;
    for (int i = 0; i < kBoxCount; ++i) values += item(values, kBoxes[i].action, boxTicked(i) ? "1" : "0");
    for (int c = 0; c < kChoiceCount; ++c) {
        const int now = choiceGet(kChoices[c]);
        Str options;
        for (int i = 0; i < kChoices[c].n; ++i)
            options += Str(i ? "," : "") + "[" + (i == now ? "1" : "0") + "," + web::Json::quote(kChoices[c].titles[i]) + (kChoices[c].about ? "," + web::Json::quote(kChoices[c].about[i]) : Str()) + "]";
        lists += item(lists, choiceList(kChoices[c]), "{\"action\":" + web::num((long long)choiceListAction(kChoices[c])) + ",\"one\":1,\"rows\":[" + options + "]}");
        lists += item(lists, kChoices[c].base, "{\"opens\":" + web::num((long long)kChoices[c].page) + ",\"rows\":[[" + web::Json::quote(kChoices[c].name) + "," + web::Json::quote(kChoices[c].shown[now]) + "]]}");
    }
    lists += item(lists, kOverlayRow, "{\"opens\":" + web::num((long long)kOverlayPage) + ",\"rows\":[[" + web::Json::quote(kOverlayRowName) + "," + web::Json::quote(kChoices[kOverlayChoice].shown[choiceGet(kChoices[kOverlayChoice])]) + "]]}");
    Str forwards;
    for (int i = 0; i < kForwardCount; ++i)
        forwards += Str(i ? "," : "") + "[" + (forwardTicked(i) ? "1" : "0") + "," + web::Json::quote(kForwards[i].title) + "," + web::Json::quote(kForwards[i].about) + "]";
    lists += item(lists, kForwardList, "{\"action\":" + web::num((long long)kForwardListAction) + ",\"rows\":[" + forwards + "]}");
    Str hudElems;
    for (int i = 0; i < kHudElemCount; ++i)
        hudElems += Str(i ? "," : "") + "[" + (hudElemTicked(i) ? "1" : "0") + "," + web::Json::quote(kHudElements[i].title) + "," + web::Json::quote(kHudElements[i].about) + "]";
    lists += item(lists, kHudElemList, "{\"action\":" + web::num((long long)kHudElemListAction) + ",\"rows\":[" + hudElems + "]}");
    const unsigned deviceList[3][2] = { { kUsbList, kUsbListAction }, { kForgetList, kForgetListAction }, { kBtList, kBtListAction } };
    const unsigned deviceEmpty[3] = { kUsbEmptyModel, kForgetEmptyModel, kBtEmptyModel };
    for (int i = 0; i < 3; ++i) {
        const Str rows = deviceRows(deviceList[i][0]);
        lists += item(lists, deviceList[i][0], "{\"action\":" + web::num((long long)deviceList[i][1]) + ",\"rows\":[" + rows + "]}");
        if (rows.empty()) texts += item(texts, deviceEmpty[i], web::Json::quote(kNoEntries));   // the page shows that line then
    }
    values += item(values, kGainAction, web::num((long long)(kGainMin + choiceGet(kGain) * kGainStep)));
    values += item(values, kNavGainAction, web::num((long long)(kGainMin + choiceGet(kNavGain) * kGainStep)));
    values += item(values, kDuckAction, web::num((long long)(kDuckMin + choiceGet(kDuck) * kDuckStep)));
    values += item(values, kDpiAction, web::num((long long)(kDpiMin + choiceGet(dpiChoice()) * kDpiStep)));
    values += item(values, kPadAction, web::num((long long)(kPadMin + choiceGet(kPad) * kPadStep)));
    gauges += item(gauges, kGainAction, "[" + web::Json::quote(kGain.name) + ",\" dB\"]");
    gauges += item(gauges, kNavGainAction, "[" + web::Json::quote(kNavGain.name) + ",\" dB\"]");
    gauges += item(gauges, kDuckAction, "[" + web::Json::quote(kDuck.name) + ",\" %\"]");
    gauges += item(gauges, kDpiAction, "[" + web::Json::quote(kDpi.name) + ",\"\"]");
    gauges += item(gauges, kPadAction, "[" + web::Json::quote(kPad.name) + ",\" %\"]");
    for (size_t i = 0; i < sizeof(kButtons) / sizeof(kButtons[0]); ++i) buttons += item(buttons, kButtons[i].action, web::Json::quote(kButtons[i].does));
    for (size_t i = 0; i < sizeof(kNotHere) / sizeof(kNotHere[0]); ++i) grey += (grey.empty() ? "" : ",") + web::num((long long)kNotHere[i]);
    for (int i = 0; i < kGreyedCount; ++i) if (greyed(kGreyed[i].checkbox)) grey += "," + web::num((long long)kGreyed[i].checkbox);
    const char other = slotOther(running);
    if (!slotHas(other, kSlotMain)) grey += "," + web::num((long long)kAboutButton);
    char line[4][96];
    for (int i = 0; i < 2; ++i) { slotLine((char)('a' + i), running, line[0], sizeof(line[0])); texts += item(texts, kAboutSlotModel[i], web::Json::quote(line[0])); }
    const Str name(1, (char)(other - 'a' + 'A'));
    texts += item(texts, kAboutButtonModel, web::Json::quote("Reboot and use slot " + name));
    texts += item(texts, kSlotAskModel, web::Json::quote("Reboot head unit and use slot " + name + "?"));
    if (loggingLines(line)) for (int i = 0; i < 4; ++i) texts += item(texts, kLogModel[i], web::Json::quote(line[i]));
    return "{\"values\":{" + values + "},\"gauges\":{" + gauges + "},\"buttons\":{" + buttons + "},\"greyed\":[" + grey + "],\"texts\":{" + texts + "},\"lists\":{" + lists + "}}";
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

enum Did { kUnknown, kDone, kWebServer, kReboot, kUninstall };   // kWebServer: its flag changed, what runs is to be made to fit it
// live: a gauge while it is moved
inline Did act(unsigned action, int value, bool live, char running) {
    using namespace settings;
    for (int i = 0; i < kBoxCount; ++i) if (kBoxes[i].action == action) {
        boxSet(i, value != 0);
        return kBoxes[i].flag == kFlagWebServer || kBoxes[i].flag == kFlagSshServer ? kWebServer : kDone;
    }
    // the lists: value = the row
    for (int c = 0; c < kChoiceCount; ++c) if (action == choiceListAction(kChoices[c])) {
        if (value < 0 || value >= kChoices[c].n) return kUnknown;
        choiceSet(kChoices[c], value);
        return kDone;
    }
    if (action == kForwardListAction) return forwardPush(value) ? kDone : kUnknown;
    if (action == kHudElemListAction) return hudElemPush(value) ? kDone : kUnknown;
    if (action == kUsbListAction) return devices::usbRowPush(value, false) ? kDone : kUnknown;
    if (action == kForgetListAction) return devices::usbRowPush(value, true) ? kDone : kUnknown;
    if (action == kBtListAction) return devices::btRowPush(value) ? kDone : kUnknown;
    if (action == kForgetOk) { devices::usbForgetMarked(); return kDone; }
    if (action == kGainAction) {
        const int i = gaugeStep(value, kGainMin, kGainStep, kGain.n);
        if (live) writeGainLive(i);
        else { choiceSet(kGain, i); ramFile(kGainLive, false); }
        return kDone;
    }
    if (action == kNavGainAction) {
        const int i = gaugeStep(value, kGainMin, kGainStep, kNavGain.n);
        if (live) writeNavGainLive(i);
        else { choiceSet(kNavGain, i); ramFile(kNavGainLive, false); }
        return kDone;
    }
    if (action == kDuckAction) {
        if (!live) choiceSet(kDuck, gaugeStep(value, kDuckMin, kDuckStep, kDuck.n));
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
    if (action == kPadAction) {
        if (greyed(3404)) return kUnknown;
        if (!live) choiceSet(kPad, gaugeStep(value, kPadMin, kPadStep, kPad.n));
        return kDone;
    }
    if (action == kResetYes) {
        const bool web = flagSet(kFlagWebServer) || flagSet(kFlagSshServer);
        devices::untickAll();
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
    if (action == 4473) return kUninstall;
    return kUnknown;
}

}   // namespace menu
#endif
