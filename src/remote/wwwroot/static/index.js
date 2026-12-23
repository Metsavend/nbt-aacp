!function (a, b) { "function" == typeof define && define.amd ? define([], b) : "undefined" != typeof module && module.exports ? module.exports = b() : a.ReconnectingWebSocket = b() }(this, function () { function a(b, c, d) { function l(a, b) { var c = document.createEvent("CustomEvent"); return c.initCustomEvent(a, !1, !1, b), c } var e = { debug: !1, automaticOpen: !0, reconnectInterval: 1000, maxReconnectInterval: 30000, reconnectDecay: 1.5, timeoutInterval: 2000 }; d || (d = {}); for (var f in e) this[f] = "undefined" != typeof d[f] ? d[f] : e[f]; this.url = b, this.reconnectAttempts = 0, this.readyState = WebSocket.CONNECTING, this.protocol = null; var h, g = this, i = !1, j = !1, k = document.createElement("div"); k.addEventListener("open", function (a) { g.onopen(a) }), k.addEventListener("close", function (a) { g.onclose(a) }), k.addEventListener("connecting", function (a) { g.onconnecting(a) }), k.addEventListener("message", function (a) { g.onmessage(a) }), k.addEventListener("error", function (a) { g.onerror(a) }), this.addEventListener = k.addEventListener.bind(k), this.removeEventListener = k.removeEventListener.bind(k), this.dispatchEvent = k.dispatchEvent.bind(k), this.open = function (b) { h = new WebSocket(g.url, c || []), b || k.dispatchEvent(l("connecting")), (g.debug || a.debugAll) && console.debug("ReconnectingWebSocket", "attempt-connect", g.url); var d = h, e = setTimeout(function () { (g.debug || a.debugAll) && console.debug("ReconnectingWebSocket", "connection-timeout", g.url), j = !0, d.close(), j = !1 }, g.timeoutInterval); h.onopen = function () { clearTimeout(e), (g.debug || a.debugAll) && console.debug("ReconnectingWebSocket", "onopen", g.url), g.protocol = h.protocol, g.readyState = WebSocket.OPEN, g.reconnectAttempts = 0; var d = l("open"); d.isReconnect = b, b = !1, k.dispatchEvent(d) }, h.onclose = function (c) { if (clearTimeout(e), h = null, i) g.readyState = WebSocket.CLOSED, k.dispatchEvent(l("close")); else { g.readyState = WebSocket.CONNECTING; var d = l("connecting"); d.code = c.code, d.reason = c.reason, d.wasClean = c.wasClean, k.dispatchEvent(d), b || j || ((g.debug || a.debugAll) && console.debug("ReconnectingWebSocket", "onclose", g.url), k.dispatchEvent(l("close"))); var e = g.reconnectInterval * Math.pow(g.reconnectDecay, g.reconnectAttempts); setTimeout(function () { g.reconnectAttempts++, g.open(!0) }, e > g.maxReconnectInterval ? g.maxReconnectInterval : e) } }, h.onmessage = function (b) { (g.debug || a.debugAll) && console.debug("ReconnectingWebSocket", "onmessage", g.url, b.data); var c = l("message"); c.data = b.data, k.dispatchEvent(c) }, h.onerror = function (b) { (g.debug || a.debugAll) && console.debug("ReconnectingWebSocket", "onerror", g.url, b), k.dispatchEvent(l("error")) } }, 1 == this.automaticOpen && this.open(!1), this.send = function (b) { if (h) return (g.debug || a.debugAll) && console.debug("ReconnectingWebSocket", "send", g.url, b), h.send(b); throw "INVALID_STATE_ERR : Pausing to reconnect websocket" }, this.close = function (a, b) { "undefined" == typeof a && (a = 1e3), i = !0, h && h.close(a, b) }, this.refresh = function () { h && h.close() } } return a.prototype.onopen = function () { }, a.prototype.onclose = function () { }, a.prototype.onconnecting = function () { }, a.prototype.onmessage = function () { }, a.prototype.onerror = function () { }, a.debugAll = !1, a.CONNECTING = WebSocket.CONNECTING, a.OPEN = WebSocket.OPEN, a.CLOSING = WebSocket.CLOSING, a.CLOSED = WebSocket.CLOSED, a });

var resProtocolWebSockets = window.location.protocol == "https:" ? "wss" : "ws";
var resAddress = window.location.hostname;
var resPort = window.location.port ? window.location.port : (resProtocolWebSockets == "wss" ? 443 : 80);
let addr = resProtocolWebSockets + "://" + resAddress + ":" + resPort;
const wsTok = "[[_wsTok]]";
var wentHome = false;
var cbDisplayDefault = [];

var socket = undefined;
var cbSocketOnOpen =    [];
var cbSocketOnMessage = [];
var cbSocketOnClose =   [];
var cbSocketOnError =   [];

// the page's messages and questions as Bootstrap modals, not the browser's alert / confirm (owner 2026-12-19): one
// dialog, made the first time, one message after the other; the text as text, its line breaks kept.
// Ui_Alert(text): resolves once closed. Ui_Confirm(text): resolves true for OK, false for Cancel / Esc / outside.
var ui_modalTurn = Promise.resolve();
function Ui_Modal(text, ask) {
    const turn = ui_modalTurn.then(() => new Promise((resolve) => {
        let m = document.getElementById("uiModal");
        if (!m) {
            m = document.createElement("div");
            m.id = "uiModal";
            m.className = "modal fade";
            m.tabIndex = -1;
            m.innerHTML = '<div class="modal-dialog modal-dialog-centered"><div class="modal-content">' +
                '<div class="modal-body" style="white-space: pre-line; overflow-wrap: anywhere;"></div><div class="modal-footer">' +
                '<button type="button" class="btn btn-outline-secondary" data-bs-dismiss="modal" data-ui="cancel"></button>' +
                '<button type="button" class="btn btn-primary" data-ui="ok">OK</button></div></div></div>';
            document.body.append(m);
        }
        m.querySelector(".modal-body").textContent = text;
        const cancel = m.querySelector('[data-ui="cancel"]'), ok = m.querySelector('[data-ui="ok"]');
        cancel.textContent = "[[Cancel]]";
        cancel.classList.toggle("d-none", !ask);
        const modal = bootstrap.Modal.getOrCreateInstance(m);
        let answer = false;
        const onOk = () => { answer = true; modal.hide(); };
        const onShown = () => ok.focus();
        const onHidden = () => {
            ok.removeEventListener("click", onOk);
            m.removeEventListener("shown.bs.modal", onShown);
            m.removeEventListener("hidden.bs.modal", onHidden);
            resolve(answer);
        };
        ok.addEventListener("click", onOk);
        m.addEventListener("shown.bs.modal", onShown);
        m.addEventListener("hidden.bs.modal", onHidden);
        modal.show();
    }));
    ui_modalTurn = turn;
    return turn;
}
function Ui_Alert(text) { return Ui_Modal(text, false); }
function Ui_Confirm(text) { return Ui_Modal(text, true); }

function displayFluid(e) {
    document.getElementById("mainContainer").classList.add("container-fluid");
    document.getElementById("mainContainer").classList.remove("container");
}

function logOut() {
    var XHR = new XMLHttpRequest();
    XHR.open("GET", "/", true, "no user", "no password");
    XHR.send();
    setTimeout(function () {
        window.location.href = "/";
    }, 0);
}

async function reboot() {
    if (!(await Ui_Confirm("[[Reboot the head unit?]]"))) return;
    var XHR = new XMLHttpRequest();
    XHR.open("POST", "/reboot");
    XHR.onload = () => {
        let d = { ok: false, message: XHR.status + " " + XHR.statusText };
        try { if (XHR.status == 200) d = JSON.parse(XHR.responseText); } catch (e) { }
        Ui_Alert((d.ok ? "[[The system is now rebooting. Refresh the page after approximately 1 minute.]]" : "[[The head unit could not be rebooted.]]") + "\n\n" + d.message)
            .then(() => { if (d.ok) window.location.href = "/"; });
    };
    XHR.onerror = () => Ui_Alert("[[The connection ended before the head unit answered. If it does not restart now, try again.]]");
    XHR.send();
}

function updateUrl(e) {
    if (!e) e = window.event;
    if (e) {
        var sender = e.srcElement || e.target;
        //console.log(sender.href.split('#')[1]);
        const url = new URL(window.location.href);
        url.searchParams.set("p", sender.href.split('#')[1]);
        window.history.replaceState({}, '', url);
    }
}

function displayDefault(e) {
    for (const cb of cbDisplayDefault) cb(e);
    document.getElementById("mainContainer").classList.remove("container-fluid");
    document.getElementById("mainContainer").classList.add("container");
    if (e) updateUrl(e);
}

const urlParams = new URLSearchParams(window.location.search);
const msg = urlParams.get('msg');

if (msg) {
    Ui_Alert(msg);

    urlParams.delete('msg');

    const newUrl = `${window.location.origin}${window.location.pathname}${urlParams.toString() ? '?' + urlParams.toString() : ''}`;
    window.history.replaceState(null, '', newUrl);
}

function hideToast(toast) {
  if (toast._dismissed) return;
  toast._dismissed = true;
  clearTimeout(toast._timer);

  toast.style.opacity = "0";
  toast.style.transform = "translateX(20px)";
  toast.addEventListener("transitionend", () => {
    if (toast._dismissed) toast.remove();   // revived in the meantime? leave it
  }, { once: true });
  toast._removeTimer = setTimeout(() => {
    if (toast._dismissed) toast.remove();
  }, 300);
}

function showToast(message, duration = 4000) {
  let container = document.getElementById("toast-container");
  if (!container) {
    container = document.createElement("div");
    container.id = "toast-container";
    container.style.cssText =
      "position:fixed;top:16px;right:16px;z-index:9999;display:flex;flex-direction:column;gap:8px;pointer-events:none;";
    document.body.appendChild(container);
  }

  let toast = container.firstElementChild;

  if (!toast) {
    toast = document.createElement("div");
    toast.textContent = message;
    toast.style.cssText =
      "background:#323232;color:#fff;padding:10px 16px;border-radius:6px;" +
      "font-family:sans-serif;font-size:14px;box-shadow:0 2px 8px rgba(0,0,0,0.3);" +
      "white-space:pre-wrap;opacity:0;transform:translateX(20px);transition:opacity .2s,transform .2s;";
    container.appendChild(toast);
    requestAnimationFrame(() => {
      toast.style.opacity = "1";
      toast.style.transform = "translateX(0)";
    });
  } else {
    // reuse it: cancel both the auto-dismiss and any fade-out in progress
    toast._dismissed = false;
    clearTimeout(toast._timer);
    clearTimeout(toast._removeTimer);

    toast.textContent = message;
    toast.style.opacity = "1";
    toast.style.transform = "translateX(0)";
  }

  toast._timer = setTimeout(() => hideToast(toast), duration);   // full duration, every call
  return toast;
}

[[_restOfCode]]

if ([[_withSocket]]) {
    socket = new ReconnectingWebSocket(addr + "/?tok=" + wsTok);
    socket.binaryType = "arraybuffer";
    socket.onopen = (event) => {
        for (const cb of cbSocketOnOpen) cb(event);
    };
    socket.onmessage = (event) => {
        for (const cb of cbSocketOnMessage) cb(event);
    };
    socket.onclose = (event) => {
        for (const cb of cbSocketOnClose) cb(event);
    };
    socket.onerror = (error) => {
        for (const cb of cbSocketOnError) cb(error);
    };
}

if (!wentHome) {
    const page = new URLSearchParams(window.location.search).get('p');
    if (!page) {
        document.querySelector('#idrive-tab').click();
    } else {
        (document.getElementById(page + '-tab') || document.getElementById('idrive-tab')).click();
    }
}
