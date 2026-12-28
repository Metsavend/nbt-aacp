// The head unit's files: folders, downloads, uploads; and new versions of the plugin (the Updates tab).
var files_path = "/fs/ram3", files_names = new Map(), files_asked = 0;

function Files_Upload(url, file, name, area) {     // resolves to { ok, message }
    const line = document.createElement("div"), bar = document.createElement("div"), fill = document.createElement("div"), text = document.createElement("div");
    bar.className = "progress";
    fill.className = "progress-bar";
    bar.appendChild(fill);
    text.textContent = name;
    line.append(text, bar);
    area.prepend(line);
    return new Promise((resolve) => {
        const xhr = new XMLHttpRequest();
        const end = (result) => {
            fill.style.width = "100%";
            fill.classList.add(result.ok ? "bg-success" : "bg-danger");
            text.textContent = name + (result.message ? ": " + result.message : "");
            resolve(result);
        };
        xhr.open("POST", url);
        xhr.upload.onprogress = (e) => { if (e.lengthComputable) fill.style.width = (100 * e.loaded / e.total) + "%"; };
        xhr.onload = () => {
            let result = { ok: false, message: xhr.status + " " + xhr.statusText };
            try { if (xhr.status == 200) result = JSON.parse(xhr.responseText); } catch (e) { }
            end(result);
        };
        xhr.onerror = () => end({ ok: false, message: "[[No connection to the car.]]" });
        xhr.send(file);
    });
}
const Files_Join = (folder, name) => (folder == "/" ? "" : folder) + "/" + name;
function Files_Size(n) {
    const units = ["B", "KB", "MB", "GB"];
    let i = 0;
    while (n >= 1024 && i < 3) { n /= 1024; ++i; }
    return (i ? n.toFixed(1) : n) + " " + units[i];
}
function Files_Row(entry) {
    const [name, kind, size, date, mode] = entry, tr = document.createElement("tr"), path = Files_Join(files_path, name);
    const cell = (text, more) => { const td = document.createElement("td"); td.textContent = text; td.className = "text-end text-nowrap " + (more || ""); return td; };
    const first = document.createElement("td"), icon = document.createElement("i");
    icon.className = "fa-solid fa-fw me-2 " + (kind == "d" ? "fa-folder text-warning" : kind == "f" ? "fa-file text-secondary" : "fa-gear text-secondary");
    const special = /^\/(dev|proc)(\/|$)/.test(path), link = document.createElement(kind == "d" || (kind == "f" && !special) || files_path.startsWith("/dev") ? "a" : "span");
    link.textContent = name;
    if (link.tagName == "A") {
        link.href = kind == "f" ? "/download?path=" + encodeURIComponent(path) : "#";
        if (kind == "f") link.download = name;
        else link.addEventListener("click", (e) => { e.preventDefault(); Files_Open(path); });
    }
    first.append(icon, link);
    tr.append(first, cell(kind == "f" ? Files_Size(size) : ""), cell(date > 0 ? new Date(date * 1000).toLocaleString() : "", "d-none d-md-table-cell"),
        cell(mode ? mode.toString(8) : "", "d-none d-md-table-cell font-monospace"));
    return tr;
}
async function Files_Open(path) {
    const asked = ++files_asked, error = document.getElementById("filesError");
    let d = { error: "[[No connection to the car.]]" };
    document.getElementById("filesArea").style.opacity = 0.5;
    try {
        // origin: without a login in the page's address, which fetch() refuses
        const r = await fetch(window.location.origin + "/folder?path=" + encodeURIComponent(path), { cache: "no-store" });
        d = r.ok ? await r.json() : { error: r.status + " " + r.statusText };
    } catch (e) { }
    if (asked != files_asked) return;           // another one has been opened meanwhile
    document.getElementById("filesArea").style.opacity = 1;
    error.classList.toggle("d-none", !d.error);
    error.textContent = path + ": " + d.error;
    if (d.error) return;
    files_path = document.getElementById("filesPath").value = d.path;
    files_names = new Map(d.entries.map((e) => [e[0], e[1]]));
    const order = (e) => e[1] == "d" ? 0 : 1;
    document.getElementById("filesList").replaceChildren(...d.entries.sort((a, b) => order(a) - order(b) || a[0].localeCompare(b[0])).map(Files_Row));
    document.getElementById("filesFree").textContent = d.free >= 0 ? "[[Free here:]] " + Files_Size(d.free) : "";
}
async function Files_Send(files) {
    const folder = files_path, program = document.getElementById("filesProgram").checked ? "&program=auto" : "", log = document.getElementById("filesLog");
    const there = files.filter((f) => files_names.has(f.name)).map((f) => f.name);
    if (there.length && !(await Ui_Confirm("[[Replace what is there already?]]\n\n" + there.join("\n")))) return;
    log.replaceChildren();
    for (const file of files) await Files_Upload("/upload?path=" + encodeURIComponent(Files_Join(folder, file.name)) + program, file, file.name, log);
    if (folder == files_path) Files_Open(folder);
}
function Files_Display(e) {
    displayDefault(e);
    Files_Open(files_path);
    if (e) updateUrl(e);
}
document.getElementById("filesGo").addEventListener("submit", (e) => { e.preventDefault(); Files_Open(document.getElementById("filesPath").value.trim() || "/"); });
document.getElementById("filesUp").addEventListener("click", () => Files_Open(files_path + "/.."));
document.getElementById("filesUpload").addEventListener("click", () => document.getElementById("filesInput").click());
document.getElementById("filesInput").addEventListener("change", (e) => { const files = [...e.target.files]; e.target.value = ""; if (files.length) Files_Send(files); });
document.getElementById("filesArea").addEventListener("dragover", (e) => e.preventDefault());
document.getElementById("filesArea").addEventListener("drop", (e) => { e.preventDefault(); const files = [...e.dataTransfer.files]; if (files.length) Files_Send(files); });

// ---- updates: what the car needs, cut out of the installer. PyInstaller's file ends with a list of its contents: a cookie ("MEI...",
// the length of the whole archive, where the list is, its length), each entry of the list: its length, place, packed and
// plain size, whether it is packed, a kind, the name; numbers from the high byte on. Ours are payload/..., packed with zlib.
async function Updates_Unpack(blob) {
    return new Uint8Array(await new Response(blob.stream().pipeThrough(new DecompressionStream("deflate"))).arrayBuffer());
}
async function Updates_UnpackRaw(blob) {
    return new Uint8Array(await new Response(blob.stream().pipeThrough(new DecompressionStream("deflate-raw"))).arrayBuffer());
}
async function Updates_PackZlib(blob) {
    return new Blob([await new Response(blob.stream().pipeThrough(new CompressionStream("deflate"))).arrayBuffer()]);
}
async function Updates_PackageZip(file, not) {
    const tailFrom = Math.max(0, file.size - 65560);
    const tail = new Uint8Array(await file.slice(tailFrom).arrayBuffer()), tv = new DataView(tail.buffer);
    let eocd = tail.length - 22;
    while (eocd >= 0 && tv.getUint32(eocd, true) !== 0x06054b50) --eocd;
    if (eocd < 0) throw not;
    const total = tv.getUint16(eocd + 10, true), cdSize = tv.getUint32(eocd + 12, true), cdOff = tv.getUint32(eocd + 16, true);
    const cd = new Uint8Array(await file.slice(cdOff, cdOff + cdSize).arrayBuffer()), cv = new DataView(cd.buffer);
    const parts = new Map();
    for (let i = 0, pos = 0; i < total && pos + 46 <= cd.length; ++i) {
        if (cv.getUint32(pos, true) !== 0x02014b50) break;
        const method = cv.getUint16(pos + 10, true), csz = cv.getUint32(pos + 20, true), usz = cv.getUint32(pos + 24, true);
        const nlen = cv.getUint16(pos + 28, true), xlen = cv.getUint16(pos + 30, true), clen = cv.getUint16(pos + 32, true);
        const loff = cv.getUint32(pos + 42, true);
        const name = new TextDecoder().decode(cd.subarray(pos + 46, pos + 46 + nlen)).replaceAll("\\", "/");
        parts.set(name, { method, csz, usz, loff });
        pos += 46 + nlen + xlen + clen;
    }
    let prefix = null;
    for (const k of parts.keys()) {
        if (k === "manifest.json") { prefix = ""; break; }
        if (k.endsWith("/manifest.json")) { prefix = k.slice(0, k.length - 13); break; }
    }
    if (prefix === null) throw not;
    const readEntry = async (e) => {
        const lh = new DataView(await file.slice(e.loff, e.loff + 30).arrayBuffer());
        const off = e.loff + 30 + lh.getUint16(26, true) + lh.getUint16(28, true);
        const raw = file.slice(off, off + e.csz);
        if (e.method === 0) return new Uint8Array(await raw.arrayBuffer());
        if (e.method === 8) return await Updates_UnpackRaw(raw);
        throw not;
    };
    const manifest = JSON.parse(new TextDecoder().decode(await readEntry(parts.get(prefix + "manifest.json"))));
    if (manifest.layout != "slots") throw not;
    let head = "NBTUPDATE2\nversion " + manifest.version + "\n";
    const blobs = [];
    for (const f of manifest.files) {
        const e = parts.get(prefix + f.source);
        if (!e || e.usz != f.size) throw not;
        const plain = await readEntry(e);
        const packed = await Updates_PackZlib(new Blob([plain]));
        head += f.mode + " " + f.size + " " + f.sha256 + " " + packed.size + " " + f.target + "\n";
        blobs.push(packed);
    }
    return { version: manifest.version, files: blobs.length, blob: new Blob([head + "\n", ...blobs]) };
}
async function Updates_Package(file) {       // resolves to { version, files, blob }; throws what is wrong
    const not = "[[This is not an installer of NBT Android Auto / CarPlay, or one this page cannot read.]]";
    const sig = new Uint8Array(await file.slice(0, 4).arrayBuffer());
    if (sig.length === 4 && sig[0] === 0x50 && sig[1] === 0x4B && sig[2] === 0x03 && sig[3] === 0x04) {
        return await Updates_PackageZip(file, not);
    }
    const magic = [0x4D, 0x45, 0x49, 0x0C, 0x0B, 0x0A, 0x0B, 0x0E], cookie = 88, from = Math.max(0, file.size - 65536);
    const end = new Uint8Array(await file.slice(from).arrayBuffer());
    let at = end.length - cookie;
    while (at >= 0 && !magic.every((b, i) => end[at + i] == b)) --at;
    if (at < 0) throw not;
    const c = new DataView(end.buffer, at), start = from + at + cookie - c.getUint32(8), length = c.getUint32(16);
    if (start < 0 || length > 4194304) throw not;
    const toc = await file.slice(start + c.getUint32(12), start + c.getUint32(12) + length).arrayBuffer(), v = new DataView(toc), parts = new Map();
    for (let i = 0; i + 18 <= toc.byteLength;) {
        const n = v.getUint32(i);
        if (n < 18 || i + n > toc.byteLength) throw not;
        const name = new TextDecoder().decode(new Uint8Array(toc, i + 18, n - 18)).split("\0")[0].replaceAll("\\", "/");
        parts.set(name, { at: start + v.getUint32(i + 4), packed: v.getUint32(i + 8), size: v.getUint32(i + 12), zlib: v.getUint8(i + 16) });
        i += n;
    }
    const cut = (p) => file.slice(p.at, p.at + p.packed), list = parts.get("payload/manifest.json");
    if (!list || !list.zlib) throw not;
    const manifest = JSON.parse(new TextDecoder().decode(await Updates_Unpack(cut(list))));
    if (manifest.layout != "slots") throw not;
    let head = "NBTUPDATE2\nversion " + manifest.version + "\n";
    const blobs = [];
    for (const f of manifest.files) {
        const p = parts.get("payload/" + f.source);
        if (!p || !p.zlib || p.size != f.size) throw not;
        head += f.mode + " " + f.size + " " + f.sha256 + " " + p.packed + " " + f.target + "\n";
        blobs.push(cut(p));
    }
    return { version: manifest.version, files: blobs.length, blob: new Blob([head + "\n", ...blobs]) };
}
var updates_package;
function Updates_Busy(busy) { document.getElementById("updateButton").disabled = busy || !updates_package; }
document.getElementById("fileInput").addEventListener("change", async (e) => {
    const file = e.target.files[0], text = document.getElementById("updateVersion");
    updates_package = undefined;
    Updates_Busy(true);
    text.textContent = "";
    if (!file) return;
    try {
        updates_package = await Updates_Package(file);
        text.textContent = "[[In this file:]] " + updates_package.version + " (" + updates_package.files + " [[files]], " + Files_Size(updates_package.blob.size) + ")";
    } catch (error) { text.textContent = typeof error == "string" ? error : "[[This is not an installer of NBT Android Auto / CarPlay, or one this page cannot read.]] (" + error + ")"; }
    Updates_Busy(false);
});
document.getElementById("updateForm").addEventListener("submit", async (event) => {
    event.preventDefault();
    const rawSlot = document.getElementById("updateSlot").value, running = "[[_slotRunning]]".trim();
    const slot = rawSlot || (running === "a" ? "b" : running === "b" ? "a" : "");
    const srm = document.getElementById("updateSrm").checked;
    const ask = rawSlot && rawSlot == running ? "[[This slot is the one that runs now: its version is replaced. If the new one does not start, only the version in the other slot is left. Install into it all the same?]]" : "[[Install this version? The one running now stays until the head unit is restarted.]]";
    if (!updates_package || !(await Ui_Confirm(ask + "\n\n" + updates_package.version + (srm ? "\n\nSRM" : "")))) return;
    Updates_Busy(true);
    document.getElementById("updateLog").textContent = "";
    document.getElementById("updateFile").replaceChildren();
    const query = (slot ? "?slot=" + slot : "") + (srm ? (slot ? "&" : "?") + "srm=1" : "");
    const result = await Files_Upload("/update" + query, updates_package.blob, updates_package.version, document.getElementById("updateFile"));
    if (!result.ok) Updates_Busy(false);
});
document.getElementById("updateUninstall").addEventListener("click", async () => {
    if (!(await Ui_Confirm("[[Uninstall Android Auto from the head unit? On the next restart all its files and the SRM support are removed.]]"))) return;
    let d = { ok: false, message: "[[No answer.]]" };
    try {
        const r = await fetch(window.location.origin + "/uninstall", { method: "POST" });
        try { d = await r.json(); } catch (e) { }
        if (!r.ok) d = { ok: false, message: d.message || (r.status + " " + r.statusText) };
    } catch (e) { }
    const result = document.getElementById("updateResult");
    result.className = "alert mt-3 " + (d.ok ? "alert-success" : "alert-danger");
    result.textContent = d.ok ? "[[Uninstall queued. Restart the head unit.]]" : d.message;
    if (d.ok) document.getElementById("updateReboot").classList.remove("d-none");
});
cbSocketOnMessage.push((event) => {
    if (typeof event.data != "string" || !event.data.startsWith('{"action":"update"')) return;
    const d = JSON.parse(event.data).data, log = document.getElementById("updateLog"), result = document.getElementById("updateResult");
    log.textContent = d.lines.join("\n");
    log.scrollTop = log.scrollHeight;
    log.classList.toggle("d-none", !d.lines.length);
    Updates_Busy(d.state == "runs");
    result.className = "alert mt-3 " + (d.state == "done" ? "alert-success" : d.state == "failed" ? "alert-danger" : "d-none");
    result.textContent = d.state == "done" ? "[[Installed. It runs after the next restart of the head unit:]] " + d.message : d.message;
    document.getElementById("updateReboot").classList.toggle("d-none", d.state != "done");
});
(function () {
    const btn = document.getElementById("ghCheckBtn"), sel = document.getElementById("ghRepoSelect");
    const status = document.getElementById("ghStatus"), out = document.getElementById("ghResult");
    if (!btn || !sel || !status || !out) return;
    const runningSlot = "[[_slotRunning]]".trim();
    const installedVer = (runningSlot === "a" ? "[[_slota]]" : runningSlot === "b" ? "[[_slotb]]" : "").trim();
    const installedCommit = (installedVer.match(/[0-9a-f]{7,8}/i) || [""])[0];

    // Pure-JS FIPS 180-4 SHA-256 fallback so verification always runs over plain HTTP (where crypto.subtle is unavailable)
    function sha256Pure(bytes) {
        const K = [
            0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
            0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
            0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
            0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
            0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
            0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
            0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
            0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
        ];
        let h0=0x6a09e667,h1=0xbb67ae85,h2=0x3c6ef372,h3=0xa54ff53a,h4=0x510e527f,h5=0x9b05688c,h6=0x1f83d9ab,h7=0x5be0cd19;
        const len = bytes.length, bitLen = len * 8;
        const padLen = ((len + 9 + 63) & ~63);
        const m = new Uint8Array(padLen);
        m.set(bytes);
        m[len] = 0x80;
        const dv = new DataView(m.buffer);
        dv.setUint32(padLen - 8, Math.floor(bitLen / 0x100000000), false);
        dv.setUint32(padLen - 4, bitLen >>> 0, false);
        const w = new Int32Array(64);
        for (let off = 0; off < padLen; off += 64) {
            for (let i = 0; i < 16; ++i) w[i] = dv.getInt32(off + i * 4, false);
            for (let i = 16; i < 64; ++i) {
                const s0 = ((w[i-15] >>> 7) | (w[i-15] << 25)) ^ ((w[i-15] >>> 18) | (w[i-15] << 14)) ^ (w[i-15] >>> 3);
                const s1 = ((w[i-2] >>> 17) | (w[i-2] << 15)) ^ ((w[i-2] >>> 19) | (w[i-2] << 13)) ^ (w[i-2] >>> 10);
                w[i] = (w[i-16] + s0 + w[i-7] + s1) | 0;
            }
            let a=h0,b=h1,c=h2,d=h3,e=h4,f=h5,g=h6,h=h7;
            for (let i = 0; i < 64; ++i) {
                const S1 = ((e >>> 6) | (e << 26)) ^ ((e >>> 11) | (e << 21)) ^ ((e >>> 25) | (e << 7));
                const ch = (e & f) ^ (~e & g);
                const t1 = (h + S1 + ch + K[i] + w[i]) | 0;
                const S0 = ((a >>> 2) | (a << 30)) ^ ((a >>> 13) | (a << 19)) ^ ((a >>> 22) | (a << 10));
                const maj = (a & b) ^ (a & c) ^ (b & c);
                const t2 = (S0 + maj) | 0;
                h = g; g = f; f = e; e = (d + t1) | 0;
                d = c; c = b; b = a; a = (t1 + t2) | 0;
            }
            h0=(h0+a)|0; h1=(h1+b)|0; h2=(h2+c)|0; h3=(h3+d)|0;
            h4=(h4+e)|0; h5=(h5+f)|0; h6=(h6+g)|0; h7=(h7+h)|0;
        }
        return [h0,h1,h2,h3,h4,h5,h6,h7].map((v) => (v >>> 0).toString(16).padStart(8, "0")).join("");
    }

    async function sha256Hex(blob) {
        const buf = await blob.arrayBuffer();
        if (window.crypto && window.crypto.subtle) {
            const hash = await window.crypto.subtle.digest("SHA-256", buf);
            return Array.from(new Uint8Array(hash)).map((b) => b.toString(16).padStart(2, "0")).join("");
        }
        return sha256Pure(new Uint8Array(buf));
    }

    async function loadOtaZip(url, filename, expectedSha, progFill, progWrap, loadBtn, msgEl) {
        loadBtn.disabled = true;
        progWrap.classList.remove("d-none");
        progFill.style.width = "0%";
        progFill.className = "progress-bar";
        msgEl.textContent = "Downloading " + filename + " ...";
        try {
            const resp = await fetch(url + "?t=" + Date.now(), { cache: "no-store" });
            if (!resp.ok) throw new Error("HTTP " + resp.status);
            const total = parseInt(resp.headers.get("Content-Length") || "0", 10);
            let blob;
            if (resp.body && resp.body.getReader) {
                const reader = resp.body.getReader(), chunks = [];
                let got = 0;
                for (;;) {
                    const { done, value } = await reader.read();
                    if (done) break;
                    chunks.push(value);
                    got += value.byteLength;
                    if (total > 0) {
                        const pct = Math.min(100, Math.round(got * 100 / total));
                        progFill.style.width = pct + "%";
                        msgEl.textContent = "Downloading " + filename + ": " + pct + "% (" + Files_Size(got) + " / " + Files_Size(total) + ")";
                    } else {
                        msgEl.textContent = "Downloading " + filename + ": " + Files_Size(got);
                    }
                }
                blob = new Blob(chunks, { type: "application/zip" });
            } else {
                blob = await resp.blob();
            }
            progFill.style.width = "100%";
            progFill.classList.add("bg-success");
            if (expectedSha) {
                msgEl.textContent = "Verifying SHA-256 checksum ...";
                const gotSha = await sha256Hex(blob);
                if (gotSha.toLowerCase() !== String(expectedSha).toLowerCase()) {
                    throw new Error("SHA-256 mismatch (expected " + String(expectedSha).slice(0, 12) + ", got " + gotSha.slice(0, 12) + ")");
                }
            }
            msgEl.textContent = "Verifying package ...";
            const file = new File([blob], filename, { type: "application/zip" });
            const pkgText = document.getElementById("updateVersion");
            const fileInput = document.getElementById("fileInput");
            Updates_Busy(true);
            updates_package = await Updates_Package(file);
            if (pkgText) pkgText.textContent = "[[In this file:]] " + updates_package.version + " (" + updates_package.files + " [[files]], " + Files_Size(updates_package.blob.size) + ")";
            if (fileInput) {
                fileInput.required = false;
                try {
                    const dt = new DataTransfer();
                    dt.items.add(file);
                    fileInput.files = dt.files;
                } catch (e) { }
            }
            Updates_Busy(false);
            msgEl.textContent = "Ready! Click Install above to flash " + updates_package.version + ".";
            document.getElementById("updateForm").scrollIntoView({ behavior: "smooth", block: "start" });
        } catch (err) {
            progFill.classList.add("bg-danger");
            msgEl.textContent = "Download failed: " + err;
            Updates_Busy(false);
        } finally {
            loadBtn.disabled = false;
        }
    }

    btn.addEventListener("click", async () => {
        const repo = sel.value;
        btn.disabled = true;
        out.replaceChildren();
        const curLabel = installedVer && !installedVer.startsWith("[") ? "Installed: " + installedVer : "";
        status.textContent = "Checking GitHub (" + repo + ") ..." + (curLabel ? " · " + curLabel : "");
        try {
            if (repo === "Metsavend/nbt-aacp" || repo === "valinet/nbt-aacp") {
                try {
                    const rOta = await fetch("https://raw.githubusercontent.com/" + repo + "/ota/latest.json?t=" + Date.now(), { cache: "no-store" });
                    if (rOta.ok) {
                        const ota = await rOta.json();
                        const same = installedCommit && ota.commit &&
                            installedCommit.slice(0, 7).toLowerCase() === String(ota.commit).slice(0, 7).toLowerCase();
                        const card = document.createElement("div");
                        card.className = "border rounded p-3 mb-3 " + (same ? "border-success bg-light" : "border-primary bg-light");
                        const top = document.createElement("div");
                        top.className = "d-flex justify-content-between align-items-center flex-wrap gap-2";
                        const title = document.createElement("div");
                        title.className = "fw-bold";
                        title.textContent = "1-Click OTA: " + (ota.version || ota.commit);
                        const badge = document.createElement("span");
                        badge.className = "badge " + (same ? "bg-success" : "bg-primary");
                        badge.textContent = same ? "Up to date (already installed)" : "Update available";
                        top.append(title, badge);
                        card.append(top);
                        if (curLabel) {
                            const sub = document.createElement("div");
                            sub.className = "small text-muted mt-1";
                            sub.textContent = curLabel + " · Released: " + (ota.date || "") + (ota.size ? " · " + Files_Size(ota.size) : "");
                            card.append(sub);
                        }
                        if (Array.isArray(ota.changes) && ota.changes.length) {
                            const ul = document.createElement("ul");
                            ul.className = "small mb-2 mt-2 ps-3";
                            for (const c of ota.changes) {
                                const li = document.createElement("li");
                                li.textContent = c;
                                ul.append(li);
                            }
                            card.append(ul);
                        }
                        const loadBtn = document.createElement("button");
                        loadBtn.type = "button";
                        loadBtn.className = "btn btn-sm " + (same ? "btn-outline-secondary" : "btn-success");
                        loadBtn.textContent = (same ? "Re-download & load into installer" : "Download & load into installer") +
                            (ota.size ? " (" + Files_Size(ota.size) + ")" : "");
                        const progWrap = document.createElement("div");
                        progWrap.className = "progress mt-2 d-none";
                        const progFill = document.createElement("div");
                        progFill.className = "progress-bar";
                        progWrap.append(progFill);
                        const msgEl = document.createElement("div");
                        msgEl.className = "small text-muted mt-1";
                        const zipUrl = "https://raw.githubusercontent.com/" + repo + "/ota/" + (ota.file || "nbt-aa-update.zip");
                        loadBtn.addEventListener("click", () => loadOtaZip(zipUrl, ota.file || "nbt-aa-update.zip", ota.sha256 || "", progFill, progWrap, loadBtn, msgEl));
                        card.append(loadBtn, progWrap, msgEl);
                        out.append(card);
                    }
                } catch (e) { }
            }
            const resp = await fetch("https://api.github.com/repos/" + repo + "/releases?per_page=3", { headers: { Accept: "application/vnd.github+json" } });
            if (!resp.ok) throw new Error("HTTP " + resp.status);
            const list = await resp.json();
            if (!Array.isArray(list) || !list.length) { status.textContent = "No releases found for " + repo + "."; return; }
            status.textContent = "Releases on " + repo + (curLabel ? " · " + curLabel : "") + ":";
            for (const rel of list) {
                const box = document.createElement("div");
                box.className = "border rounded p-2 mb-2";
                const hdr = document.createElement("div");
                hdr.className = "d-flex justify-content-between align-items-center flex-wrap gap-1";
                const title = document.createElement("a");
                title.href = rel.html_url;
                title.target = "_blank";
                title.rel = "noopener";
                title.className = "fw-semibold text-decoration-none";
                title.textContent = (rel.name || rel.tag_name) + (rel.prerelease ? " (pre-release)" : "");
                const dt = document.createElement("small");
                dt.className = "text-muted";
                dt.textContent = (rel.published_at || "").slice(0, 10);
                hdr.append(title, dt);
                box.append(hdr);
                if (rel.body && rel.body.trim()) {
                    const det = document.createElement("details");
                    det.className = "mt-1";
                    const sum = document.createElement("summary");
                    sum.className = "small text-muted";
                    sum.style.cursor = "pointer";
                    sum.textContent = "What's new";
                    const pre = document.createElement("pre");
                    pre.className = "small bg-light border rounded p-2 mt-1 mb-1";
                    pre.style.whiteSpace = "pre-wrap";
                    pre.style.maxHeight = "180px";
                    pre.style.overflowY = "auto";
                    pre.textContent = rel.body.trim().slice(0, 2000);
                    det.append(sum, pre);
                    box.append(det);
                }
                const assets = (rel.assets || []).filter((a) => /\.(zip|exe)$/i.test(a.name));
                assets.sort((a, b) => (a.name.includes("Update") ? -1 : 0) - (b.name.includes("Update") ? -1 : 0));
                if (assets.length) {
                    const links = document.createElement("div");
                    links.className = "d-flex flex-wrap gap-2 mt-2";
                    for (const a of assets) {
                        const link = document.createElement("a");
                        link.href = a.browser_download_url;
                        link.className = "btn btn-sm " + (/Update.*\.zip$/i.test(a.name) ? "btn-success" : "btn-outline-secondary");
                        link.textContent = "Download " + a.name + " (" + Files_Size(a.size) + ")";
                        links.append(link);
                    }
                    box.append(links);
                }
                out.append(box);
            }
        } catch (err) {
            status.textContent = "Could not reach GitHub (" + err + "). Make sure your phone has mobile data or internet access.";
        } finally {
            btn.disabled = false;
        }
    });
})();

// --- NBT Add-ons & Apps manager (install/remove extra iDrive plugins safely alongside CarPlay/AA) ---
(function () {
    const tab = document.getElementById("addons-tab");
    const listEl = document.getElementById("addonList");
    const refreshBtn = document.getElementById("addonRefreshBtn");
    const fileInput = document.getElementById("addonFileInput");
    const infoEl = document.getElementById("addonInfo");
    const installBtn = document.getElementById("addonInstallBtn");
    const form = document.getElementById("addonForm");
    const progWrap = document.getElementById("addonProgressWrap");
    const progBar = document.getElementById("addonProgressBar");
    const logEl = document.getElementById("addonLog");
    const rebootBtn = document.getElementById("addonRebootBtn");
    const ghRepo = document.getElementById("addonGhRepo");
    const ghBtn = document.getElementById("addonGhCheckBtn");
    const ghStatus = document.getElementById("addonGhStatus");
    const ghResult = document.getElementById("addonGhResult");
    if (!tab || !listEl || !form) return;

    let parsedAddon = null;
    const validName = (n) => /^[A-Za-z0-9_-]{1,64}$/.test(n) && n !== "NbtAndroidAuto" && n !== "NbtAndroidAutoRT";

    async function readZipMap(file) {
        const tailFrom = Math.max(0, file.size - 65560);
        const tail = new Uint8Array(await file.slice(tailFrom).arrayBuffer()), tv = new DataView(tail.buffer);
        let eocd = tail.length - 22;
        while (eocd >= 0 && tv.getUint32(eocd, true) !== 0x06054b50) --eocd;
        if (eocd < 0) throw "Not a valid .zip archive.";
        const total = tv.getUint16(eocd + 10, true), cdSize = tv.getUint32(eocd + 12, true), cdOff = tv.getUint32(eocd + 16, true);
        const cd = new Uint8Array(await file.slice(cdOff, cdOff + cdSize).arrayBuffer()), cv = new DataView(cd.buffer);
        const entries = new Map();
        for (let i = 0, pos = 0; i < total && pos + 46 <= cd.length; ++i) {
            if (cv.getUint32(pos, true) !== 0x02014b50) break;
            const method = cv.getUint16(pos + 10, true), csz = cv.getUint32(pos + 20, true), usz = cv.getUint32(pos + 24, true);
            const nlen = cv.getUint16(pos + 28, true), xlen = cv.getUint16(pos + 30, true), clen = cv.getUint16(pos + 32, true);
            const loff = cv.getUint32(pos + 42, true);
            const name = new TextDecoder().decode(cd.subarray(pos + 46, pos + 46 + nlen)).replaceAll("\\", "/");
            if (!name.endsWith("/")) entries.set(name, { method, csz, usz, loff });
            pos += 46 + nlen + xlen + clen;
        }
        const readEntry = async (e) => {
            const lh = new DataView(await file.slice(e.loff, e.loff + 30).arrayBuffer());
            const off = e.loff + 30 + lh.getUint16(26, true) + lh.getUint16(28, true);
            const raw = file.slice(off, off + e.csz);
            if (e.method === 0) return new Uint8Array(await raw.arrayBuffer());
            if (e.method === 8) return await Updates_UnpackRaw(raw);
            throw "Unsupported zip compression method " + e.method;
        };
        return { entries, readEntry };
    }

    async function parseAddonZip(file) {
        const { entries, readEntry } = await readZipMap(file);
        // Mode 1: explicit addon.json or A/B-slot manifest.json
        let mfKey = null;
        for (const k of entries.keys()) if (k === "addon.json" || k.endsWith("/addon.json")) { mfKey = k; break; }
        if (!mfKey) {
            for (const k of entries.keys()) if (k === "manifest.json" || k.endsWith("/manifest.json")) { mfKey = k; break; }
        }
        if (mfKey) {
            const slash = mfKey.lastIndexOf("/");
            const prefix = slash >= 0 ? mfKey.slice(0, slash + 1) : "";
            const mf = JSON.parse(new TextDecoder().decode(await readEntry(entries.get(mfKey))));
            let addonName = mf.name || "";
            if (!addonName && mf.plugin_dir) {
                const parts = String(mf.plugin_dir).replace(/\/+$/, "").split("/");
                addonName = parts[parts.length - 1] || "";
            }
            if (!validName(addonName)) throw "Invalid add-on name in " + mfKey + " (use Updates tab for CarPlay/AA).";
            if (!Array.isArray(mf.files) || !mf.files.length) throw mfKey + " has no files.";
            const rtDir = (mf.rt_dir || ("/var/opt/hmi/data/rw/" + addonName + "RT")).replace(/\/+$/, "");
            if (!rtDir.startsWith("/var/opt/hmi/data/rw/") || rtDir.includes("..") || rtDir.includes("/NbtAndroidAuto"))
                throw "Disallowed rt_dir: " + rtDir;
            const plan = [];
            let usesSlot = false;
            for (const f of mf.files) {
                const e = entries.get(prefix + f.source);
                if (!e) throw "Missing file in zip: " + f.source;
                const t = String(f.target || "");
                const isSlot = t.startsWith("{slot}/");
                if (isSlot) usesSlot = true;
                if (!t || (!isSlot && !t.startsWith("/var/opt/hmi/data/rw/")) || t.includes("..") || t.includes("/NbtAndroidAuto"))
                    throw "Disallowed target path: " + t;
                plan.push({ entry: e, target: t, mode: f.mode || "" });
            }
            return { name: addonName, version: mf.version || "", rtDir, usesSlot, plan, readEntry };
        }
        // Mode 2: zero-config standard BMW iDrive plugin zip containing *.manifest
        let plugMf = null;
        for (const k of entries.keys()) if (k.endsWith(".manifest") && !k.includes("NbtAndroidAuto")) { plugMf = k; break; }
        if (!plugMf) throw "No addon.json, manifest.json, or *.manifest found in this .zip.";
        const slash = plugMf.lastIndexOf("/");
        const prefix = slash >= 0 ? plugMf.slice(0, slash + 1) : "";
        const base = plugMf.slice(slash + 1, plugMf.length - 9);
        if (!validName(base)) throw "Invalid plugin name: " + base;
        const plan = [];
        for (const [k, e] of entries.entries()) {
            if (!k.startsWith(prefix)) continue;
            const rel = k.slice(prefix.length);
            if (!rel || rel.includes("..")) continue;
            plan.push({ entry: e, target: "/var/opt/hmi/data/rw/Plugins/" + base + "/" + rel, mode: "" });
        }
        return { name: base, version: "", rtDir: "", usesSlot: false, plan, readEntry };
    }

    async function refreshAddons() {
        listEl.textContent = "Scanning /var/opt/hmi/data/rw/Plugins...";
        try {
            const r = await fetch("/folder?path=" + encodeURIComponent("/var/opt/hmi/data/rw/Plugins"));
            if (!r.ok) { listEl.textContent = "Could not list Plugins folder (" + r.status + ")."; return; }
            const data = await r.json();
            const items = (data.entries || data.items || []).filter((e) => e.dir || e.type === "dir" || e.kind === "d");
            const addons = items.map((e) => e.name).filter((n) => n && n !== "." && n !== ".." && n !== "NbtAndroidAuto");
            listEl.replaceChildren();
            if (!addons.length) {
                listEl.textContent = "No extra add-ons installed yet. Core CarPlay / Android Auto (NbtAndroidAuto) is protected.";
                return;
            }
            for (const name of addons) {
                const row = document.createElement("div");
                row.className = "d-flex justify-content-between align-items-center border rounded p-2 mb-2";
                const left = document.createElement("div");
                const strong = document.createElement("strong");
                strong.textContent = name;
                const sub = document.createElement("div");
                sub.className = "small text-muted";
                sub.textContent = "/var/opt/hmi/data/rw/Plugins/" + name;
                left.append(strong, sub);
                const rm = document.createElement("button");
                rm.type = "button";
                rm.className = "btn btn-sm btn-danger";
                rm.textContent = "Remove";
                rm.addEventListener("click", async () => {
                    if (!confirm("Remove add-on \"" + name + "\" from the head unit?")) return;
                    rm.disabled = true;
                    try {
                        const res = await fetch("/addon-remove", {
                            method: "POST",
                            headers: { "Content-Type": "application/x-www-form-urlencoded" },
                            body: "name=" + encodeURIComponent(name)
                        });
                        if (!res.ok) throw "HTTP " + res.status;
                        rebootBtn.classList.remove("d-none");
                        await refreshAddons();
                    } catch (err) {
                        alert("Failed to remove " + name + ": " + err);
                        rm.disabled = false;
                    }
                });
                row.append(left, rm);
                listEl.append(row);
            }
        } catch (err) {
            listEl.textContent = "Scan failed: " + err;
        }
    }

    tab.addEventListener("shown.bs.tab", refreshAddons);
    refreshBtn.addEventListener("click", refreshAddons);

    fileInput.addEventListener("change", async () => {
        parsedAddon = null;
        installBtn.disabled = true;
        const f = fileInput.files && fileInput.files[0];
        if (!f) { infoEl.textContent = "Select a .zip archive to install."; return; }
        infoEl.textContent = "Reading " + f.name + "...";
        try {
            parsedAddon = await parseAddonZip(f);
            infoEl.textContent = "Ready: " + parsedAddon.name + (parsedAddon.version ? " (" + parsedAddon.version + ")" : "") +
                " — " + parsedAddon.plan.length + " files";
            installBtn.disabled = false;
        } catch (err) {
            infoEl.textContent = "Error: " + err;
        }
    });

    form.addEventListener("submit", async (ev) => {
        ev.preventDefault();
        if (!parsedAddon) return;
        installBtn.disabled = true;
        progWrap.classList.remove("d-none");
        progBar.style.width = "0%";
        logEl.classList.remove("d-none");
        logEl.textContent = "Installing " + parsedAddon.name + "...\n";
        try {
            let nextSlot = "a";
            let slotDir = "";
            if (parsedAddon.usesSlot && parsedAddon.rtDir) {
                try {
                    const sr = await fetch("/download?path=" + encodeURIComponent(parsedAddon.rtDir + "/slot"));
                    if (sr.ok) {
                        const cur = (await sr.text()).trim().toLowerCase();
                        if (cur.startsWith("a")) nextSlot = "b";
                    }
                } catch (_) {}
                slotDir = parsedAddon.rtDir + "/slot-" + nextSlot;
                logEl.textContent += "Target A/B slot: " + slotDir + "\n";
            }
            const resolvedPlan = parsedAddon.plan.map((item) => ({
                entry: item.entry,
                mode: item.mode,
                target: slotDir ? item.target.replace("{slot}", slotDir) : item.target
            }));
            const dirs = new Set();
            for (const item of resolvedPlan) {
                const d = item.target.slice(0, item.target.lastIndexOf("/"));
                if (d) dirs.add(d);
            }
            for (const d of dirs) {
                logEl.textContent += "mkdir " + d + "\n";
                const mr = await fetch("/addon-mkdir", {
                    method: "POST",
                    headers: { "Content-Type": "application/x-www-form-urlencoded" },
                    body: "path=" + encodeURIComponent(d)
                });
                if (!mr.ok) throw "mkdir failed for " + d + " (HTTP " + mr.status + ")";
            }
            let done = 0;
            for (const item of resolvedPlan) {
                const bytes = await parsedAddon.readEntry(item.entry);
                logEl.textContent += "upload " + item.target + " (" + bytes.length + " B)\n";
                const prog = item.mode === "755" ? "1" : "auto";
                const ur = await fetch("/upload?path=" + encodeURIComponent(item.target) + "&program=" + prog, {
                    method: "POST",
                    body: new Blob([bytes])
                });
                if (!ur.ok) throw "upload failed for " + item.target + " (HTTP " + ur.status + ")";
                ++done;
                progBar.style.width = Math.round((done / resolvedPlan.length) * 100) + "%";
            }
            if (slotDir) {
                logEl.textContent += "Activating slot-" + nextSlot + "...\n";
                const pr = await fetch("/upload?path=" + encodeURIComponent(slotDir + "/proven") + "&program=0", {
                    method: "POST",
                    body: new Blob(["1\n"])
                });
                if (!pr.ok) throw "Failed to write proven (HTTP " + pr.status + ")";
                const sr = await fetch("/upload?path=" + encodeURIComponent(parsedAddon.rtDir + "/slot") + "&program=0", {
                    method: "POST",
                    body: new Blob([nextSlot + "\n"])
                });
                if (!sr.ok) throw "Failed to switch active slot (HTTP " + sr.status + ")";
            }
            logEl.textContent += "Done! Restart the head unit to load " + parsedAddon.name + ".\n";
            rebootBtn.classList.remove("d-none");
            await refreshAddons();
        } catch (err) {
            logEl.textContent += "FAILED: " + err + "\n";
        } finally {
            installBtn.disabled = false;
        }
    });

    if (ghBtn && ghRepo) {
        ghBtn.addEventListener("click", async () => {
            const repo = (ghRepo.value || "").trim();
            if (!/^[A-Za-z0-9_.-]+\/[A-Za-z0-9_.-]+$/.test(repo)) {
                ghStatus.textContent = "Enter a valid GitHub repo like Metsavend/nbt-drivestats";
                return;
            }
            ghBtn.disabled = true;
            ghStatus.textContent = "Checking GitHub releases for " + repo + "...";
            ghResult.replaceChildren();
            try {
                const r = await fetch("https://api.github.com/repos/" + repo + "/releases?per_page=3", {
                    headers: { "Accept": "application/vnd.github+json" }
                });
                if (!r.ok) throw "GitHub HTTP " + r.status;
                const rels = await r.json();
                if (!rels.length) { ghStatus.textContent = "No releases found on " + repo + "."; return; }
                ghStatus.textContent = "Latest releases on " + repo + ":";
                for (const rel of rels) {
                    const box = document.createElement("div");
                    box.className = "border rounded p-2 mb-2";
                    const title = document.createElement("strong");
                    title.textContent = rel.name || rel.tag_name;
                    box.append(title);
                    const zips = (rel.assets || []).filter((a) => /\.zip$/i.test(a.name));
                    const links = document.createElement("div");
                    links.className = "d-flex flex-wrap gap-2 mt-2";
                    for (const a of zips) {
                        const link = document.createElement("a");
                        link.href = a.browser_download_url;
                        link.className = "btn btn-sm btn-success";
                        link.textContent = "Download " + a.name + " (" + Files_Size(a.size) + ")";
                        links.append(link);
                    }
                    if (!zips.length) {
                        const none = document.createElement("div");
                        none.className = "small text-muted mt-1";
                        none.textContent = "No .zip assets in this release.";
                        box.append(none);
                    } else {
                        box.append(links);
                    }
                    ghResult.append(box);
                }
            } catch (err) {
                ghStatus.textContent = "Could not reach GitHub: " + err;
            } finally {
                ghBtn.disabled = false;
            }
        });
    }
})();
