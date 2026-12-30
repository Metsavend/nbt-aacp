// Cluster: nbt_cluster's demo, 6WA layout tuner, and Live BMW Cluster & HUD Simulator
// (nbt_remote's cluster_state / cluster_sim / cluster_demo / cluster_layout messages).
var cluster_active = false, cluster_state = null, cluster_sim = null, cluster_timer = null, cluster_sim_timer = null, cluster_dragging = false;
var sim_countdown_timer = null, sim_countdown_m = 350;
const cluster_sliders = [   // the layout's values: key, label, min, max
    ["dx", "[[Drawing: left / right]]", -80, 80], ["dy", "[[Drawing: up / down]]", -60, 60], ["scale", "[[Drawing: size %]]", 40, 130],
    ["sx", "[[Speed sign: x]]", 0, 227], ["sy", "[[Speed sign: y]]", 0, 161], ["sr", "[[Speed sign: radius (0 hides it)]]", 0, 45],
    ["ax", "[[Alert: x]]", 0, 227], ["ay", "[[Alert: y]]", 0, 161], ["ar", "[[Alert: radius (0 hides it)]]", 0, 40],
    ["ldx", "[[Lanes: left / right]]", -120, 120], ["ldy", "[[Lanes: up / down]]", -120, 80], ["lscale", "[[Lanes: size %]]", 30, 150],
];
const cluster_shapes = [   // nav.state's lane shapes
    [1, "[[straight]]"], [2, "[[slight left]]"], [3, "[[slight right]]"], [4, "[[left]]"], [5, "[[right]]"],
    [6, "[[sharp left]]"], [7, "[[sharp right]]"], [8, "[[U-turn left]]"], [9, "[[U-turn right]]"],
];
var cluster_lanes = [ [1, false], [1, true], [1, true] ];

// Authentic BMW KOMBI / HUD 32-colour palette tables (indices 0x00..0x1F)
function Sim_Palette(idx, theme, isHud, is6wa) {
    const primary = theme === "night" ? "#FF7B1A" : theme === "sport" ? "#FF4433" : theme === "eco" ? "#38BDF8" : "#F5F7FA";
    const muted   = theme === "night" ? "#9E531A" : theme === "sport" ? "#9A3C35" : theme === "eco" ? "#2E6F8E" : "#8E96A4";
    const accent  = theme === "night" ? "#FF9633" : theme === "sport" ? "#FF2E2E" : theme === "eco" ? "#0EA5E9" : "#F59E0B";
    if (is6wa) {
        const p6wa = {
            0x00: "#000000", 0x01: "#2A2E35", 0x02: "#E12237", 0x03: "#5C1417",
            0x04: primary,   0x05: muted,     0x06: "#6B7280", 0x07: "#FFFFFF",
            0x08: "#A31621", 0x09: "#3B82F6", 0x0A: "#0B0D10", 0x0B: "#E52424",
            0x0C: "#F59E0B", 0x0D: "#22C55E", 0x0E: "#38BDF8", 0x0F: "#D1D5DB"
        };
        if (p6wa[idx] !== undefined) return p6wa[idx];
    } else if (isHud) {
        // Real BMW Colour HUD palette (verified on F10/F11/F15 & NBTemu):
        // 0x04=primary, 0x02=BMW amber-orange, 0x05=traffic-sign red, 0x07=pure white, 0x09=jet black, 0x0D=slate grey
        const pHud = {
            0x00: "#000000", 0x01: "#2A2E35", 0x02: "#FF8C00", 0x03: "#3A404B",
            0x04: primary,   0x05: "#E52424", 0x06: "#6B7280", 0x07: "#FFFFFF",
            0x08: "#8B1D24", 0x09: "#0D0F12", 0x0A: "#0A0C10", 0x0B: "#FF8C00",
            0x0C: accent,    0x0D: "#8A94A6", 0x0E: "#60A5FA", 0x0F: "#CBD5E1"
        };
        if (pHud[idx] !== undefined) return pHud[idx];
    } else {
        // Real BMW 6WB Cluster palette (verified on real 6WB & NBTemu):
        // 0x04=primary, 0x02=metallic silver, 0x03=charcoal asphalt, 0x05=red, 0x06=mid slate, 0x09=black, 0x0B=BMW orange
        const p6wb = {
            0x00: "#000000", 0x01: "#2A2E35", 0x02: "#B8C0CC", 0x03: "#373D47",
            0x04: primary,   0x05: "#E52424", 0x06: "#6B7280", 0x07: "#FFFFFF",
            0x08: "#8B1D24", 0x09: "#0D0F12", 0x0A: "#0A0C10", 0x0B: "#FF8C00",
            0x0C: accent,    0x0D: "#8A94A6", 0x0E: "#60A5FA", 0x0F: "#CBD5E1"
        };
        if (p6wb[idx] !== undefined) return p6wb[idx];
    }
    // Fallback hue spread for extended indices 0x10..0x1F (useful in Colours test mode)
    const hue = ((idx - 16) * 23) % 360;
    return "hsl(" + hue + ", 72%, 58%)";
}

function Cluster_Send(action, content) {
    if (typeof socket !== "undefined" && socket !== undefined && socket.readyState === WebSocket.OPEN)
        socket.send(JSON.stringify({ "action": action, "content": JSON.stringify(content || {}) }));
}
function Cluster_Ask() {
    if (cluster_active && !document.hidden) Cluster_Send("cluster_state");
}
function Cluster_AskSim() {
    if (cluster_active && !document.hidden) Cluster_Send("cluster_sim");
}
function Cluster_Display(e) {
    displayDefault(e);
    cluster_active = true;
    Cluster_Ask();
    Cluster_AskSim();
    HudTheme_Ask();
    Sim_Render();
    if (!cluster_timer) cluster_timer = setInterval(Cluster_Ask, 2000);
    if (!cluster_sim_timer) cluster_sim_timer = setInterval(Cluster_AskSim, 450);
    if (e) updateUrl(e);
}
const Cluster_Value = (id) => document.getElementById(id).value;

function Cluster_Demo() {
    const mode = document.querySelector('input[name="clusterMode"]:checked').value;
    document.getElementById("clusterManual").classList.toggle("d-none", mode != "manual");
    const d = { mode: mode };
    if (mode == "manual") {
        d.type = Cluster_Value("clusterType");
        const ring = d.type == "34" || d.type == "32";
        d.exitno = ring ? Cluster_Value("clusterExit") : "0";
        d.angle = ring ? Cluster_Value("clusterAngle") : "";
        d.dist = Cluster_Value("clusterDist");
        d.street = Cluster_Value("clusterStreet");
        d.speed = Cluster_Value("clusterSpeed") || "0";
        d.alert = document.getElementById("clusterAlert").checked ? "1" : "0";
        d.lanes = cluster_lanes.map((l) => l[0] + (l[1] ? "h" : "o")).join(",");
    }
    Cluster_Send("cluster_demo", d);
    Sim_Render();
}
var cluster_demo_timer = null;
function Cluster_DemoSoon() {
    if (cluster_demo_timer) clearTimeout(cluster_demo_timer);
    cluster_demo_timer = setTimeout(() => { cluster_demo_timer = null; Cluster_Demo(); }, 150);
}
function Cluster_LanesShow() {
    const box = document.getElementById("clusterLanes");
    box.textContent = "";
    cluster_lanes.forEach((l, i) => {
        const div = document.createElement("div");
        div.className = "border rounded p-1";
        const sel = document.createElement("select");
        sel.className = "form-select form-select-sm";
        for (const s of cluster_shapes) {
            const o = document.createElement("option");
            o.value = s[0]; o.textContent = s[1]; o.selected = s[0] == l[0];
            sel.appendChild(o);
        }
        sel.addEventListener("change", () => { cluster_lanes[i][0] = parseInt(sel.value); Cluster_Demo(); });
        const take = document.createElement("input");
        take.type = "checkbox"; take.className = "form-check-input ms-1"; take.checked = l[1];
        take.addEventListener("change", () => { cluster_lanes[i][1] = take.checked; Cluster_Demo(); });
        div.appendChild(sel); div.appendChild(take);
        box.appendChild(div);
    });
}
function Cluster_SlidersMake() {
    const box = document.getElementById("clusterSliders");
    for (const s of cluster_sliders) {
        const row = document.createElement("div");
        row.innerHTML = '<label class="form-label small mb-0">' + s[1] + ' <span class="fw-bold" id="clusterV_' + s[0] +
                        '"></span></label><input type="range" class="form-range" id="clusterS_' + s[0] + '" min="' + s[2] +
                        '" max="' + s[3] + '" step="1">';
        box.appendChild(row);
        const r = row.querySelector("input");
        r.addEventListener("input", () => { cluster_dragging = true; document.getElementById("clusterV_" + s[0]).textContent = r.value; Sim_Render(); });
        r.addEventListener("change", () => { cluster_dragging = false; Cluster_Layout(); });
    }
}
function Cluster_Layout() {
    const l = {};
    for (const s of cluster_sliders) l[s[0]] = document.getElementById("clusterS_" + s[0]).value;
    Cluster_Send("cluster_layout", l);
    setTimeout(Cluster_Ask, 400);
}
function Cluster_Show() {
    const st = cluster_state;
    if (!st) return;
    const L = st.layout || {};
    const sign = (L.sign || "").split(","), alert = (L.alert || "").split(","), lane = (L.lane || "0,0,100").split(",");
    const v = { dx: L.dx, dy: L.dy, scale: L.scale, sx: sign[0], sy: sign[1], sr: sign[2], ax: alert[0], ay: alert[1], ar: alert[2], ldx: lane[0], ldy: lane[1], lscale: lane[2] };
    if (!cluster_dragging)
        for (const s of cluster_sliders)
            if (v[s[0]] !== undefined && v[s[0]] !== "") {
                document.getElementById("clusterS_" + s[0]).value = v[s[0]];
                document.getElementById("clusterV_" + s[0]).textContent = v[s[0]];
            }
    document.getElementById("clusterSaved").textContent = L.saved === undefined ? "([[nbt_cluster has not said yet]])" :
        L.saved == "1" ? "([[kept]])" : "([[built in]])";
    const mode = (st.demo || {}).mode || "off";
    const radio = document.getElementById(mode == "demo" ? "clusterModeDemo" : mode == "manual" ? "clusterModeManual" :
                                          mode == "colours" ? "clusterModeColours" : "clusterModeOff");
    if (!radio.checked) { radio.checked = true; document.getElementById("clusterManual").classList.toggle("d-none", mode != "manual"); }
    Sim_Render();
}

// =================================================================================================
// BMW Cluster & HUD Canvas Simulator (Live MOST replay + Interactive Browser Preview)
// =================================================================================================
function Sim_ParseDist(str) {
    const m = (str || "").trim().match(/^([0-9]+(?:[.,][0-9]+)?)\s*(.*)$/);
    if (!m) return { num: str || "", unit: "", meters: 200 };
    const val = parseFloat(m[1].replace(",", "."));
    const unit = (m[2] || "m").trim();
    let meters = val;
    if (/^km/i.test(unit)) meters = val * 1000;
    else if (/^mi/i.test(unit)) meters = val * 1609;
    else if (/^ft/i.test(unit)) meters = val * 0.305;
    else if (/^yd/i.test(unit)) meters = val * 0.914;
    return { num: m[1], unit: unit, meters: isNaN(meters) ? 200 : meters };
}

function Sim_DrawBezel(ctx, W, H, isHud, theme) {
    ctx.clearRect(0, 0, W, H);
    if (isHud) {
        // Dark tinted windscreen with subtle road horizon perspective
        const g = ctx.createLinearGradient(0, 0, 0, H);
        g.addColorStop(0, "#050911");
        g.addColorStop(0.55, "#0a101b");
        g.addColorStop(1, "#06080c");
        ctx.fillStyle = g;
        ctx.fillRect(0, 0, W, H);
        // Subtle windscreen road lines
        ctx.strokeStyle = "rgba(120,160,210,0.08)";
        ctx.lineWidth = 1;
        ctx.beginPath();
        ctx.moveTo(0, H * 0.56); ctx.lineTo(W, H * 0.56);
        ctx.moveTo(W * 0.5 - 12, H * 0.56); ctx.lineTo(W * 0.14, H);
        ctx.moveTo(W * 0.5 + 12, H * 0.56); ctx.lineTo(W * 0.86, H);
        ctx.stroke();
        // HUD projection frame glow
        ctx.strokeStyle = "rgba(56,189,248,0.16)";
        ctx.strokeRect(20, 18, W - 40, H - 36);
    } else {
        const g = ctx.createRadialGradient(W / 2, H / 2, 20, W / 2, H / 2, W * 0.65);
        g.addColorStop(0, "#101319");
        g.addColorStop(1, "#050608");
        ctx.fillStyle = g;
        ctx.fillRect(0, 0, W, H);
        // Subtle BMW gauge arcs on left & right edges
        const ringCol = theme === "night" ? "rgba(255,123,26,0.22)" :
                        theme === "sport" ? "rgba(239,68,68,0.28)" :
                        theme === "eco"   ? "rgba(56,189,248,0.25)" : "rgba(200,210,225,0.18)";
        ctx.strokeStyle = ringCol;
        ctx.lineWidth = 3;
        ctx.beginPath(); ctx.arc(-40, H / 2, H * 0.56, -0.75, 0.75); ctx.stroke();
        ctx.beginPath(); ctx.arc(W + 40, H / 2, H * 0.56, Math.PI - 0.75, Math.PI + 0.75); ctx.stroke();
    }
}

function Sim_DrawMostShapes(ctx, shapes, ox, oy, sx, sy, theme, isHud, is6wa) {
    if (!shapes || !shapes.length) return 0;
    ctx.save();
    if (isHud) { ctx.shadowColor = "rgba(255,255,255,0.25)"; ctx.shadowBlur = 4; }
    for (const sh of shapes) {
        const type = sh[0], fc = sh[1], lc = sh[2], lw = sh[3], pts = sh[4];
        if (!pts || pts.length < 2) continue;
        if (type === 2 && pts.length === 2) {
            // 1-point circle (BMW 6WA / HUD convention)
            const r = Math.max(1, (lw / 2) * sx);
            ctx.fillStyle = Sim_Palette(lc, theme, isHud, is6wa);
            ctx.beginPath();
            ctx.arc(ox + pts[0] * sx, oy + pts[1] * sy, r, 0, Math.PI * 2);
            ctx.fill();
            continue;
        }
        ctx.beginPath();
        ctx.moveTo(ox + pts[0] * sx, oy + pts[1] * sy);
        for (let i = 2; i < pts.length; i += 2) ctx.lineTo(ox + pts[i] * sx, oy + pts[i + 1] * sy);
        if (type === 3) {
            ctx.closePath();
            ctx.fillStyle = Sim_Palette(fc, theme, isHud, is6wa);
            ctx.fill();
        } else {
            ctx.strokeStyle = Sim_Palette(lc, theme, isHud, is6wa);
            ctx.lineWidth = Math.max(1, (lw || 1) * sx);
            ctx.lineJoin = "round";
            ctx.lineCap = "round";
            ctx.stroke();
        }
    }
    ctx.restore();
    return shapes.length;
}

function Sim_DrawBar(ctx, x, y, w, h, val, maxVal, theme) {
    const pct = Math.max(0, Math.min(1, val / (maxVal || 100)));
    ctx.fillStyle = "rgba(255,255,255,0.12)";
    ctx.fillRect(x, y, w, h);
    ctx.strokeStyle = "rgba(255,255,255,0.32)";
    ctx.lineWidth = 1;
    ctx.strokeRect(x, y, w, h);
    const fillH = Math.round(h * pct);
    if (fillH > 0) {
        ctx.fillStyle = theme === "night" ? "#FF7B1A" : theme === "sport" ? "#EF4444" : theme === "eco" ? "#38BDF8" : "#F5F7FA";
        ctx.fillRect(x + 1, y + h - fillH + 1, Math.max(1, w - 2), Math.max(1, fillH - 2));
    }
}

function Sim_DrawGrid(ctx, ox, oy, w, h, sx, sy, is6wa) {
    ctx.save();
    ctx.strokeStyle = "rgba(0, 212, 255, 0.22)";
    ctx.lineWidth = 1;
    ctx.strokeRect(ox, oy, w * sx, h * sy);
    ctx.strokeStyle = "rgba(0, 212, 255, 0.08)";
    for (let gx = 20; gx < w; gx += 20) {
        ctx.beginPath(); ctx.moveTo(ox + gx * sx, oy); ctx.lineTo(ox + gx * sx, oy + h * sy); ctx.stroke();
    }
    for (let gy = 20; gy < h; gy += 20) {
        ctx.beginPath(); ctx.moveTo(ox, oy + gy * sy); ctx.lineTo(ox + w * sx, oy + gy * sy); ctx.stroke();
    }
    if (is6wa) {
        // BMW 6WA distance bar zone (x=200) & lane row boundary (y=128)
        ctx.setLineDash([4, 3]);
        ctx.strokeStyle = "rgba(251, 191, 36, 0.55)";
        ctx.beginPath(); ctx.moveTo(ox + 200 * sx, oy); ctx.lineTo(ox + 200 * sx, oy + h * sy); ctx.stroke();
        ctx.strokeStyle = "rgba(74, 222, 128, 0.55)";
        ctx.beginPath(); ctx.moveTo(ox, oy + 128 * sy); ctx.lineTo(ox + w * sx, oy + 128 * sy); ctx.stroke();
        ctx.setLineDash([]);
        ctx.fillStyle = "rgba(251, 191, 36, 0.85)";
        ctx.font = "10px monospace";
        ctx.fillText("x=200 bar", ox + 200 * sx - 52, oy + 11);
        ctx.fillStyle = "rgba(74, 222, 128, 0.85)";
        ctx.fillText("y=128 lanes", ox + 4, oy + 128 * sy - 3);
    }
    ctx.restore();
}

function Sim_RenderLiveTerminal(ctx, W, H, term, hw, isHud, theme, showGrid) {
    Sim_DrawBezel(ctx, W, H, isHud, theme);
    const is6wa = !isHud && (hw || "").startsWith("6wa");
    const primary = Sim_Palette(0x04, theme, isHud, is6wa);
    const muted = Sim_Palette(0x05, theme, isHud, is6wa);

    // Coordinate mapping matching BMW KOMBI / HUD areas
    let polyCount = 0, activeInsts = [];
    const get = (id) => term ? term[String(id)] : null;
    const isVis = (id) => { const x = get(id); return x && x.v; };

    if (is6wa) {
        const vw = 227, vh = 161;
        const scale = Math.min((W - 60) / vw, (H - 76) / vh);
        const ox = Math.round((W - vw * scale) / 2);
        const oy = 32;
        if (showGrid) Sim_DrawGrid(ctx, ox, oy, vw, vh, scale, scale, true);
        // Active draw buffers (wide 0x09/0x0A, std 0x05/0x06, colour 0x04/0x05, dec 0x08/0x09, lane 0x0A/0x0B)
        for (const id of [9, 10, 5, 6, 4, 8, 11]) {
            const o = get(id);
            if (o && o.v && o.s && o.s.length) {
                polyCount += Sim_DrawMostShapes(ctx, o.s, ox, oy, scale, scale, theme, false, true);
                activeInsts.push("0x" + id.toString(16).toUpperCase());
            }
        }
        // Distance bar (0x16 or 0x13)
        const barObj = isVis(0x16) ? get(0x16) : isVis(0x13) ? get(0x13) : null;
        if (barObj && barObj.b !== undefined) {
            Sim_DrawBar(ctx, ox + 204 * scale, oy + 14 * scale, 12 * scale, 110 * scale, barObj.b, 100, theme);
        }
        // Distance & unit text (0x03/0x04 or 0x10/0x0D)
        const distT = (isVis(0x03) && get(0x03).t) || (isVis(0x10) && get(0x10).t) || "";
        const unitT = (isVis(0x04) && get(0x04).t) || (isVis(0x0D) && get(0x0D).t) || "";
        const streetT = (isVis(0x02) && get(0x02).t) || (isVis(0x0C) && get(0x0C).t) || "";
        ctx.fillStyle = primary;
        if (distT || unitT) {
            ctx.font = "bold 20px sans-serif";
            ctx.textAlign = "right";
            ctx.fillText((distT + " " + unitT).trim(), ox + vw * scale, oy - 8);
        }
        if (streetT) {
            ctx.font = "600 15px sans-serif";
            ctx.textAlign = "center";
            ctx.fillText(streetT, W / 2, oy + vh * scale + 26);
        }
        ctx.textAlign = "left";
    } else {
        // 6WB Cluster or 6WB Colour HUD
        const vw = isHud ? 190 : 240, vh = isHud ? 130 : 175;
        const scale = Math.min((W - 70) / vw, (H - 96) / vh);
        const ox = Math.round((W - vw * scale) / 2);
        const oy = 52;
        if (showGrid) Sim_DrawGrid(ctx, ox, oy, vw, vh, scale, scale, false);
        // Street (0x1A), Distance (0x1B), Unit (0x1C)
        const streetT = (get(0x1A) && get(0x1A).t) || "";
        const distT = (get(0x1B) && get(0x1B).t) || "";
        const unitT = (get(0x1C) && get(0x1C).t) || "";
        ctx.fillStyle = primary;
        if (streetT) {
            ctx.font = "600 15px sans-serif";
            ctx.textAlign = "center";
            ctx.fillText(streetT, W / 2, 26);
        }
        if (distT || unitT) {
            ctx.font = "bold 22px sans-serif";
            ctx.textAlign = "center";
            ctx.fillText((distT + " " + unitT).trim(), W / 2, 48);
        }
        ctx.textAlign = "left";
        // Small symbol strip (0x1D / 0x1E)
        for (const id of [0x1D, 0x1E]) {
            const o = get(id);
            if (o && o.v && o.s && o.s.length) {
                polyCount += Sim_DrawMostShapes(ctx, o.s, ox + 12, oy - 8, scale * 0.75, scale * 0.75, theme, isHud, false);
                activeInsts.push("0x" + id.toString(16).toUpperCase());
            }
        }
        // Main drawing plane (0x1F / 0x20) + guiding arrow (0x21)
        for (const id of [0x1F, 0x20, 0x21]) {
            const o = get(id);
            if (o && o.v && o.s && o.s.length) {
                polyCount += Sim_DrawMostShapes(ctx, o.s, ox, oy, scale, scale, theme, isHud, false);
                activeInsts.push("0x" + id.toString(16).toUpperCase());
            }
        }
        // Bottom lane strip (0x23 / 0x24)
        for (const id of [0x23, 0x24]) {
            const o = get(id);
            if (o && o.v && o.s && o.s.length) {
                polyCount += Sim_DrawMostShapes(ctx, o.s, ox - 18, oy + vh * scale - 6, scale * 0.9, scale * 0.9, theme, isHud, false);
                activeInsts.push("0x" + id.toString(16).toUpperCase());
            }
        }
        // Distance bar (0x35)
        const barObj = isVis(0x35) ? get(0x35) : null;
        if (barObj && barObj.b !== undefined) {
            Sim_DrawBar(ctx, ox + vw * scale + 10, oy + 12, 12, vh * scale - 24, barObj.b, 100, theme);
        }
    }

    if (polyCount === 0 && !(term && Object.keys(term).length)) {
        ctx.fillStyle = muted;
        ctx.font = "13px sans-serif";
        ctx.textAlign = "center";
        ctx.fillText(isHud ? "HUD idle / no active guidance" : "Cluster idle / no active guidance", W / 2, H / 2);
        ctx.textAlign = "left";
    }
    return { polyCount, activeInsts };
}

// Standalone Browser Preview renderer (works offline without a car or NBTemu)
function Sim_DrawPreviewArrow(ctx, cx, cy, size, type, exitno, angle, primary, accent) {
    ctx.save();
    ctx.translate(cx, cy);
    ctx.fillStyle = primary;
    ctx.strokeStyle = primary;
    ctx.lineCap = "round";
    ctx.lineJoin = "round";
    const s = size;

    if (type === 34 || type === 32) {
        // Roundabout ring + exit arrow + exit number
        const cw = (type === 32);
        const r = s * 0.42;
        ctx.lineWidth = s * 0.14;
        ctx.strokeStyle = "rgba(255,255,255,0.28)";
        ctx.beginPath(); ctx.arc(0, 0, r, 0, Math.PI * 2); ctx.stroke();
        // Entry stem
        ctx.strokeStyle = primary;
        ctx.beginPath(); ctx.moveTo(0, s * 0.85); ctx.lineTo(0, r); ctx.stroke();
        // Exit direction from angle or exitno (1=right, 2=straight, 3=left)
        let deg = 180;
        if (angle !== "" && !isNaN(parseInt(angle))) deg = parseInt(angle);
        else if (exitno === 1) deg = cw ? 270 : 90;
        else if (exitno === 2) deg = 180;
        else if (exitno >= 3) deg = cw ? 90 : 270;
        const exitRad = (90 - deg) * Math.PI / 180; // 90->0(right), 180->-90(up), 270->180(left)
        ctx.beginPath();
        ctx.arc(0, 0, r, Math.PI / 2, exitRad, !cw);
        ctx.stroke();
        // Exit arm + arrowhead
        const ex = Math.cos(exitRad) * (r + s * 0.34), ey = Math.sin(exitRad) * (r + s * 0.34);
        ctx.beginPath(); ctx.moveTo(Math.cos(exitRad) * r, Math.sin(exitRad) * r); ctx.lineTo(ex, ey); ctx.stroke();
        ctx.save();
        ctx.translate(ex, ey);
        ctx.rotate(exitRad);
        ctx.beginPath();
        ctx.moveTo(s * 0.14, 0); ctx.lineTo(-s * 0.12, -s * 0.14); ctx.lineTo(-s * 0.12, s * 0.14); ctx.closePath();
        ctx.fill();
        ctx.restore();
        if (exitno > 0) {
            ctx.fillStyle = accent;
            ctx.font = "bold " + Math.round(s * 0.42) + "px sans-serif";
            ctx.textAlign = "center"; ctx.textBaseline = "middle";
            ctx.fillText(String(exitno), 0, 1);
        }
    } else if (type === 39 || type === 41 || type === 42) {
        // Destination flag
        ctx.lineWidth = s * 0.1;
        ctx.beginPath(); ctx.moveTo(-s * 0.25, s * 0.65); ctx.lineTo(-s * 0.25, -s * 0.65); ctx.stroke();
        ctx.fillStyle = primary;
        ctx.fillRect(-s * 0.2, -s * 0.62, s * 0.65, s * 0.42);
        ctx.fillStyle = "#111";
        for (let r = 0; r < 3; r++) for (let c = 0; c < 4; c++) if ((r + c) % 2 === 1)
            ctx.fillRect(-s * 0.2 + c * s * 0.162, -s * 0.62 + r * s * 0.14, s * 0.162, s * 0.14);
    } else if (type === 11 || type === 12 || type === 19 || type === 20) {
        // U-turn
        const dir = (type === 12 || type === 20) ? 1 : -1;
        ctx.lineWidth = s * 0.18;
        ctx.beginPath();
        ctx.moveTo(-dir * s * 0.26, s * 0.65);
        ctx.lineTo(-dir * s * 0.26, -s * 0.15);
        ctx.arc(0, -s * 0.15, s * 0.26, dir > 0 ? Math.PI : 0, dir > 0 ? 0 : Math.PI, dir < 0);
        ctx.lineTo(dir * s * 0.26, s * 0.35);
        ctx.stroke();
        ctx.beginPath();
        ctx.moveTo(dir * s * 0.26, s * 0.62);
        ctx.lineTo(dir * s * 0.26 - s * 0.22, s * 0.26);
        ctx.lineTo(dir * s * 0.26 + s * 0.22, s * 0.26);
        ctx.closePath(); ctx.fill();
    } else {
        // Directional turns & straight
        let dir = 0, bend = 0; // dir: -1 left, 0 straight, +1 right; bend: 1 slight, 2 normal, 3 sharp
        if ([3, 5, 13, 21, 25, 27].includes(type)) { dir = -1; bend = 1; }
        else if ([4, 6, 14, 22, 26, 28].includes(type)) { dir = 1; bend = 1; }
        else if ([7, 15, 23].includes(type)) { dir = -1; bend = 2; }
        else if ([8, 16, 24].includes(type)) { dir = 1; bend = 2; }
        else if ([9, 17].includes(type)) { dir = -1; bend = 3; }
        else if ([10, 18].includes(type)) { dir = 1; bend = 3; }
        ctx.lineWidth = s * 0.2;
        ctx.beginPath();
        ctx.moveTo(0, s * 0.68);
        let tipX = 0, tipY = -s * 0.58, ang = -Math.PI / 2;
        if (dir === 0) {
            ctx.lineTo(0, -s * 0.36);
        } else if (bend === 1) {
            ctx.lineTo(0, s * 0.05);
            tipX = dir * s * 0.42; tipY = -s * 0.48;
            ctx.lineTo(tipX * 0.8, tipY * 0.72);
            ang = Math.atan2(tipY - s * 0.05, tipX);
        } else if (bend === 2) {
            ctx.lineTo(0, -s * 0.14);
            ctx.quadraticCurveTo(0, -s * 0.34, dir * s * 0.2, -s * 0.34);
            tipX = dir * s * 0.58; tipY = -s * 0.34;
            ctx.lineTo(dir * s * 0.38, -s * 0.34);
            ang = dir > 0 ? 0 : Math.PI;
        } else {
            ctx.lineTo(0, -s * 0.28);
            tipX = dir * s * 0.46; tipY = s * 0.22;
            ctx.lineTo(tipX * 0.78, tipY * 0.55);
            ang = Math.atan2(tipY - (-s * 0.28), tipX);
        }
        ctx.stroke();
        ctx.save();
        ctx.translate(tipX, tipY);
        ctx.rotate(ang);
        ctx.beginPath();
        ctx.moveTo(s * 0.18, 0); ctx.lineTo(-s * 0.18, -s * 0.24); ctx.lineTo(-s * 0.18, s * 0.24); ctx.closePath();
        ctx.fill();
        ctx.restore();
    }
    ctx.restore();
}

function Sim_DrawPreview(ctx, W, H, isHud, is6wa, theme, showGrid) {
    Sim_DrawBezel(ctx, W, H, isHud, theme);
    const primary = Sim_Palette(0x04, theme, isHud, is6wa);
    const accent  = Sim_Palette(0x0C, theme, isHud, is6wa);
    const type = parseInt(Cluster_Value("clusterType")) || 8;
    const exitno = parseInt(Cluster_Value("clusterExit")) || 0;
    const angle = Cluster_Value("clusterAngle");
    const dist = Sim_ParseDist(Cluster_Value("clusterDist"));
    const speed = parseInt(Cluster_Value("clusterSpeed")) || 0;
    const alertOn = document.getElementById("clusterAlert").checked;
    const street = Cluster_Value("clusterStreet") || "";

    const vw = is6wa ? 227 : 240, vh = is6wa ? 161 : 175;
    const scale = Math.min((W - 70) / vw, (H - 86) / vh);
    const ox = Math.round((W - vw * scale) / 2);
    const oy = is6wa ? 30 : 48;
    if (showGrid) Sim_DrawGrid(ctx, ox, oy, vw, vh, scale, scale, is6wa);

    ctx.save();
    if (isHud) { ctx.shadowColor = "rgba(255,255,255,0.22)"; ctx.shadowBlur = 4; }
    // Street & Distance
    ctx.fillStyle = primary;
    if (!is6wa) {
        ctx.font = "600 15px sans-serif"; ctx.textAlign = "center";
        ctx.fillText(street, W / 2, 24);
        ctx.font = "bold 22px sans-serif";
        ctx.fillText((dist.num + " " + dist.unit).trim(), W / 2, 46);
    } else {
        ctx.font = "bold 20px sans-serif"; ctx.textAlign = "right";
        ctx.fillText((dist.num + " " + dist.unit).trim(), ox + vw * scale, oy - 8);
        ctx.font = "600 15px sans-serif"; ctx.textAlign = "center";
        ctx.fillText(street, W / 2, oy + vh * scale + 24);
    }
    ctx.textAlign = "left";

    // Arrow (respects 6WA tune sliders when in 6WA preview)
    const dx = is6wa ? (parseFloat(document.getElementById("clusterS_dx").value) || 0) : 0;
    const dy = is6wa ? (parseFloat(document.getElementById("clusterS_dy").value) || 0) : 0;
    const sc = is6wa ? ((parseFloat(document.getElementById("clusterS_scale").value) || 100) / 100) : 1;
    Sim_DrawPreviewArrow(ctx, ox + (vw * 0.44 + dx) * scale, oy + (vh * 0.46 + dy) * scale, 56 * scale * sc, type, exitno, angle, primary, accent);

    // Distance bar
    const barPct = dist.meters <= 300 ? Math.max(0, Math.min(100, Math.round((dist.meters / 300) * 100))) : 100;
    Sim_DrawBar(ctx, ox + (is6wa ? 204 : vw + 6) * scale, oy + 14 * scale, 12 * scale, 108 * scale, barPct, 100, theme);

    // Speed limit sign
    if (speed > 0) {
        const sx = is6wa ? (parseFloat(document.getElementById("clusterS_sx").value) || 32) : 28;
        const sy = is6wa ? (parseFloat(document.getElementById("clusterS_sy").value) || 110) : 44;
        const sr = is6wa ? (parseFloat(document.getElementById("clusterS_sr").value) || 24) : 22;
        if (sr > 0) {
            const cx = ox + sx * scale, cy = oy + sy * scale, r = sr * scale;
            ctx.beginPath(); ctx.arc(cx, cy, r, 0, Math.PI * 2);
            ctx.fillStyle = "#FFFFFF"; ctx.fill();
            ctx.lineWidth = Math.max(2, r * 0.22); ctx.strokeStyle = "#E52424"; ctx.stroke();
            ctx.fillStyle = "#111111"; ctx.font = "bold " + Math.round(r * 0.95) + "px sans-serif";
            ctx.textAlign = "center"; ctx.textBaseline = "middle";
            ctx.fillText(String(speed), cx, cy + 1);
            ctx.textAlign = "left"; ctx.textBaseline = "alphabetic";
        }
    }

    // Alert triangle
    if (alertOn) {
        const ax = is6wa ? (parseFloat(document.getElementById("clusterS_ax").value) || 32) : 28;
        const ay = is6wa ? (parseFloat(document.getElementById("clusterS_ay").value) || 48) : 96;
        const ar = is6wa ? (parseFloat(document.getElementById("clusterS_ar").value) || 20) : 18;
        if (ar > 0) {
            const cx = ox + ax * scale, cy = oy + ay * scale, r = ar * scale;
            ctx.beginPath();
            ctx.moveTo(cx, cy - r); ctx.lineTo(cx + r * 0.95, cy + r * 0.78); ctx.lineTo(cx - r * 0.95, cy + r * 0.78); ctx.closePath();
            ctx.fillStyle = "#F59E0B"; ctx.fill();
            ctx.lineWidth = Math.max(2, r * 0.18); ctx.strokeStyle = "#E52424"; ctx.stroke();
            ctx.fillStyle = "#111"; ctx.font = "bold " + Math.round(r * 1.05) + "px sans-serif";
            ctx.textAlign = "center"; ctx.textBaseline = "middle";
            ctx.fillText("!", cx, cy + r * 0.18);
            ctx.textAlign = "left"; ctx.textBaseline = "alphabetic";
        }
    }

    // Lane guidance row at bottom
    if (cluster_lanes.length) {
        const lw = 22 * scale, totalW = cluster_lanes.length * lw;
        const lx0 = ox + (vw * scale - totalW) / 2, ly = oy + (is6wa ? 132 : 144) * scale;
        cluster_lanes.forEach((l, i) => {
            const cx = lx0 + i * lw + lw / 2;
            ctx.strokeStyle = l[1] ? primary : "rgba(255,255,255,0.28)";
            ctx.lineWidth = 2.2;
            ctx.beginPath(); ctx.moveTo(cx, ly + 18); ctx.lineTo(cx, ly + 4); ctx.stroke();
            if (l[1]) {
                ctx.fillStyle = primary;
                ctx.beginPath(); ctx.moveTo(cx, ly); ctx.lineTo(cx - 5, ly + 7); ctx.lineTo(cx + 5, ly + 7); ctx.closePath(); ctx.fill();
            }
            if (i < cluster_lanes.length - 1) {
                ctx.strokeStyle = "rgba(255,255,255,0.22)"; ctx.lineWidth = 1;
                ctx.setLineDash([3, 3]);
                ctx.beginPath(); ctx.moveTo(lx0 + (i + 1) * lw, ly); ctx.lineTo(lx0 + (i + 1) * lw, ly + 20); ctx.stroke();
                ctx.setLineDash([]);
            }
        });
    }
    ctx.restore();
}

function Sim_Render() {
    const view = document.querySelector('input[name="simView"]:checked').value;
    const theme = document.getElementById("simTheme").value;
    const srcPref = document.getElementById("simSource").value;
    const showGrid = document.getElementById("simGrid").checked;

    const cWrap = document.getElementById("simClusterWrap");
    const hWrap = document.getElementById("simHudWrap");
    cWrap.classList.toggle("d-none", view === "hud");
    hWrap.classList.toggle("d-none", view === "6wa" || view === "6wb");
    cWrap.className = (view === "dual" ? "col-12 col-lg-6" : "col-12 col-lg-8") + " text-center" + (view === "hud" ? " d-none" : "");
    hWrap.className = (view === "dual" ? "col-12 col-lg-6" : "col-12 col-lg-8") + " text-center" + ((view === "6wa" || view === "6wb") ? " d-none" : "");

    const hasLive = !!(cluster_sim && cluster_sim.seq > 0);
    const liveIs6wa = hasLive && (cluster_sim.hw || "").startsWith("6wa");
    // If user explicitly picks 6WA while connected to a 6WB (or vice versa), fall back to Browser Preview for that view
    const mismatchHw = (view === "6wa" && !liveIs6wa) || (view === "6wb" && liveIs6wa);
    const useLive = (srcPref === "auto" && hasLive && !mismatchHw);
    const badge = document.getElementById("clusterSimStatus");
    if (useLive) {
        badge.className = "badge bg-success";
        badge.textContent = "LIVE • " + (cluster_sim.hw || "6wb").toUpperCase() + (cluster_sim.hud ? " + HUD" : "");
    } else {
        badge.className = "badge bg-info text-dark";
        badge.textContent = "Browser Preview";
    }

    const cCanvas = document.getElementById("clusterSimCanvas");
    const hCanvas = document.getElementById("hudSimCanvas");
    const cCtx = cCanvas.getContext("2d");
    const hCtx = hCanvas.getContext("2d");

    const is6waMode = view === "6wa" || (useLive && view === "dual" && (cluster_sim.hw || "").startsWith("6wa"));
    document.getElementById("simClusterTitle").textContent = is6waMode ? "Instrument Cluster (6WA 227×161)" : "Instrument Cluster (6WB)";

    if (useLive) {
        const cRes = Sim_RenderLiveTerminal(cCtx, cCanvas.width, cCanvas.height, cluster_sim.c, view === "6wa" ? "6wa_wide" : view === "6wb" ? "6wb" : cluster_sim.hw, false, theme, showGrid);
        const hudTerm = (cluster_sim.u && Object.keys(cluster_sim.u).length) ? cluster_sim.u : cluster_sim.c;
        const hRes = Sim_RenderLiveTerminal(hCtx, hCanvas.width, hCanvas.height, hudTerm, cluster_sim.hw, true, theme, showGrid);
        document.getElementById("simClusterInfo").textContent = cRes.polyCount + " shapes " + cRes.activeInsts.join(" ");
        document.getElementById("simHudInfo").textContent = hRes.polyCount + " shapes " + hRes.activeInsts.join(" ");
        document.getElementById("simMetaLine").textContent = "hw=" + cluster_sim.hw + "  hud=" + cluster_sim.hud + "  style=" + cluster_sim.style + "  frame=#" + cluster_sim.seq;
    } else {
        Sim_DrawPreview(cCtx, cCanvas.width, cCanvas.height, false, is6waMode, theme, showGrid);
        Sim_DrawPreview(hCtx, hCanvas.width, hCanvas.height, true, false, theme, showGrid);
        document.getElementById("simClusterInfo").textContent = is6waMode ? "227×161" : "6WB";
        document.getElementById("simHudInfo").textContent = "HUD";
        document.getElementById("simMetaLine").textContent = hasLive ? "Browser Preview (Live available: #" + cluster_sim.seq + ")" : "Offline Browser Preview (connect to NBT / NBTemu for Live MOST replay)";
    }
}

function Sim_ApplyPreset(name) {
    const presets = {
        right: { type: "8",  exit: "0", angle: "", dist: "200 m", speed: "50", alert: false, street: "Narva mnt",     lanes: [ [1,false], [5,true] ] },
        left:  { type: "7",  exit: "0", angle: "", dist: "80 m",  speed: "50", alert: false, street: "Parnu mnt",     lanes: [ [4,true], [1,false], [1,false] ] },
        rb2:   { type: "34", exit: "2", angle: "", dist: "180 m", speed: "50", alert: false, street: "Tartu mnt",     lanes: [ [1,false], [1,true] ] },
        rb3:   { type: "34", exit: "3", angle: "", dist: "120 m", speed: "50", alert: true,  street: "Jarvevana tee", lanes: [ [4,true], [1,false] ] },
        hwy:   { type: "4",  exit: "0", angle: "", dist: "400 m", speed: "110",alert: false, street: "E20 Peterburi", lanes: [ [1,false], [1,false], [3,true], [5,true] ] },
        alert: { type: "0",  exit: "0", angle: "", dist: "650 m", speed: "90", alert: true,  street: "Tallinn-Tartu", lanes: [ [1,true], [1,true] ] }
    };
    const p = presets[name];
    if (!p) return;
    document.getElementById("clusterModeManual").checked = true;
    document.getElementById("clusterManual").classList.remove("d-none");
    document.getElementById("clusterType").value = p.type;
    document.getElementById("clusterExit").value = p.exit;
    document.getElementById("clusterAngle").value = p.angle;
    document.getElementById("clusterDist").value = p.dist;
    document.getElementById("clusterSpeed").value = p.speed;
    document.getElementById("clusterAlert").checked = p.alert;
    document.getElementById("clusterStreet").value = p.street;
    cluster_lanes = p.lanes.map((x) => [x[0], x[1]]);
    Cluster_LanesShow();
    Cluster_Demo();
}

function Sim_ToggleCountdown() {
    const btn = document.getElementById("simCountdownBtn");
    if (sim_countdown_timer) {
        clearInterval(sim_countdown_timer);
        sim_countdown_timer = null;
        btn.innerHTML = '<i class="fas fa-play"></i>&nbsp;[[Countdown]]';
        return;
    }
    sim_countdown_m = 350;
    btn.innerHTML = '<i class="fas fa-stop"></i>&nbsp;[[Stop]]';
    document.getElementById("clusterModeManual").checked = true;
    document.getElementById("clusterManual").classList.remove("d-none");
    sim_countdown_timer = setInterval(() => {
        document.getElementById("clusterDist").value = sim_countdown_m + " m";
        Cluster_Demo();
        sim_countdown_m -= 25;
        if (sim_countdown_m < 0) sim_countdown_m = 350;
    }, 600);
}

function Sim_ExportPng() {
    const view = document.querySelector('input[name="simView"]:checked').value;
    const c = document.getElementById("clusterSimCanvas");
    const h = document.getElementById("hudSimCanvas");
    const out = document.createElement("canvas");
    if (view === "dual") {
        out.width = c.width + h.width + 16; out.height = c.height;
        const ctx = out.getContext("2d");
        ctx.fillStyle = "#080a0e"; ctx.fillRect(0, 0, out.width, out.height);
        ctx.drawImage(c, 0, 0); ctx.drawImage(h, c.width + 16, 0);
    } else {
        const src = view === "hud" ? h : c;
        out.width = src.width; out.height = src.height;
        out.getContext("2d").drawImage(src, 0, 0);
    }
    const a = document.createElement("a");
    a.download = "bmw-cluster-sim-" + Date.now() + ".png";
    a.href = out.toDataURL("image/png");
    a.click();
}

Cluster_SlidersMake();
Cluster_LanesShow();
document.querySelectorAll('input[name="clusterMode"]').forEach((r) => r.addEventListener("change", Cluster_Demo));
for (const id of ["clusterType", "clusterExit", "clusterSpeed", "clusterAlert"])
    document.getElementById(id).addEventListener("change", Cluster_Demo);
for (const id of ["clusterDist", "clusterStreet", "clusterExit", "clusterAngle", "clusterSpeed"])
    document.getElementById(id).addEventListener("input", Cluster_DemoSoon);
document.getElementById("clusterLaneAdd").addEventListener("click", () => {
    if (cluster_lanes.length < 8) { cluster_lanes.push([1, false]); Cluster_LanesShow(); Cluster_Demo(); }
});
document.getElementById("clusterLaneRemove").addEventListener("click", () => {
    if (cluster_lanes.length) { cluster_lanes.pop(); Cluster_LanesShow(); Cluster_Demo(); }
});
document.getElementById("clusterRevert").addEventListener("click", () => { Cluster_Send("cluster_revert"); setTimeout(Cluster_Ask, 400); setTimeout(Cluster_Ask, 2500); });
document.querySelectorAll('input[name="simView"]').forEach((r) => r.addEventListener("change", Sim_Render));
for (const id of ["simTheme", "simSource", "simGrid"])
    document.getElementById(id).addEventListener("change", Sim_Render);
document.querySelectorAll('[data-sim-preset]').forEach((b) => b.addEventListener("click", () => Sim_ApplyPreset(b.getAttribute("data-sim-preset"))));
document.getElementById("simCountdownBtn").addEventListener("click", Sim_ToggleCountdown);
document.getElementById("simExportPng").addEventListener("click", Sim_ExportPng);

// ---- Custom HUD Theme Pack (hud-theme.json) ----
var hud_theme_current = null;
const HUD_QUICK_PACKS = {
    msport:  { name: "M-Sport Red",  version: 1, base: "modern", showRoad: true,  scale: 1.04, bevelX: 2.0, bevelY: 5.5, colors: { arrowMain: 4, arrowBevel: 5, arrowShadow: 3, crossRoad: 13, laneActive: 5, laneInactive: 13, speedRing: 5, speedDisc: 7, speedInk: 9, alertRing: 5, alertFill: 7, alertInk: 9 } },
    alpine:  { name: "Alpine Cyan",  version: 1, base: "street", showRoad: true,  scale: 1.0,  bevelX: 1.8, bevelY: 6.2, colors: { arrowMain: 14, arrowBevel: 13, arrowShadow: 3, crossRoad: 13, laneActive: 14, laneInactive: 4, speedRing: 5, speedDisc: 7, speedInk: 9 } },
    amber3d: { name: "Amber Street", version: 1, base: "street", showRoad: true,  scale: 1.02, bevelX: 1.6, bevelY: 6.8, colors: { arrowMain: 2, arrowBevel: 3, arrowShadow: 3, crossRoad: 3, laneActive: 4, laneInactive: 2, speedRing: 5, speedDisc: 7, speedInk: 9 } },
    cyber:   { name: "Cyber Hollow", version: 1, base: "hollow", showRoad: false, scale: 1.08, lineWidth: 3, colors: { arrowMain: 14, arrowBevel: 2, crossRoad: 13, laneActive: 2, laneInactive: 14, speedRing: 5, speedDisc: 7, speedInk: 9 } }
};
function HudTheme_Ask() {
    if (cluster_active && !document.hidden) Cluster_Send("cluster_theme_get");
}
function HudTheme_RenderState(d) {
    const badge = document.getElementById("hudThemeBadge");
    const msg = document.getElementById("hudThemeMsg");
    if (!badge) return;
    hud_theme_current = d && d.theme ? d.theme : null;
    if (d && d.active && hud_theme_current) {
        badge.className = "badge bg-success";
        badge.textContent = hud_theme_current.name ? ("Active: " + hud_theme_current.name) : "Active: Custom Pack";
        if (msg) msg.textContent = "Custom HUD Theme Pack active (" + (hud_theme_current.base || "modern") + ", " + Object.keys(hud_theme_current.shapes || {}).length + " custom shapes).";
    } else if (hud_theme_current) {
        badge.className = "badge bg-warning text-dark";
        badge.textContent = "Saved (" + (hud_theme_current.name || "Custom") + ")";
    } else {
        badge.className = "badge bg-secondary";
        badge.textContent = "Built-in (" + ((d && d.style) || "regular") + ")";
    }
}
function HudTheme_SaveObj(obj) {
    const txt = JSON.stringify(obj);
    if (txt.length > 32768) {
        document.getElementById("hudThemeMsg").textContent = "Theme JSON exceeds 32 KB limit.";
        return;
    }
    Cluster_Send("cluster_theme_save", { json: txt, activate: "1" });
    setTimeout(Cluster_AskSim, 500);
}
if (document.getElementById("hudThemeUpload")) {
    document.getElementById("hudThemeUpload").addEventListener("click", () => {
        const inp = document.getElementById("hudThemeFile");
        if (!inp.files || !inp.files[0]) { document.getElementById("hudThemeMsg").textContent = "Choose a .json HUD Theme Pack first."; return; }
        const r = new FileReader();
        r.onload = () => {
            try {
                const obj = JSON.parse(r.result);
                if (!obj || typeof obj !== "object") throw new Error("not object");
                HudTheme_SaveObj(obj);
            } catch (e) {
                document.getElementById("hudThemeMsg").textContent = "Invalid JSON file: " + e.message;
            }
        };
        r.readAsText(inp.files[0]);
    });
    document.querySelectorAll("[data-hud-pack]").forEach((b) => b.addEventListener("click", () => {
        const p = HUD_QUICK_PACKS[b.getAttribute("data-hud-pack")];
        if (p) HudTheme_SaveObj(p);
    }));
    document.getElementById("hudThemeDownload").addEventListener("click", () => {
        const obj = hud_theme_current || HUD_QUICK_PACKS.msport;
        const blob = new Blob([JSON.stringify(obj, null, 2)], { type: "application/json" });
        const a = document.createElement("a");
        a.href = URL.createObjectURL(blob);
        a.download = "hud-theme.json";
        a.click();
    });
    document.getElementById("hudThemeReset").addEventListener("click", () => {
        Cluster_Send("cluster_theme_reset");
        setTimeout(Cluster_AskSim, 500);
    });
}

document.addEventListener("visibilitychange", () => { Cluster_Ask(); Cluster_AskSim(); HudTheme_Ask(); });
cbDisplayDefault.push((e) => { cluster_active = false; });
cbSocketOnOpen.push((event) => { if (cluster_active) { Cluster_Ask(); Cluster_AskSim(); HudTheme_Ask(); } });
cbSocketOnMessage.push((event) => {
    if (typeof event.data != "string") return;
    if (event.data.startsWith('{"action":"cluster_state"')) {
        cluster_state = JSON.parse(event.data).data;
        if (cluster_active) Cluster_Show();
    } else if (event.data.startsWith('{"action":"cluster_sim"')) {
        const d = JSON.parse(event.data).data;
        if (d && d.seq) cluster_sim = d;
        if (cluster_active) Sim_Render();
    } else if (event.data.startsWith('{"action":"cluster_theme"')) {
        HudTheme_RenderState(JSON.parse(event.data).data);
    } else if (event.data.startsWith('{"action":"cluster_theme_status"')) {
        const st = JSON.parse(event.data).data;
        const el = document.getElementById("hudThemeMsg");
        if (el && st && st.msg) el.textContent = st.msg;
    }
});
Sim_Render();
