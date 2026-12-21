// A shell on the head unit (term.hpp) in xterm.js: starts with the first look at the tab, lasts as long as the page.
var terminal_active = false, terminal_view, terminal_fit, terminal_socket;

function Terminal_Size() {
    if (!terminal_view || !terminal_active) return;
    terminal_fit.fit();
}
function Terminal_Connect() {
    terminal_view.reset();
    terminal_fit.fit();
    const ws = terminal_socket = new WebSocket(addr + "/terminal?cols=" + terminal_view.cols + "&rows=" + terminal_view.rows + "&tok=" + wsTok);
    ws.binaryType = "arraybuffer";
    ws.onmessage = (event) => { if (ws === terminal_socket) terminal_view.write(new Uint8Array(event.data)); };
    ws.onclose = () => {
        if (ws !== terminal_socket) return;
        terminal_socket = undefined;
        terminal_view.write("\r\n\x1b[33m[[The shell has ended. Press Enter for a new one.]]\x1b[0m\r\n");
    };
}
function Terminal_Send(text) {
    if (!terminal_socket) { if (text == "\r") Terminal_Connect(); return; }
    if (terminal_socket.readyState !== WebSocket.OPEN) return;
    for (let i = 0; i < text.length; i += 2000) terminal_socket.send("0" + text.substr(i, 2000));
}
function Terminal_Display(e) {
    displayDefault(e);
    displayFluid();
    terminal_active = true;
    if (e) updateUrl(e);
    setTimeout(() => {          // when the tab is there, with its size
        if (!terminal_view) {
            terminal_view = new Terminal({ cursorBlink: true, fontSize: 14, scrollback: 5000, theme: { background: "#181818" } });
            terminal_fit = new FitAddon.FitAddon();
            terminal_view.loadAddon(terminal_fit);
            terminal_view.open(document.getElementById("terminalArea"));
            terminal_view.onData(Terminal_Send);
            terminal_view.onResize((size) => { if (terminal_socket && terminal_socket.readyState === WebSocket.OPEN) terminal_socket.send("1" + size.cols + "," + size.rows); });
            Terminal_Connect();
        } else Terminal_Size();
        terminal_view.focus();
    }, 100);
}
cbDisplayDefault.push((e) => { terminal_active = false; });
window.addEventListener("resize", Terminal_Size);
