// The live view: iDrive's picture and its controller (nbt_remote.cpp).
var idrive_active = false;      // the tab is in front
var idrive_held = new Set();    // keys that are down
var idrive_turns = 0;           // detents not sent yet, right is positive
var idrive_turnTimer;

function Idrive_Send(action, content) {
    if (socket !== undefined && socket.readyState === WebSocket.OPEN)
        socket.send(JSON.stringify({ "action": action, "content": JSON.stringify(content) }));
}

function idrive_onButtonEvent(id, status) {
    if (status == [[IDRIVE_KEY_IS_PRESSED]]) {
        if (idrive_held.has(id)) return;    // the keyboard's repeat
        idrive_held.add(id);
    } else if (!idrive_held.delete(id)) return;
    // a long press is a late release: iDrive takes the time itself
    Idrive_Send("idrive_onButtonEvent", { "id": id, "status": status });
}

function Idrive_ReleaseAll() {
    for (const id of [...idrive_held]) idrive_onButtonEvent(id, [[IDRIVE_KEY_IS_DEPRESSED]]);
}

function Idrive_Turn(detents) {
    idrive_turns += detents;
    if (idrive_turnTimer === undefined) idrive_turnTimer = setTimeout(() => {
        const n = idrive_turns;
        idrive_turnTimer = undefined;
        idrive_turns = 0;
        if (n) Idrive_Send("idrive_onButtonEvent", { "id": n < 0 ? [[IDRIVE_KEY_TURN_LEFT]] : [[IDRIVE_KEY_TURN_RIGHT]], "status": Math.abs(n) });
    }, 60);
}

function Idrive_View() {
    const on = idrive_active && !document.hidden;
    Idrive_Send("idrive_view", { "on": on ? 1 : 0, "fps": Number(document.getElementById("idriveFps").value) });
    if (!on) Idrive_ReleaseAll();
}

function Idrive_Message(text) {
    document.getElementById("idriveMessage").textContent = text;
    document.getElementById("imgIdrive").style.opacity = text ? 0.4 : 1;
}

var idrive_screen;              // what the canvas shows, an ImageData

function Idrive_Qoi(b, at, px) {    // QOI (qoiformat.org) from b[at] on into px, RGBA as 32 bit numbers; FF: pixels that stay (frame.hpp)
    const seen = new Uint32Array(64), n = px.length;
    let r = 0, g = 0, l = 0, c = 0xFF000000, i = 0;
    while (i < n) {
        if (at >= b.length) throw new Error("too short");
        const v = b[at++];
        if (v >= 0xC0 && v < 0xFE) {
            const end = i + (v & 63) + 1;
            px.fill(c, i, end);
            i = end;
            continue;
        }
        if (v == 0xFF) { const w = b[at++]; i += w < 0x80 ? w + 1 : ((w & 127) << 8 | b[at++]) + 129; continue; }
        if (v == 0xFE) { r = b[at++]; g = b[at++]; l = b[at++]; }
        else if (v < 0x40) { c = seen[v]; r = c & 255; g = c >>> 8 & 255; l = c >>> 16 & 255; px[i++] = c; continue; }
        else if (v < 0x80) { r = r + (v >> 4 & 3) - 2 & 255; g = g + (v >> 2 & 3) - 2 & 255; l = l + (v & 3) - 2 & 255; }
        else {
            const w = b[at++], dg = (v & 63) - 32;
            r = r + dg + (w >> 4) - 8 & 255; g = g + dg & 255; l = l + dg + (w & 15) - 8 & 255;
        }
        c = (0xFF000000 | l << 16 | g << 8 | r) >>> 0;
        seen[(r * 3 + g * 5 + l * 7 + 255 * 11) & 63] = c;
        px[i++] = c;
    }
}

function Idrive_Picture(data) {     // the part of the screen that changed (nbt_remote.cpp, pictureMessage)
    const v = new DataView(data), at = (i) => v.getUint16(i, true), seq = v.getUint32(0, true);
    try {
        const canvas = document.getElementById("imgIdrive"), context = canvas.getContext("2d");
        const x = at(4), y = at(6), w = at(8), h = at(10), width = at(12), height = at(14);
        if (!idrive_screen || idrive_screen.width != width || idrive_screen.height != height) {
            canvas.width = width;
            canvas.height = height;
            idrive_screen = new ImageData(width, height);
        }
        const bytes = new Uint8Array(data), screen = new Uint32Array(idrive_screen.data.buffer);
        if (at(20)) Idrive_Qoi(bytes, 22, screen);
        else {
            const part = new Uint32Array(w * h);
            Idrive_Qoi(bytes, 22, part);
            for (let i = 0; i < h; ++i) screen.set(part.subarray(i * w, (i + 1) * w), (y + i) * width + x);
        }
        context.putImageData(idrive_screen, 0, 0, x, y, w, h);
        document.getElementById("idriveShot").textContent = "(" + at(18) + " ms)";
        document.getElementById("idrivePause").classList.toggle("d-none", !at(18));
        Idrive_Message("");
        Idrive_Send("idrive_ack", { "seq": seq });
    } catch (e) {
        Idrive_Send("idrive_ack", { "seq": -1 });   // all of it again
    }
}

function Idrive_Display(e) {
    displayDefault(e);
    idrive_active = true;
    Idrive_View();
    if (e) updateUrl(e);
}

cbDisplayDefault.push((e) => {
    if (!idrive_active) return;
    idrive_active = false;
    Idrive_View();
});
cbSocketOnOpen.push((event) => {
    idrive_held.clear();        // the server let them go with the old connection
    Idrive_View();
});
cbSocketOnMessage.push((event) => {
    if (typeof event.data != "string") {    // ReconnectingWebSocket hands binary messages on as a Blob
        (event.data instanceof Blob ? event.data.arrayBuffer() : Promise.resolve(event.data)).then(Idrive_Picture);
        return;
    }
    const data = JSON.parse(event.data);
    if (data.action == "idrive_error") Idrive_Message(data.data);
});
cbSocketOnClose.push((event) => {
    Idrive_Message("[[No connection to the car.]]");
});

for (const el of document.querySelectorAll("[data-idrive-key]")) {
    const id = Number(el.dataset.idriveKey);
    el.addEventListener("pointerdown", (e) => {
        if (e.button) return;
        e.preventDefault();
        el.setPointerCapture(e.pointerId);
        idrive_onButtonEvent(id, [[IDRIVE_KEY_IS_PRESSED]]);
    });
    for (const up of ["pointerup", "pointercancel", "lostpointercapture"]) el.addEventListener(up, () => idrive_onButtonEvent(id, [[IDRIVE_KEY_IS_DEPRESSED]]));
    el.addEventListener("contextmenu", (e) => e.preventDefault());
}
for (const el of document.querySelectorAll("[data-idrive-turn]")) {
    el.addEventListener("click", () => Idrive_Turn(Number(el.dataset.idriveTurn) == [[IDRIVE_KEY_TURN_LEFT]] ? -1 : 1));
}
document.getElementById("imgIdrive").addEventListener("wheel", (e) => {
    e.preventDefault();
    if (e.deltaY) Idrive_Turn(e.deltaY > 0 ? 1 : -1);
}, { passive: false });

const idrive_keyboard = {
    "ArrowLeft": [[IDRIVE_KEY_TILT_LEFT]], "ArrowRight": [[IDRIVE_KEY_TILT_RIGHT]], "Enter": [[IDRIVE_KEY_PUSH]],
    "Escape": [[IDRIVE_KEY_BACK]], "Backspace": [[IDRIVE_KEY_BACK]], "KeyM": [[IDRIVE_KEY_MENU]], "KeyO": [[IDRIVE_KEY_OPTION]],
    "Digit1": [[IDRIVE_KEY_MEDIA]], "Digit2": [[IDRIVE_KEY_RADIO]], "Digit3": [[IDRIVE_KEY_TEL]], "Digit4": [[IDRIVE_KEY_NAV]],
};
document.addEventListener("keydown", (e) => {
    if (!idrive_active || e.ctrlKey || e.altKey || e.metaKey) return;
    if (e.target.id == "idriveFps") e.target.blur();
    if (e.code == "ArrowUp" || e.code == "ArrowDown") {
        if (e.shiftKey) idrive_onButtonEvent(e.code == "ArrowUp" ? [[IDRIVE_KEY_TILT_UP]] : [[IDRIVE_KEY_TILT_DOWN]], [[IDRIVE_KEY_IS_PRESSED]]);
        else Idrive_Turn(e.code == "ArrowUp" ? -1 : 1);
    } else if (e.code in idrive_keyboard) idrive_onButtonEvent(idrive_keyboard[e.code], [[IDRIVE_KEY_IS_PRESSED]]);
    else return;
    e.preventDefault();
});
document.addEventListener("keyup", (e) => {
    if (e.code == "ArrowUp") idrive_onButtonEvent([[IDRIVE_KEY_TILT_UP]], [[IDRIVE_KEY_IS_DEPRESSED]]);
    else if (e.code == "ArrowDown") idrive_onButtonEvent([[IDRIVE_KEY_TILT_DOWN]], [[IDRIVE_KEY_IS_DEPRESSED]]);
    else if (e.code in idrive_keyboard) idrive_onButtonEvent(idrive_keyboard[e.code], [[IDRIVE_KEY_IS_DEPRESSED]]);
});
window.addEventListener("blur", Idrive_ReleaseAll);
document.addEventListener("visibilitychange", Idrive_View);

{
    const fps = document.getElementById("idriveFps"), label = () => { document.getElementById("idriveFpsValue").textContent = fps.value; };
    fps.max = [[_maxFps]];
    fps.value = [[_fps]];
    fps.addEventListener("input", label);
    fps.addEventListener("change", () => { label(); Idrive_View(); });
    label();
}

// ---- the sound of CarPlay / Android Auto (sound.hpp): a WebSocket of its own, /sound, pieces of 20 ms one after the other. Over http a
// browser has no AudioWorklet; pieces that begin exactly where the one before ends do as well. A context for each output, at its
// rate, so that the pieces are not converted one by one, which would be heard at their edges.
var sound_socket, sound_outs = {}, sound_last = 0, sound_timer;
const Sound_Lead = 0.12, Sound_Most = 0.45;                  // seconds of reserve; with more it catches up

function Sound_Out(output, rate) {
    let o = sound_outs[output];
    if (o && o.rate == rate) return o;
    if (o) o.context.close();
    const Context = window.AudioContext || window.webkitAudioContext;
    o = sound_outs[output] = { rate: rate, context: new Context({ sampleRate: rate, latencyHint: "interactive" }), at: 0, late: 0, catching: false };
    o.context.resume();
    return o;
}
function Sound_Piece(data) {
    const v = new DataView(data), rate = v.getUint32(4, true), pcm = new Int16Array(data, 8), n = pcm.length >> 1;
    const o = Sound_Out(v.getUint8(0), rate), now = o.context.currentTime;
    sound_last = Date.now();
    if (o.at < now + 0.005) { o.at = now + Sound_Lead; ++o.late; }
    else if (o.at > now + Sound_Most) o.catching = true;
    if (o.catching && o.at > now + Sound_Lead) return;
    o.catching = false;
    const buffer = o.context.createBuffer(2, n, rate), left = buffer.getChannelData(0), right = buffer.getChannelData(1);
    for (let i = 0; i < n; ++i) { left[i] = pcm[2 * i] / 32768; right[i] = pcm[2 * i + 1] / 32768; }
    const source = o.context.createBufferSource();
    source.buffer = buffer;
    source.connect(o.context.destination);
    source.start(o.at);
    o.at += n / rate;
}
function Sound_Show() {
    const b = document.getElementById("soundButton");
    b.classList.toggle("btn-primary", !!sound_socket);
    b.classList.toggle("btn-outline-dark", !sound_socket);
    document.getElementById("soundText").textContent = !sound_socket ? "" : sound_socket.readyState > 1 ? "[[No connection to the car.]]" :
        Date.now() - sound_last < 1500 ? "" : "[[No CarPlay / Android Auto sound at the moment. Other sources and calls are not sent.]]";
}
function Sound_Connect() {
    const ws = sound_socket = new WebSocket(addr + "/sound?tok=" + wsTok);
    ws.binaryType = "arraybuffer";
    ws.onmessage = (event) => { if (ws === sound_socket && typeof event.data != "string") Sound_Piece(event.data); };
    ws.onclose = () => { if (ws === sound_socket) setTimeout(() => { if (ws === sound_socket) Sound_Connect(); }, 2000); };
}
document.getElementById("soundButton").addEventListener("click", () => {
    if (sound_socket) {
        const ws = sound_socket;
        sound_socket = undefined;
        ws.close();
        for (const o of Object.values(sound_outs)) o.context.close();
        sound_outs = {};
        clearInterval(sound_timer);
    } else {
        Sound_Out(0, 44100);                                 // in the click: else the browser keeps it silent
        Sound_Out(1, 48000);
        sound_last = Date.now();
        Sound_Connect();
        sound_timer = setInterval(Sound_Show, 500);
    }
    Sound_Show();
});

// ---- the car's volume (volume.hpp): a step for a click, more while it is held
{
    let timer;
    const stop = () => { clearTimeout(timer); };
    for (const b of document.querySelectorAll("[data-volume]")) {
        const key = Number(b.dataset.volume), step = () => Idrive_Send("volume", { "key": key });
        const again = () => { step(); timer = setTimeout(again, 200); };
        b.addEventListener("pointerdown", (e) => { if (e.button) return; stop(); step(); if (key) timer = setTimeout(again, 500); });
        b.addEventListener("click", (e) => { if (!e.detail) step(); });          // the keyboard
        for (const end of ["pointerup", "pointerleave", "pointercancel"]) b.addEventListener(end, stop);
    }
    window.addEventListener("blur", stop);
}
cbSocketOnMessage.push((event) => {
    if (typeof event.data != "string" || !event.data.startsWith('{"action":"volume')) return;
    const m = JSON.parse(event.data), d = m.data;
    document.getElementById("volumeLevel").textContent = m.action == "volume_error" ? d : (d.phone ? "[[Phone]] " : "") + (d.muted ? "[[muted]]" : d.level + " / " + d.max);
});
document.getElementById("pdcButton").addEventListener("click", () => Idrive_Send("pdc", {}));

// ---- this computer's microphone to CarPlay / Android Auto (mic_tap.h): 16 kHz mono, 16 bit, a piece every ~40 ms over /mic. Browsers
// give the microphone only to https pages.
var mic_socket, mic_stream, mic_context;
function Mic_Stop() {
    if (mic_socket) { const ws = mic_socket; mic_socket = undefined; ws.close(); }
    if (mic_stream) mic_stream.getTracks().forEach((t) => t.stop());
    if (mic_context) mic_context.close();
    mic_stream = mic_context = undefined;
    Mic_Show();
}
function Mic_Show(text) {
    const b = document.getElementById("micButton");
    b.classList.toggle("btn-danger", !!mic_socket);
    b.classList.toggle("btn-outline-dark", !mic_socket);
    if (text !== undefined || mic_socket) document.getElementById("soundText").textContent = text !== undefined ? text : "[[The microphone goes to CarPlay / Android Auto while the phone listens (Siri, Google Assistant, a call).]]";
}
async function Mic_Start() {
    if (!window.isSecureContext || !navigator.mediaDevices) {
        const https = "https://" + window.location.hostname + ":" + (window.location.port || 80) + window.location.pathname + window.location.search;
        if (await Ui_Confirm("[[Browsers give the microphone only to https pages. Open this page over https? The browser asks once whether to trust the car's certificate.]]")) window.location.href = https;
        return;
    }
    try {
        mic_stream = await navigator.mediaDevices.getUserMedia({ audio: { echoCancellation: true, noiseSuppression: true, autoGainControl: true, channelCount: 1 } });
    } catch (e) { Mic_Show("[[No microphone:]] " + e.message); return; }
    const Context = window.AudioContext || window.webkitAudioContext;
    mic_context = new Context();
    const source = mic_context.createMediaStreamSource(mic_stream), node = mic_context.createScriptProcessor(2048, 1, 1), step = mic_context.sampleRate / 16000;
    let at = 0;
    node.onaudioprocess = (e) => {
        const input = e.inputBuffer.getChannelData(0), out = new Int16Array(Math.ceil(input.length / step) + 1);
        let n = 0;
        for (; at < input.length; at += step) {           // the average of what each 16 kHz sample covers
            const from = Math.floor(at), to = Math.min(input.length, Math.max(from + 1, Math.floor(at + step)));
            let sum = 0;
            for (let i = from; i < to; ++i) sum += input[i];
            out[n++] = Math.max(-32768, Math.min(32767, Math.round(sum / (to - from) * 32767)));
        }
        at -= input.length;
        if (mic_socket && mic_socket.readyState === WebSocket.OPEN && mic_socket.bufferedAmount < 32000) mic_socket.send(out.buffer.slice(0, n * 2));
    };
    source.connect(node);
    node.connect(mic_context.destination);                 // silent: only so that it runs
    const ws = mic_socket = new WebSocket(addr + "/mic?tok=" + wsTok);
    ws.onclose = () => { if (ws === mic_socket) { mic_socket = undefined; Mic_Stop(); Mic_Show("[[No connection to the car.]]"); } };
    Mic_Show();
}
document.getElementById("micButton").addEventListener("click", () => { if (mic_socket) Mic_Stop(); else Mic_Start(); });
document.getElementById("voiceButton").addEventListener("click", () => Idrive_Send("voice", {}));

// ---- the simulated instrument cluster (nbt_remote's cluster_scene / cluster_list while this page shows the picture): what
// nbt_cluster drew there, as the commands that went to the cluster (cluster_scene.hpp), and nbt_knob's list. Placed as on
// a plain 6WA with BMW's shapes (its areas measured off the owner's photos, 2026-12-19: the picture's area 0x09 / 0x0A
// at 0,0, 227 x 161; BMW's bar 0x16 at 200,42, 14 x 82; the distance right-aligned to x 306, its unit from x 316, both on
// y 86..114; the street from x 235, y 124..157). The car's own gauges and traffic signs are not known: the signs' column
// is only outlined. Other clusters: the areas at 0,0.
var cluster_scene = null, cluster_list = null;
const Cluster_K = 2, Cluster_X = 34, Cluster_Y = 10;   // canvas pixels per cluster pixel, where the area's 0,0 is
const Cluster_Colours = { 2: "#e12237", 3: "#5c1417", 4: "#f2f2e6", 5: "#bcbcbc", 6: "#787878", 7: "#c6c6c6", 8: "#444444",
                          10: "#0a0a0a", 11: "#e3262b" };   // the 6WA's: 04 white, 0A black, 0B red (car-tested)
function Cluster_Colour(i) { return Cluster_Colours[i] || "#f2f2e6"; }
function Cluster_Draw() {
    const cv = document.getElementById("clusterSim");
    if (!cv) return;
    const g = cv.getContext("2d");
    g.setTransform(1, 0, 0, 1, 0, 0);
    g.fillStyle = "#000";
    g.fillRect(0, 0, cv.width, cv.height);
    g.setTransform(Cluster_K, 0, 0, Cluster_K, Cluster_X * Cluster_K, Cluster_Y * Cluster_K);
    const L = cluster_list;
    if (L && L.open && L.format) Cluster_List(g, L);
    else Cluster_Nav(g, cluster_scene);
}
function Cluster_Text(g, text, x, y, size, align, colour) {
    g.font = "bold " + size + "px Arial, Helvetica, sans-serif";
    g.textAlign = align;
    g.textBaseline = "alphabetic";
    g.fillStyle = colour || "#f2f2e6";
    g.fillText(text, x, y);
}
function Cluster_Nav(g, sc) {
    g.strokeStyle = "rgba(255,255,255,0.12)";   // the car's own sign column (not ours), outlined
    g.lineWidth = 1;
    for (const y of [44, 96]) { g.beginPath(); g.arc(27, y, 26, 0, 2 * Math.PI); g.stroke(); }
    if (!sc) { Cluster_Text(g, "[[Nothing from us in the cluster]]", 120, 90, 12, "center", "#666"); return; }
    const wide = sc.kind == "6wa-wide", sixwa = sc.kind != "6wb", inst = sc.inst || {};
    const shown = (n) => !inst[n] || inst[n].v == 1;
    for (const n of Object.keys(inst)) {
        const it = inst[n];
        if (!it.v || (wide && n != 9 && n != 10)) continue;
        for (const p of it.p) {
            const type = p[0], fill = p[1], line = p[2], width = p[3], xy = p.slice(4);
            if (type == 9) {   // a circle: its centre and size
                g.fillStyle = Cluster_Colour(fill);
                g.beginPath(); g.arc(xy[0], xy[1], xy[2] / 2, 0, 2 * Math.PI); g.fill();
                continue;
            }
            if (xy.length < 4) continue;
            g.beginPath();
            g.moveTo(xy[0], xy[1]);
            for (let k = 2; k + 1 < xy.length; k += 2) g.lineTo(xy[k], xy[k + 1]);
            if (type == 3) { g.closePath(); g.fillStyle = Cluster_Colour(fill); g.fill(); }
            else if (!sixwa) { g.strokeStyle = Cluster_Colour(line); g.lineWidth = Math.max(1, width); g.stroke(); }   // a 6WA draws no lines
        }
    }
    const text = sc.text || {}, bar = sc.bar || {};
    if (wide && bar[22] !== undefined && inst[22] && inst[22].v) {   // BMW's distance bar: its frame, filled to its value
        g.strokeStyle = "#f2f2e6"; g.lineWidth = 1.5;
        g.strokeRect(200, 42, 14, 82);
        const h = Math.max(0, Math.min(1, bar[22] / 255)) * 78;
        g.fillStyle = "#4b5a3c";
        g.fillRect(202, 122 - h, 10, h);
    }
    if (wide) {
        // the photos: digits 27 high (Arial bold 38), the unit as big, the street's capitals 16 (22)
        if (text[3] && shown(3)) Cluster_Text(g, text[3], 306, 113, 38, "right");
        if (text[4] && shown(4)) Cluster_Text(g, text[4], 316, 113, 38, "left");
        if (text[2] && shown(2)) Cluster_Text(g, text[2], 235, 148, 22, "left");
    } else {
        let y = 180;
        for (const n of Object.keys(text)) if (text[n] && shown(n)) { Cluster_Text(g, text[n], 240, y - 120, 16, "left"); y += 22; }
    }
}
// a list as the cluster lays it out (owner's photos): its symbol top left (02 telephone, 03 entertainment), the phone's
// signal bars top right, the row in focus between two orange lines with the one before above and the one after below,
// a symbol row's arrow (next top right, previous bottom left), a selection list's scroll bar on the right
function Cluster_List(g, L) {
    const x0 = -20, x1 = 340, rows = L.rows || [], f = Math.max(1, Math.min(rows.length, L.focus || 1));
    g.strokeStyle = "#f2f2e6"; g.lineWidth = 1.5;
    g.beginPath(); g.moveTo(x0, 60); g.lineTo(x0, 165); g.moveTo(x1 + 22, 60); g.lineTo(x1 + 22, 165); g.stroke();
    Cluster_Text(g, L.e5 == 2 ? "☎" : L.e5 == 3 ? "♫" : "", x0 + 8, 40, 30, "left", L.e5 == 2 ? "#8ee0e0" : "#e8e8b0");
    if (L.phone) for (let i = 0; i < 5; ++i) {
        g.fillStyle = i < (L.signal || 0) ? "#f2f2e6" : "#55554a";
        g.fillRect(250 + i * 11, 40 - (i + 1) * 6, 7, (i + 1) * 6);
    }
    // a list of up to 3 rows that is no selection list (the track list: next, the title, previous) does not scroll:
    // each row keeps its place and the orange lines go round the one in focus (owner 2026-12-19); the others scroll,
    // the focus in the middle
    const fixed = L.e3 != 3 && rows.length <= 3, slots = [84, 124, 160], fy = fixed ? slots[f - 1] : 124;
    g.strokeStyle = "#e07020"; g.lineWidth = 2;
    g.beginPath(); g.moveTo(x0 + 6, fy - 28); g.lineTo(x1, fy - 28); g.moveTo(x0 + 6, fy + 10); g.lineTo(x1, fy + 10); g.stroke();
    const row = (r, y, inFocus) => {
        if (!r) return;
        const [text, ct, tf1, sym] = r;
        // the symbol rows (nbt_knob's mediaList: next first, symbol 1, its arrow top right; previous last, symbol 2,
        // bottom left, as the owner's photo)
        if (sym == 1) Cluster_Text(g, "▶|", x1 - 6, y, inFocus ? 26 : 20, "right");
        else if (sym == 2) Cluster_Text(g, "|◀", x0 + 8, y, inFocus ? 26 : 20, "left");
        if (text) Cluster_Text(g, text, x0 + 8, y, inFocus ? 26 : 20, "left", tf1 ? "#bdbdb0" : "#f2f2e6");
    };
    if (fixed) rows.forEach((r, i) => row(r, slots[i], i == f - 1));
    else {
        row(rows[f - 2], 84, false);
        row(rows[f - 1], 124, true);
        row(rows[f], 160, false);
    }
    if (rows.length > 1 && L.e3 == 3) {   // a selection list's scroll bar (the phone list's; the track list has none)
        g.strokeStyle = "#8a8a80"; g.lineWidth = 1;
        g.strokeRect(x1 + 8, 62, 6, 100);
        const h = Math.max(8, 100 / rows.length);
        g.fillStyle = "#f2f2e6";
        g.fillRect(x1 + 8, 62 + (100 - h) * (f - 1) / (rows.length - 1), 6, h);
    }
}
cbSocketOnMessage.push((event) => {
    if (typeof event.data != "string") return;
    if (event.data.startsWith('{"action":"cluster_scene"')) { cluster_scene = JSON.parse(event.data).data; Cluster_Draw(); }
    else if (event.data.startsWith('{"action":"cluster_list"')) { cluster_list = JSON.parse(event.data).data; Cluster_Draw(); }
});
// the steering wheel's roller: one step up or down a click, the push as long as it is held (700 ms: the long push)
for (const b of document.querySelectorAll("[data-wheel]")) {
    const key = b.dataset.wheel;
    if (key == "push" || key == "phone") {
        let down = false;
        const up = () => { if (down) { down = false; Idrive_Send("wheel", { key: key, down: 0 }); } };
        b.addEventListener("pointerdown", (e) => { if (e.button) return; down = true; Idrive_Send("wheel", { key: key, down: 1 }); });
        b.addEventListener("pointerup", up);
        b.addEventListener("pointerleave", up);
        b.addEventListener("pointercancel", up);
    } else b.addEventListener("click", () => Idrive_Send("wheel", { key: key }));
}
Cluster_Draw();
