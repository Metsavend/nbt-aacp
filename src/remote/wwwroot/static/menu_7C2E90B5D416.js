// The plugin's menu (Settings), drawn out of iDrive's own XML: pages, rows, texts and which button opens which page. The values and
// what a click does: menu.hpp. Only what neither knows needs something here.
var menu_active = false, menu_xml, menu_values, menu_page, menu_drawn = "", menu_moving = false, menu_timer;
var menu_disp = null, menu_disp_tick = null, menu_disp_saved_note = "", menu_disp_sig = "";
const Menu_Root = "40";   // Settings
const Menu_Display_Page = "66";   // Display
const Menu_Disp_Presets = [
    { id: "1280x480",    title: "1280 \u00d7 480 (OEM Default)",            badge: "OEM 8:3",        desc: "Standard BMW 8.8\" / 10.25\" NBT screen (243 \u00d7 91 mm). Zero extra load." },
    { id: "1280x480_uw", title: "1280 \u00d7 480 \u00b7 14.9\" Ultrawide",  badge: "32:9 CarPlay",   desc: "Stock NBT coding + 14.9\" Android screen: fixes horizontal stretch & enables Apple Smart Display Zoom (360 \u00d7 100 mm)." },
    { id: "1440x540",    title: "1440 \u00d7 540 (Aftermarket 8:3)",        badge: "Hi-Res 8:3",     desc: "Sharper rendering for aftermarket displays coded to 1440 \u00d7 540 (274 \u00d7 102 mm)." },
    { id: "1440x540_uw", title: "1440 \u00d7 540 \u00b7 14.9\" Ultrawide",  badge: "Hi-Res 32:9",    desc: "1440 \u00d7 540 + 14.9\" ultrawide CarPlay scaling & Apple Smart Display Zoom (360 \u00d7 100 mm)." },
    { id: "1600x600",    title: "1600 \u00d7 600 (Aftermarket 8:3)",        badge: "Max LVDS",       desc: "Max HU_NBT LVDS resolution for displays coded to 10.25_1600x600 (304 \u00d7 114 mm)." },
    { id: "1600x600_uw", title: "1600 \u00d7 600 \u00b7 14.9\" Ultrawide",  badge: "14.9\" Best",    desc: "Best for 14.9\" screens coded to 10.25_1600x600: max sharpness + Apple Smart Display Zoom (360 \u00d7 100 mm)." }
];
function Menu_Disp_Label(id) {
    const p = Menu_Disp_Presets.find((x) => x.id === id);
    return p ? p.title : (id || "1280 \u00d7 480");
}
async function Menu_Disp_Fetch() {
    try {
        const r = await fetch(window.location.origin + "/display/resolution", { cache: "no-store" });
        if (r.ok) menu_disp = await r.json();
    } catch (e) { }
}
async function Menu_Disp_Post(url, body) {
    const error = document.getElementById("menuError");
    try {
        const r = await fetch(window.location.origin + url, { method: "POST", body: body ? new URLSearchParams(body) : "" });
        if (!r.ok) throw r.status + " " + r.statusText;
        menu_disp = await r.json();
        error.classList.add("d-none");
    } catch (e) {
        error.textContent = typeof e === "string" ? e : "[[No connection to the car.]]";
        error.classList.remove("d-none");
    }
    Menu_Disp_Render(true);
}
function Menu_Disp_Render(force) {
    const trialBox = document.getElementById("menuDispTrial");
    const card = document.getElementById("menuDispCard");
    const sig = menu_page + "|" + (menu_disp ? (menu_disp.preset + "|" + menu_disp.trial + "|" + menu_disp.prev + "|" + menu_disp.split + "|" + menu_disp.grid) : "null") + "|" + menu_disp_saved_note;
    if (!force && sig === menu_disp_sig) return;
    menu_disp_sig = sig;
    if (menu_disp_tick) { clearInterval(menu_disp_tick); menu_disp_tick = null; }
    if (trialBox) {
        if (menu_disp && menu_disp.trial && menu_disp.remaining > 0) {
            let left = Number(menu_disp.remaining) || 0;
            trialBox.classList.remove("d-none");
            trialBox.innerHTML = "";
            const row = document.createElement("div");
            row.className = "d-flex flex-wrap align-items-center justify-content-between gap-2";
            const msg = document.createElement("div");
            const strong = document.createElement("strong");
            strong.textContent = "Testing " + Menu_Disp_Label(menu_disp.preset) + " ";
            const cd = document.createElement("span");
            cd.textContent = "\u2014 auto-reverting to " + Menu_Disp_Label(menu_disp.prev) + " in " + left + "s if not confirmed.";
            msg.append(strong, cd);
            const btns = document.createElement("div");
            btns.className = "d-flex gap-2";
            const keepBtn = document.createElement("button");
            keepBtn.type = "button";
            keepBtn.className = "btn btn-sm btn-success";
            keepBtn.textContent = "Keep Resolution";
            keepBtn.addEventListener("click", async () => {
                keepBtn.disabled = true;
                const chosen = menu_disp && menu_disp.preset;
                await Menu_Disp_Post("/display/confirm");
                menu_disp_saved_note = (chosen && !chosen.startsWith("1280x480"))
                    ? "Saved (" + Menu_Disp_Label(chosen) + "). Active now \u2014 reboot once for native 1:1 hardware buffer sharpness."
                    : "Saved (" + Menu_Disp_Label(chosen) + ").";
                Menu_Disp_Render();
            });
            const revBtn = document.createElement("button");
            revBtn.type = "button";
            revBtn.className = "btn btn-sm btn-outline-dark";
            revBtn.textContent = "Revert Now";
            revBtn.addEventListener("click", async () => {
                revBtn.disabled = true;
                menu_disp_saved_note = "";
                await Menu_Disp_Post("/display/revert");
            });
            btns.append(keepBtn, revBtn);
            row.append(msg, btns);
            trialBox.append(row);
            menu_disp_tick = setInterval(() => {
                left -= 1;
                if (left <= 0) {
                    clearInterval(menu_disp_tick);
                    menu_disp_tick = null;
                    cd.textContent = "\u2014 reverting now...";
                    setTimeout(async () => { await Menu_Disp_Fetch(); Menu_Disp_Render(); }, 1000);
                } else {
                    cd.textContent = "\u2014 auto-reverting to " + Menu_Disp_Label(menu_disp.prev) + " in " + left + "s if not confirmed.";
                }
            }, 1000);
        } else {
            trialBox.classList.add("d-none");
            trialBox.innerHTML = "";
        }
    }
    if (!card) return;
    if (menu_page !== Menu_Display_Page || !menu_disp) {
        card.classList.add("d-none");
        return;
    }
    card.classList.remove("d-none");
    card.innerHTML = "";
    const hdr = document.createElement("div");
    hdr.className = "card-header d-flex justify-content-between align-items-center";
    hdr.innerHTML = '<span><i class="fa-solid fa-display me-2"></i>Resolution &amp; CarPlay Ultrawide (Aftermarket Screens)</span>' +
                    '<span class="badge text-bg-primary">' + Menu_Disp_Label(menu_disp.preset) + '</span>';
    card.append(hdr);
    if (menu_disp.split) {
        const warn = document.createElement("div");
        warn.className = "alert alert-info rounded-0 mb-0 py-2 small";
        warn.textContent = "Split Screen (800\u00d7480) is currently selected above. Switch Layout to Full Screen to use custom resolutions.";
        card.append(warn);
    }
    if (menu_disp_saved_note) {
        const ok = document.createElement("div");
        ok.className = "alert alert-success rounded-0 mb-0 py-2 small";
        ok.textContent = menu_disp_saved_note;
        card.append(ok);
    }
    const list = document.createElement("div");
    list.className = "list-group list-group-flush";
    Menu_Disp_Presets.forEach((p) => {
        const active = menu_disp.preset === p.id;
        const btn = document.createElement("button");
        btn.type = "button";
        btn.className = "list-group-item list-group-item-action" + (active ? " active" : "");
        const top = document.createElement("div");
        top.className = "d-flex justify-content-between align-items-center";
        const title = document.createElement("span");
        title.className = "fw-semibold";
        title.textContent = (active ? "\u2713 " : "") + p.title;
        const badge = document.createElement("span");
        badge.className = "badge " + (active ? "text-bg-light" : "text-bg-secondary");
        badge.textContent = p.badge;
        top.append(title, badge);
        const desc = document.createElement("div");
        desc.className = "small " + (active ? "text-white-50" : "text-secondary");
        desc.textContent = p.desc;
        btn.append(top, desc);
        btn.addEventListener("click", async () => {
            if (menu_disp && menu_disp.preset === p.id) return;
            menu_disp_saved_note = "";
            btn.disabled = true;
            await Menu_Disp_Post("/display/resolution", { preset: p.id });
        });
        list.append(btn);
    });
    card.append(list);
    const testBar = document.createElement("div");
    testBar.className = "card-body border-top d-flex flex-wrap align-items-center justify-content-between gap-2 py-2";
    const testInfo = document.createElement("div");
    testInfo.className = "small";
    testInfo.innerHTML = '<strong><i class="fa-solid fa-ruler-combined me-1"></i>Pixel &amp; Edge Calibration Grid</strong><div class="text-secondary">Shows exact corner px, 100 px edge rulers, 40 px bezel margins &amp; a 1:1 circle on the live CarPlay/AA screen.</div>';
    const gridBtn = document.createElement("button");
    gridBtn.type = "button";
    gridBtn.className = menu_disp.grid ? "btn btn-sm btn-warning" : "btn btn-sm btn-outline-primary";
    gridBtn.innerHTML = menu_disp.grid
        ? '<i class="fa-solid fa-eye-slash me-1"></i>Hide Test Grid'
        : '<i class="fa-solid fa-border-all me-1"></i>Show Pixel Test Grid';
    gridBtn.addEventListener("click", async () => {
        gridBtn.disabled = true;
        await Menu_Disp_Post("/display/grid", { on: menu_disp.grid ? "0" : "1" });
    });
    testBar.append(testInfo, gridBtn);
    card.append(testBar);
    const ftr = document.createElement("div");
    ftr.className = "card-footer small text-secondary";
    ftr.textContent = "Safe test mode: switches live in ~2s and auto-reverts after 30s if not confirmed. HU_NBT LVDS hardware max is 1600\u00d7600 (2560\u00d7720 panels scale from 1600\u00d7600 or 1280\u00d7480).";
    card.append(ftr);
}
const Menu_Ask = { "3301": "[[This ends the web server, and with it this page. It can be enabled again only in iDrive. Go on?]]",
    "731": "[[All settings get their default values. That ends the web server too, and with it this page. Go on?]]" };

const Menu_State = (id) => menu_xml.querySelector('hmiState[id="' + id + '"]');
const Menu_Target = (action) => { const a = menu_xml.querySelector('hmiAction[id="' + action + '"]'); return a && Menu_State(a.getAttribute("target")); };
const Menu_Rows = (state) => [...state.querySelector("components").children];
const Menu_Value = (row) => menu_values.values[row.getAttribute("action")];

function Menu_Text(row) {
    const own = menu_values.texts[row.getAttribute("model")];
    return own !== undefined ? own : row.getAttribute("text") || "";
}
// A list of the XML, its rows from menu.hpp: a row with its value at the right that opens a page ("opens"), or rows with a
// tick each (one of them: "one"; then what the row does under its name, if it has that), whose click sends the list's
// action with the row
function Menu_List(row) {
    const list = (menu_values.lists || {})[row.getAttribute("id")], id = "menu" + row.getAttribute("id") + "_";
    if (!list) return [];
    return list.rows.map((r, i) => {
        if (list.opens) {
            const b = document.createElement("button"), value = document.createElement("span");
            b.type = "button";
            b.id = id + i;
            b.className = "list-group-item list-group-item-action d-flex justify-content-between align-items-center";
            value.className = "badge text-bg-secondary ms-auto me-2";
            value.textContent = r[1];
            b.append(r[0], value);
            b.insertAdjacentHTML("beforeend", '<i class="fa-solid fa-chevron-right text-secondary"></i>');
            b.addEventListener("click", () => Menu_Open(String(list.opens)));
            return b;
        }
        const item = document.createElement("div"), box = document.createElement("div"), label = document.createElement("label"), input = document.createElement("input");
        item.className = "list-group-item";
        box.className = "form-check mb-0";
        input.type = list.one ? "radio" : "checkbox";
        if (list.one) input.name = id;
        input.id = label.htmlFor = id + i;
        input.className = "form-check-input";
        input.checked = r[0] == 1;
        label.className = "form-check-label w-100";
        label.textContent = r[1];
        if (r[2]) {
            const about = document.createElement("div");
            about.className = "small text-secondary";
            about.textContent = r[2];
            label.append(about);
        }
        input.addEventListener("change", () => Menu_Send(list.action, i));
        box.append(input, label);
        item.append(box);
        return item;
    });
}
async function Menu_Send(action, value, live) {
    const error = document.getElementById("menuError");
    let d = { ok: false, message: "[[No connection to the car.]]" };
    try {
        const r = await fetch(window.location.origin + "/menu", { method: "POST", body: new URLSearchParams({ action: action, value: value, live: live ? 1 : 0 }) });
        d = r.ok ? await r.json() : { ok: false, message: r.status + " " + r.statusText };
    } catch (e) { }
    if (live) return d;
    error.classList.toggle("d-none", d.ok);
    error.textContent = d.message;
    menu_drawn = "";
    await Menu_Load();
    return d;
}
function Menu_Row(row) {
    const kind = row.tagName, action = row.getAttribute("action"), value = Menu_Value(row), text = Menu_Text(row), id = "menu" + row.getAttribute("id");
    const hidden = [...row.querySelectorAll("property")].some((p) => p.getAttribute("id") == "3" && p.getAttribute("value") == "false");
    if (kind == "list") return Menu_List(row);
    if (kind == "label") {
        if (!text || (hidden && menu_values.texts[row.getAttribute("model")] === undefined)) return null;
        const div = document.createElement("div");
        div.className = "list-group-item text-secondary";
        div.textContent = text;
        return div;
    }
    const does = menu_values.buttons[action], target = kind == "button" && !does ? Menu_Target(action) : null;
    const off = menu_values.greyed.includes(Number(row.getAttribute("id"))) || (kind == "button" ? !does && !target : value === undefined);
    if (kind == "button") {
        const b = document.createElement("button");
        b.type = "button";
        b.className = "list-group-item list-group-item-action d-flex justify-content-between align-items-center";
        b.disabled = off;
        b.append(text);
        if (target) b.insertAdjacentHTML("beforeend", '<i class="fa-solid fa-chevron-right text-secondary"></i>');
        b.addEventListener("click", async () => {
            if (target) { Menu_Open(target.id || target.getAttribute("id")); return; }
            if (does == "back") { Menu_Back(); return; }
            if (Menu_Ask[action] && !(await Ui_Confirm(Menu_Ask[action]))) return;
            b.disabled = true;
            const d = await Menu_Send(action, 1);
            if (does == "reboot" || does == "slot" || does == "uninstall") Ui_Alert((d.ok ? "[[The system is now rebooting. Refresh the page after approximately 1 minute.]]" : "[[The head unit could not be rebooted.]]") + "\n\n" + (d.message || ""));
            else if (d.ok) Menu_Back();
        });
        return b;
    }
    const item = document.createElement("div"), label = document.createElement("label"), input = document.createElement("input");
    item.className = "list-group-item";
    input.id = label.htmlFor = id;
    input.disabled = off;
    if (kind == "gauge") {
        const m = menu_xml.querySelector('raGaugeModel[id="' + row.getAttribute("model") + '"]'), about = menu_values.gauges[action] || ["?", ""];
        const show = () => { label.textContent = about[0] + (off ? "" : ": " + (Number(m.getAttribute("min")) < 0 && input.value > 0 ? "+" : "") + input.value + about[1]); };
        input.type = "range";
        input.className = "form-range";
        input.min = m.getAttribute("min");
        input.max = m.getAttribute("max");
        input.step = m.getAttribute("increment");
        input.value = off ? m.getAttribute("value") : value;
        let sent = Promise.resolve(), next;
        input.addEventListener("input", () => {              // heard at once; one request after the other, the last value always
            menu_moving = true;
            show();
            if (next === undefined && row.getAttribute("changeAction")) sent = sent.then(() => { const v = next; next = undefined; return Menu_Send(action, v, true); });
            next = input.value;
        });
        input.addEventListener("change", async () => { await sent; menu_moving = false; Menu_Send(action, input.value); });
        show();
        item.append(label, input);
    } else if (kind == "checkbox" || kind == "radiobutton") {
        const box = document.createElement("div");
        box.className = "form-check mb-0";
        input.type = kind == "checkbox" ? "checkbox" : "radio";
        input.name = kind == "checkbox" ? id : "menuChoice";
        input.className = "form-check-input";
        input.checked = value == 1;
        label.className = "form-check-label w-100";
        label.textContent = text;
        input.addEventListener("change", async () => {
            if (!input.checked && Menu_Ask[action] && !(await Ui_Confirm(Menu_Ask[action]))) { input.checked = true; return; }
            Menu_Send(action, input.checked ? 1 : 0);
        });
        box.append(input, label);
        item.append(box);
    } else return null;                                      // a kind of control this page has not seen yet
    return item;
}
function Menu_Draw() {
    const now = menu_page + JSON.stringify(menu_values), state = Menu_State(menu_page);
    if (now == menu_drawn || menu_moving) return;            // the same: the row under the mouse stays
    menu_drawn = now;
    const focus = document.activeElement && document.activeElement.id;
    document.getElementById("menuTitle").textContent = state.getAttribute("text");
    document.getElementById("menuBack").disabled = menu_page == Menu_Root;
    document.getElementById("menuList").replaceChildren(...Menu_Rows(state).flatMap(Menu_Row).filter((r) => r));
    if (focus && focus.startsWith("menu") && document.getElementById(focus)) document.getElementById(focus).focus();
    Menu_Disp_Render(true);
}
function Menu_Open(id) {
    menu_page = id;
    if (id === Menu_Display_Page) Menu_Disp_Fetch().then(Menu_Disp_Render);
    Menu_Draw();
}
function Menu_Back() {
    const parent = Menu_State(menu_page).getAttribute("parentId");
    if (menu_page != Menu_Root && Menu_State(parent)) Menu_Open(parent);
}
async function Menu_Load() {
    const error = document.getElementById("menuError");
    try {
        if (!menu_xml) {
            const x = await fetch(window.location.origin + "/menu.xml", { cache: "no-store" });
            if (!x.ok) throw "[[The menu of the installed version was not found.]]";
            const xml = new DOMParser().parseFromString(await x.text(), "text/xml");
            if (xml.querySelector("parsererror")) throw "[[The menu of the installed version was not found.]]";
            menu_xml = xml;
            menu_page = Menu_Root;
        }
        const r = await fetch(window.location.origin + "/menu", { cache: "no-store" });
        if (!r.ok) throw r.status + " " + r.statusText;
        menu_values = await r.json();
        if (menu_page === Menu_Display_Page || (menu_disp && menu_disp.trial) || !menu_disp)
            await Menu_Disp_Fetch();
        Menu_Draw();
        Menu_Disp_Render();
    } catch (e) {
        error.textContent = typeof e == "string" ? e : "[[No connection to the car.]]";
        error.classList.remove("d-none");
    }
}
async function Menu_Follow() {                               // what is changed in iDrive meanwhile; only while this tab is in front
    clearTimeout(menu_timer);
    if (!menu_active || document.hidden) return;
    if (!menu_moving) await Menu_Load();
    clearTimeout(menu_timer);
    menu_timer = setTimeout(Menu_Follow, 2000);
}
function Menu_Display(e) {
    displayDefault(e);
    menu_active = true;
    document.getElementById("menuError").classList.add("d-none");
    Menu_Follow();
    if (e) updateUrl(e);
}
document.getElementById("menuBack").addEventListener("click", Menu_Back);
document.addEventListener("visibilitychange", Menu_Follow);
cbDisplayDefault.push(() => { menu_active = false; if (menu_disp_tick) { clearInterval(menu_disp_tick); menu_disp_tick = null; } });
