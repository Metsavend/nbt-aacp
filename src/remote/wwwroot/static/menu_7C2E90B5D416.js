// The plugin's menu (Settings), drawn out of iDrive's own XML: pages, rows, texts and which button opens which page. The values and
// what a click does: menu.hpp. Only what neither knows needs something here.
var menu_active = false, menu_xml, menu_values, menu_page, menu_drawn = "", menu_moving = false, menu_timer;
const Menu_Root = "40";   // Settings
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
}
function Menu_Open(id) { menu_page = id; Menu_Draw(); }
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
        Menu_Draw();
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
cbDisplayDefault.push(() => { menu_active = false; });
