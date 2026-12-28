import { parseSpoiler, RoomTracker } from "./tracker.js";

const SVG_NS = "http://www.w3.org/2000/svg";
const ROOM_PREF_KEY = "el-decrypted-room-pref";
const CHECKLIST_KEY = "el-decrypted-checklist-v1";

let WORLD_DATA = null;
let MAPS_META = null;
let LOC_BY_ADDR = new Map();
let ROOM_BY_ADDR = new Map();
let selectedRoomId = "";
let recentChecks = new Set();
let activeMode = "multiworld";

const OPTION_VALUES = {};
const viewState = { x: 0, y: 0, w: 2200, h: 1320, initialized: false };

const tracking = {
  room: null,
  spoiler: null,
  marks: new Set(),
  revealUnfound: false,
  get active() { return Boolean(this.room || this.spoiler); },
  get spoilerItems() {
    return this.spoiler?.players[this.spoiler.player]?.items ?? null;
  },
  found(addr) {
    return this.room ? this.room.found.has(addr) : this.marks.has(addr);
  },
  item(addr) {
    if (this.room) return this.room.items.get(addr) ?? "";
    if (this.spoilerItems) {
      if (this.revealUnfound || this.marks.has(addr)) return this.spoilerItems.get(addr) ?? "";
      return "";
    }
    return "";
  },
};

const MODE_LABELS = {
  multiworld: "Join Multiworld",
  host: "Host Multiworld",
  solo: "Play Solo (Offline)",
};

const REPO_URL = "https://github.com/Decryptu/enderlilies-decrypted";
const RELEASE_URL = `${REPO_URL}/releases/latest`;
const DL_DLL_URL = `${RELEASE_URL}/download/xinput1_3.dll`;
const DL_APWORLD_URL = `${RELEASE_URL}/download/enderlilies.apworld`;
const DL_TRACKER_URL = `${RELEASE_URL}/download/enderlilies-poptracker.zip`;
const AP_RELEASES_URL = "https://github.com/ArchipelagoMW/Archipelago/releases/latest";
const AP_HOST_URL = "https://archipelago.gg/uploads";
const POPTRACKER_URL = "https://github.com/black-sliver/PopTracker/releases/latest";

const CHECKLISTS = {
  multiworld: [
    [
      "Download ",
      { text: "xinput1_3.dll", href: DL_DLL_URL },
      " from the ",
      { text: "latest Ender Lilies Decrypted release", href: RELEASE_URL },
      ".",
    ],
    [
      "Copy ",
      { code: "xinput1_3.dll" },
      " into your Steam folder: ",
      { code: "ENDER LILIES\\EnderLilies\\Binaries\\Win64\\" },
      " (next to ",
      { code: "EnderLiliesSteam-Win64-Shipping.exe" },
      ").",
    ],
    [
      "Generate and submit your YAML from the ",
      { text: "Blightborn YAML Options", tab: "yaml" },
      " tab.",
    ],
    [
      "Launch Ender Lilies through Steam and press ",
      { code: "F1" },
      " (or ",
      { code: "Insert" },
      ") to open the in-game Archipelago overlay.",
    ],
    [
      "Enter your ",
      { code: "server:port" },
      ", Slot Name, and Password, then click Connect before loading your save.",
    ],
    [
      "Optional: open the ",
      { text: "World Map", tab: "map" },
      " tab on this site — or install ",
      { text: "PopTracker", href: POPTRACKER_URL },
      " with ",
      { text: "enderlilies-poptracker.zip", href: DL_TRACKER_URL },
      " — to track checks live.",
    ],
  ],
  host: [
    [
      "Install ",
      { text: "Archipelago 0.6.8+", href: AP_RELEASES_URL },
      " and download ",
      { text: "enderlilies.apworld", href: DL_APWORLD_URL },
      " into Archipelago's ",
      { code: "custom_worlds" },
      " folder.",
    ],
    [
      "Collect player YAMLs (use the ",
      { text: "Blightborn YAML Options", tab: "yaml" },
      " tab for Ender Lilies) into Archipelago's ",
      { code: "Players" },
      " folder.",
    ],
    [
      "Run ",
      { code: "ArchipelagoGenerate" },
      " and host the resulting ",
      { code: ".zip" },
      " on ",
      { text: "archipelago.gg", href: AP_HOST_URL },
      " or ",
      { code: "ArchipelagoServer" },
      ".",
    ],
    [
      "Share the ",
      { code: "host:port" },
      " with players — they only need ",
      { text: "xinput1_3.dll", href: DL_DLL_URL },
      " (no LiveSplit required).",
    ],
  ],
  solo: [
    [
      "Download ",
      { text: "xinput1_3.dll", href: DL_DLL_URL },
      " from the ",
      { text: "latest release", href: RELEASE_URL },
      " and copy it into ",
      { code: "ENDER LILIES\\EnderLilies\\Binaries\\Win64\\" },
      ".",
    ],
    [
      "Optional: place an ",
      { code: "EnderLiliesSeed.txt" },
      " next to ",
      { code: "xinput1_3.dll" },
      " for a custom seed.",
    ],
    [
      "Launch Ender Lilies, press ",
      { code: "F1" },
      ", and click Play Solo to run offline with isolated saves.",
    ],
  ],
};

const ROMAN = ["I", "II", "III", "IV", "V", "VI", "VII", "VIII"];

function startRainAtmosphere() {
  const canvas = document.getElementById("rain-canvas");
  if (!canvas) return;
  if (window.matchMedia?.("(prefers-reduced-motion: reduce)").matches) return;
  const ctx = canvas.getContext("2d");
  if (!ctx) return;

  let w = 0;
  let h = 0;
  const drops = [];
  const motes = [];

  function resize() {
    w = canvas.width = window.innerWidth;
    h = canvas.height = window.innerHeight;
  }
  resize();
  window.addEventListener("resize", resize);

  for (let i = 0; i < 64; i++) {
    drops.push({
      x: Math.random() * w,
      y: Math.random() * h,
      len: 14 + Math.random() * 22,
      speed: 3.4 + Math.random() * 3.8,
      alpha: 0.05 + Math.random() * 0.09,
    });
  }
  for (let i = 0; i < 20; i++) {
    motes.push({
      x: Math.random() * w,
      y: Math.random() * h,
      r: 1.0 + Math.random() * 1.8,
      vx: -0.25 + Math.random() * 0.5,
      vy: 0.22 + Math.random() * 0.45,
      phase: Math.random() * Math.PI * 2,
      alpha: 0.08 + Math.random() * 0.14,
    });
  }

  function tick() {
    ctx.clearRect(0, 0, w, h);

    ctx.lineWidth = 1;
    for (const d of drops) {
      ctx.strokeStyle = `rgba(210, 206, 196, ${d.alpha})`;
      ctx.beginPath();
      ctx.moveTo(d.x, d.y);
      ctx.lineTo(d.x - d.len * 0.18, d.y + d.len);
      ctx.stroke();
      d.x -= d.speed * 0.18;
      d.y += d.speed;
      if (d.y > h + 20) {
        d.y = -24;
        d.x = Math.random() * (w + 160);
      }
    }

    for (const m of motes) {
      m.phase += 0.014;
      m.x += m.vx + Math.sin(m.phase) * 0.25;
      m.y += m.vy;
      if (m.y > h + 10) {
        m.y = -10;
        m.x = Math.random() * w;
      }
      ctx.fillStyle = `rgba(235, 226, 204, ${m.alpha})`;
      ctx.beginPath();
      ctx.arc(m.x, m.y, m.r, 0, Math.PI * 2);
      ctx.fill();
    }

    requestAnimationFrame(tick);
  }
  requestAnimationFrame(tick);
}

function svgEl(tag, attrs = {}) {
  const el = document.createElementNS(SVG_NS, tag);
  for (const [k, v] of Object.entries(attrs)) {
    if (v !== undefined && v !== null) el.setAttribute(k, String(v));
  }
  return el;
}

function loadChecklistState() {
  try {
    return JSON.parse(localStorage.getItem(CHECKLIST_KEY) || "{}");
  } catch {
    return {};
  }
}

function saveChecklistState(state) {
  try {
    localStorage.setItem(CHECKLIST_KEY, JSON.stringify(state));
  } catch { /* ignore quota */ }
}

function updateChecklistProgress(mode) {
  const steps = CHECKLISTS[mode] || [];
  const state = loadChecklistState();
  const checked = new Set(state[mode] || []);
  const el = document.getElementById("checklist-progress");
  if (el) el.textContent = `${checked.size} / ${steps.length} Complete`;
}

function renderChecklist(mode) {
  activeMode = mode;
  const labelEl = document.getElementById("checklist-mode-label");
  if (labelEl) labelEl.textContent = MODE_LABELS[mode] || mode;

  const list = document.getElementById("checklist");
  list.innerHTML = "";
  const state = loadChecklistState();
  const checked = new Set(state[mode] || []);

  (CHECKLISTS[mode] || []).forEach((step, idx) => {
    const li = document.createElement("li");
    const label = document.createElement("label");

    const input = document.createElement("input");
    input.type = "checkbox";
    input.checked = checked.has(idx);
    input.addEventListener("change", () => {
      const next = loadChecklistState();
      const set = new Set(next[mode] || []);
      if (input.checked) set.add(idx);
      else set.delete(idx);
      next[mode] = [...set];
      saveChecklistState(next);
      updateChecklistProgress(mode);
    });

    const sigil = document.createElement("span");
    sigil.className = "step-sigil";
    sigil.setAttribute("aria-hidden", "true");

    const num = document.createElement("span");
    num.className = "step-num";
    num.textContent = ROMAN[idx] || String(idx + 1);

    const text = document.createElement("span");
    text.className = "step-text";
    for (const part of step) {
      if (typeof part === "string") {
        text.appendChild(document.createTextNode(part));
      } else if (part.code) {
        const c = document.createElement("code");
        c.textContent = part.code;
        text.appendChild(c);
      } else if (part.href) {
        const a = document.createElement("a");
        a.className = "step-link";
        a.href = part.href;
        a.target = "_blank";
        a.rel = "noopener noreferrer";
        a.textContent = part.text;
        a.addEventListener("click", (ev) => ev.stopPropagation());
        text.appendChild(a);
      } else if (part.tab) {
        const b = document.createElement("button");
        b.type = "button";
        b.className = "step-tab-link";
        b.textContent = part.text;
        b.addEventListener("click", (ev) => {
          ev.preventDefault();
          ev.stopPropagation();
          activateTab(part.tab);
        });
        text.appendChild(b);
      }
    }

    label.append(input, sigil, num, text);
    li.appendChild(label);
    list.appendChild(li);
  });

  updateChecklistProgress(mode);
}

function marksStorageKey(spoiler) {
  const player = spoiler.players[spoiler.player]?.name ?? "player";
  return `el-decrypted-marks:${spoiler.seed}:${player}`;
}

function loadMarks(spoiler) {
  try {
    const raw = localStorage.getItem(marksStorageKey(spoiler));
    return new Set(raw ? JSON.parse(raw) : []);
  } catch {
    return new Set();
  }
}

function saveMarks() {
  if (!tracking.spoiler) return;
  try {
    localStorage.setItem(marksStorageKey(tracking.spoiler), JSON.stringify([...tracking.marks]));
  } catch { /* ignore quota */ }
}

function buildYamlText() {
  const player = document.getElementById("player-name").value.trim() || "Lily";
  const desc = document.getElementById("yaml-desc").value.trim() || "Ender Lilies Decrypted YAML";
  const lines = [
    `name: ${player}`,
    `game: Ender Lilies`,
    `description: ${desc}`,
    `Ender Lilies:`,
    `  progression_balancing: 50`,
    `  accessibility: full`
  ];
  for (const opt of WORLD_DATA.options) {
    const val = OPTION_VALUES[opt.name];
    lines.push(`  ${opt.name}: ${typeof val === "boolean" ? (val ? "true" : "false") : val}`);
  }
  return lines.join("\n") + "\n";
}

function updateYamlPreview() {
  document.getElementById("yaml-preview").textContent = buildYamlText();
}

function renderOptionsForm() {
  const container = document.getElementById("options-form");
  container.innerHTML = "";
  const countBadge = document.getElementById("options-count");
  if (countBadge) countBadge.textContent = `${WORLD_DATA.options.length} Options`;

  for (const opt of WORLD_DATA.options) {
    OPTION_VALUES[opt.name] = opt.default;
    const card = document.createElement("div");
    card.className = "opt-card";

    const label = document.createElement("label");
    label.textContent = opt.display_name;
    card.appendChild(label);

    if (opt.type === "Choice") {
      const sel = document.createElement("select");
      for (const ch of opt.choices) {
        const o = document.createElement("option");
        o.value = ch;
        o.textContent = ch.replace(/_/g, " ");
        if (ch === opt.default) o.selected = true;
        sel.appendChild(o);
      }
      sel.addEventListener("change", () => {
        OPTION_VALUES[opt.name] = sel.value;
        updateYamlPreview();
      });
      card.appendChild(sel);
    } else if (opt.type === "Range") {
      const inp = document.createElement("input");
      inp.type = "number";
      inp.min = opt.range_start ?? 1;
      inp.max = opt.range_end ?? 10;
      inp.value = opt.default;
      inp.addEventListener("input", () => {
        OPTION_VALUES[opt.name] = Number(inp.value) || opt.default;
        updateYamlPreview();
      });
      card.appendChild(inp);
    } else {
      const wrap = document.createElement("label");
      wrap.className = "opt-toggle";
      const chk = document.createElement("input");
      chk.type = "checkbox";
      chk.checked = Boolean(opt.default);
      const box = document.createElement("span");
      box.className = "check-box";
      box.setAttribute("aria-hidden", "true");
      const txt = document.createElement("span");
      txt.textContent = chk.checked ? "Enabled" : "Disabled";
      chk.addEventListener("change", () => {
        OPTION_VALUES[opt.name] = chk.checked;
        txt.textContent = chk.checked ? "Enabled" : "Disabled";
        updateYamlPreview();
      });
      wrap.append(chk, box, txt);
      card.appendChild(wrap);
    }

    if (opt.description) {
      const d = document.createElement("div");
      d.className = "desc";
      d.textContent = opt.description;
      card.appendChild(d);
    }
    container.appendChild(card);
  }
  updateYamlPreview();
}

function attachPanZoom(viewport, svg, baseW, baseH) {
  if (!viewState.initialized) {
    Object.assign(viewState, { x: 0, y: 0, w: baseW, h: baseH, initialized: true });
  }
  const clampW = (w) => Math.min(baseW, Math.max(baseW / 6, w));

  function apply() {
    viewState.w = clampW(viewState.w);
    viewState.h = viewState.w * (baseH / baseW);
    viewState.x = Math.max(0, Math.min(baseW - viewState.w, viewState.x));
    viewState.y = Math.max(0, Math.min(baseH - viewState.h, viewState.y));
    svg.setAttribute("viewBox", `${viewState.x.toFixed(1)} ${viewState.y.toFixed(1)} ${viewState.w.toFixed(1)} ${viewState.h.toFixed(1)}`);
    viewport.classList.toggle("zoomed", viewState.w < baseW);
  }
  apply();

  function frame() {
    const rect = svg.getBoundingClientRect();
    const width = Math.min(rect.width, rect.height * (baseW / baseH)) || 1;
    const height = width * (baseH / baseW);
    return { left: rect.left + (rect.width - width) / 2, top: rect.top + (rect.height - height) / 2, width, height };
  }

  function mapPoint(clientX, clientY) {
    const box = frame();
    return [
      viewState.x + viewState.w * ((clientX - box.left) / box.width),
      viewState.y + viewState.h * ((clientY - box.top) / box.height),
    ];
  }

  function place(width, mx, my, clientX, clientY) {
    const box = frame();
    viewState.w = clampW(width);
    viewState.h = viewState.w * (baseH / baseW);
    viewState.x = mx - viewState.w * ((clientX - box.left) / box.width);
    viewState.y = my - viewState.h * ((clientY - box.top) / box.height);
    apply();
  }

  const zoomBy = (factor, cx, cy) => place(viewState.w * factor, ...mapPoint(cx, cy), cx, cy);
  const zoomCentre = (factor) => {
    const box = frame();
    zoomBy(factor, box.left + box.width / 2, box.top + box.height / 2);
  };

  viewport.addEventListener("wheel", (event) => {
    if (event.deltaY >= 0 && viewState.w >= baseW && !event.ctrlKey) return;
    event.preventDefault();
    const px = event.deltaY * (event.deltaMode === WheelEvent.DOM_DELTA_PIXEL ? 1 : 33);
    const step = Math.max(-100, Math.min(100, px * (event.ctrlKey ? 5 : 1)));
    zoomBy(1.2 ** (step / 100), event.clientX, event.clientY);
  }, { passive: false });

  const pointers = new Map();
  let grip = null;
  function centre() {
    const pts = [...pointers.values()];
    const x = pts.reduce((s, p) => s + p.x, 0) / pts.length;
    const y = pts.reduce((s, p) => s + p.y, 0) / pts.length;
    return { x, y, spread: pts.length > 1 ? Math.hypot(pts[0].x - pts[1].x, pts[0].y - pts[1].y) : 0 };
  }
  function takeGrip() {
    if (!pointers.size) {
      grip = null;
      viewport.classList.remove("dragging");
      return;
    }
    const at = centre();
    grip = { map: mapPoint(at.x, at.y), width: viewState.w, spread: at.spread };
    viewport.classList.add("dragging");
  }
  viewport.addEventListener("pointerdown", (event) => {
    if (event.button !== 0 || pointers.size > 1) return;
    if (!pointers.size && event.target.closest(".map-room.interactive")) return;
    pointers.set(event.pointerId, { x: event.clientX, y: event.clientY });
    viewport.setPointerCapture(event.pointerId);
    takeGrip();
  });
  viewport.addEventListener("pointermove", (event) => {
    const pt = pointers.get(event.pointerId);
    if (!pt) return;
    pt.x = event.clientX;
    pt.y = event.clientY;
    const at = centre();
    const width = grip.spread && at.spread ? grip.width * (grip.spread / at.spread) : grip.width;
    place(width, ...grip.map, at.x, at.y);
  });
  const release = (event) => {
    if (pointers.delete(event.pointerId)) takeGrip();
  };
  viewport.addEventListener("pointerup", release);
  viewport.addEventListener("pointercancel", release);

  return {
    zoomIn: () => zoomCentre(1 / 1.35),
    zoomOut: () => zoomCentre(1.35),
    reset: () => {
      Object.assign(viewState, { x: 0, y: 0, w: baseW, h: baseH });
      apply();
    },
  };
}

function getFilteredLocations() {
  const q = document.getElementById("check-search").value.trim().toLowerCase();
  const area = document.getElementById("area-filter").value;
  const group = document.getElementById("group-filter").value;
  const status = document.getElementById("status-filter").value;

  return WORLD_DATA.locations.filter((loc) => {
    if (selectedRoomId && ROOM_BY_ADDR.get(loc.address) !== selectedRoomId) return false;
    if (area !== "ALL" && loc.area !== area) return false;
    if (group !== "ALL" && loc.group !== group) return false;
    if (tracking.active) {
      const isFound = tracking.found(loc.address);
      if (status === "REMAINING" && isFound) return false;
      if (status === "FOUND" && !isFound) return false;
    }
    if (q) {
      const itemText = tracking.item(loc.address);
      const hay = `${loc.name} ${loc.area} ${loc.vanilla_content} ${itemText}`.toLowerCase();
      if (!hay.includes(q)) return false;
    }
    return true;
  });
}

function renderAtlas() {
  const stage = document.getElementById("atlas-container");
  if (!MAPS_META) return;

  const { width, height } = MAPS_META.projection;
  const areaFilter = document.getElementById("area-filter").value;
  const groupFilter = document.getElementById("group-filter").value;
  const statusFilter = document.getElementById("status-filter").value;

  const viewport = document.createElement("div");
  viewport.className = "atlas-viewport";
  viewport.setAttribute("role", "region");
  viewport.setAttribute("aria-label", "Land's End interactive room map");

  const svg = svgEl("svg", {
    class: "atlas-svg",
    viewBox: `0 0 ${width} ${height}`,
    preserveAspectRatio: "xMidYMid meet",
  });

  // Subtle architectural drafting grid
  const gridLayer = svgEl("g", { class: "map-grid" });
  for (let gx = 80; gx < width; gx += 80) {
    gridLayer.append(svgEl("line", { class: "map-grid-line", x1: gx, y1: 0, x2: gx, y2: height }));
  }
  for (let gy = 80; gy < height; gy += 80) {
    gridLayer.append(svgEl("line", { class: "map-grid-line", x1: 0, y1: gy, x2: width, y2: gy }));
  }
  svg.append(gridLayer);

  // Room-to-room connections
  const edgeLayer = svgEl("g", { class: "map-edges" });
  for (const edge of MAPS_META.edges || []) {
    const ra = MAPS_META.rooms[edge.a];
    const rb = MAPS_META.rooms[edge.b];
    if (!ra || !rb) continue;
    const isDimmed = areaFilter !== "ALL" && ra.area_name !== areaFilter && rb.area_name !== areaFilter;
    const line = svgEl("line", {
      class: `map-edge${edge.kind === "area_transition" ? " transition" : ""}${isDimmed ? " dimmed" : ""}`,
      x1: ra.x,
      y1: ra.y,
      x2: rb.x,
      y2: rb.y,
    });
    edgeLayer.append(line);
  }
  svg.append(edgeLayer);

  const roomLayer = svgEl("g", { class: "map-rooms" });
  const tooltip = document.createElement("div");
  tooltip.className = "atlas-tooltip";
  tooltip.hidden = true;

  for (const [roomId, room] of Object.entries(MAPS_META.rooms)) {
    const roomLocs = (room.checks || []).map((addr) => LOC_BY_ADDR.get(addr)).filter(Boolean);
    const matchingLocs = roomLocs.filter((loc) => {
      if (groupFilter !== "ALL" && loc.group !== groupFilter) return false;
      if (tracking.active) {
        const isFound = tracking.found(loc.address);
        if (statusFilter === "REMAINING" && isFound) return false;
        if (statusFilter === "FOUND" && !isFound) return false;
      }
      return true;
    });

    const hasMatching = matchingLocs.length > 0;
    const foundCount = matchingLocs.filter((loc) => tracking.found(loc.address)).length;
    const totalCount = matchingLocs.length;
    const isLit = matchingLocs.some((loc) => recentChecks.has(loc.address));
    const isSelected = selectedRoomId === roomId;
    const isDimmed = areaFilter !== "ALL" && room.area_name !== areaFilter;

    const g = svgEl("g", {
      class: "map-room",
      ...(hasMatching ? {
        tabindex: "0",
        role: "button",
        "aria-label": `${room.label}: ${tracking.active ? `${foundCount}/${totalCount} purified` : `${totalCount} checks`}`,
      } : {}),
    });

    if (hasMatching) {
      g.classList.add("interactive", "has-checks");
    }
    if (room.boss) g.classList.add("boss");
    if (isSelected) g.classList.add("selected");
    if (isDimmed) g.classList.add("dimmed");
    if (isLit) g.classList.add("lit");
    if (hasMatching && tracking.active) {
      if (foundCount === totalCount) g.classList.add("cleared");
      else if (foundCount > 0) g.classList.add("partial");
    }

    const x0 = room.x - room.w / 2;
    const y0 = room.y - room.h / 2;

    if (isSelected || isLit) {
      g.append(svgEl("rect", {
        class: "room-halo",
        x: x0 - 3,
        y: y0 - 3,
        width: room.w + 6,
        height: room.h + 6,
        rx: 1,
      }));
    }

    g.append(svgEl("rect", {
      class: "room-box",
      x: x0,
      y: y0,
      width: room.w,
      height: room.h,
      rx: 1,
    }));

    if (room.respite) {
      const rx = x0 + 5;
      const ry = y0 + 5;
      const d = 2.8;
      g.append(svgEl("polygon", {
        class: "room-respite",
        points: `${rx},${ry - d} ${rx + d},${ry} ${rx},${ry + d} ${rx - d},${ry}`,
      }));
    }

    if (hasMatching) {
      const labelNum = tracking.active ? (totalCount - foundCount) : totalCount;
      if (labelNum > 0) {
        const t = svgEl("text", {
          class: "room-count",
          x: room.x,
          y: room.y + 0.5,
        });
        t.textContent = String(labelNum);
        g.append(t);
      }

      const showTip = (event) => {
        const summary = tracking.active
          ? `${foundCount} / ${totalCount} purified (${totalCount - foundCount} remaining)`
          : `${totalCount} ${totalCount === 1 ? "check" : "checks"}`;
        const previewLines = matchingLocs.slice(0, 4).map((loc) => {
          const shortName = loc.name.includes(" - ") ? loc.name.split(" - ").slice(1).join(" - ") : loc.name;
          const foundMark = tracking.active && tracking.found(loc.address) ? "◆ " : "◇ ";
          const itemStr = tracking.item(loc.address);
          return `${foundMark}${shortName}${itemStr ? ` → ${itemStr}` : ""}`;
        });
        if (matchingLocs.length > 4) previewLines.push(`+${matchingLocs.length - 4} more…`);

        tooltip.replaceChildren();
        const titleEl = document.createElement("strong");
        titleEl.textContent = `${room.label} — ${room.area_name}`;
        const sumEl = document.createElement("small");
        sumEl.textContent = summary;
        tooltip.append(titleEl, sumEl);
        for (const line of previewLines) {
          const s = document.createElement("small");
          s.textContent = line;
          tooltip.append(s);
        }
        tooltip.hidden = false;

        const rect = stage.getBoundingClientRect();
        const box = g.getBoundingClientRect();
        const px = (event.clientX ?? box.right) - rect.left + 14;
        const py = (event.clientY ?? box.bottom) - rect.top + 14;
        tooltip.style.left = `${Math.min(Math.max(8, rect.width - 305), Math.max(8, px))}px`;
        tooltip.style.top = `${Math.min(Math.max(8, rect.height - 130), Math.max(8, py))}px`;
      };

      g.addEventListener("pointerenter", showTip);
      g.addEventListener("pointermove", showTip);
      g.addEventListener("pointerleave", () => { tooltip.hidden = true; });
      g.addEventListener("click", () => {
        selectedRoomId = selectedRoomId === roomId ? "" : roomId;
        updateRoomPill();
        renderAllMapViews();
      });
      g.addEventListener("keydown", (event) => {
        if (event.key === "Enter" || event.key === " ") {
          event.preventDefault();
          g.dispatchEvent(new MouseEvent("click", { bubbles: true }));
        }
      });
    }

    roomLayer.append(g);
  }
  svg.append(roomLayer);

  // Crisp, collision-free serif biome labels
  const labelLayer = svgEl("g", { class: "map-labels" });
  for (const area of Object.values(MAPS_META.areas || {})) {
    const isDimmed = areaFilter !== "ALL" && area.name !== areaFilter;
    const isActive = areaFilter !== "ALL" && area.name === areaFilter;
    const lx = area.label_x ?? area.cx;
    const ly = area.label_y ?? (area.y - 24);
    const halfRule = Math.max(40, area.name.length * 4.8);

    labelLayer.append(svgEl("line", {
      class: `map-area-rule${isDimmed ? " dimmed" : ""}`,
      x1: lx - halfRule,
      y1: ly + 11,
      x2: lx + halfRule,
      y2: ly + 11,
    }));

    const text = svgEl("text", {
      class: `map-area-label${isActive ? " active-area" : ""}${isDimmed ? " dimmed" : ""}`,
      x: lx,
      y: ly,
    });
    text.textContent = area.name.toUpperCase();
    labelLayer.append(text);
  }
  svg.append(labelLayer);

  viewport.append(svg);
  const controls = attachPanZoom(viewport, svg, width, height);

  const toolbar = document.createElement("div");
  toolbar.className = "atlas-toolbar";
  const bIn = document.createElement("button");
  bIn.type = "button"; bIn.textContent = "+"; bIn.title = "Zoom in";
  const bOut = document.createElement("button");
  bOut.type = "button"; bOut.textContent = "−"; bOut.title = "Zoom out";
  const bReset = document.createElement("button");
  bReset.type = "button"; bReset.textContent = "Reset"; bReset.title = "Reset view";
  bIn.addEventListener("click", controls.zoomIn);
  bOut.addEventListener("click", controls.zoomOut);
  bReset.addEventListener("click", controls.reset);
  toolbar.append(bIn, bOut, bReset);

  stage.replaceChildren(viewport, toolbar, tooltip);
}

function updateRoomPill() {
  const pill = document.getElementById("room-pill");
  if (!selectedRoomId || !MAPS_META?.rooms[selectedRoomId]) {
    pill.hidden = true;
    return;
  }
  pill.textContent = `Room: ${MAPS_META.rooms[selectedRoomId].label} ✕`;
  pill.hidden = false;
}

function updateProgressBar() {
  const wrap = document.getElementById("tracker-progress-wrap");
  const fill = document.getElementById("tracker-progress-fill");
  const text = document.getElementById("tracker-progress-text");
  const statusFilter = document.getElementById("status-filter");
  const thStatus = document.getElementById("th-status");
  const thItem = document.getElementById("th-item");

  statusFilter.hidden = !tracking.active;
  thStatus.hidden = !tracking.active;
  thItem.hidden = !tracking.active;

  if (!tracking.active) {
    wrap.hidden = true;
    return;
  }
  const total = WORLD_DATA.locations.length;
  const found = WORLD_DATA.locations.filter((loc) => tracking.found(loc.address)).length;
  const pct = total > 0 ? (found / total) * 100 : 0;
  wrap.hidden = false;
  fill.style.width = `${pct.toFixed(1)}%`;
  text.textContent = `${found} / ${total} (${pct.toFixed(1)}%)`;
}

function renderChecksTable() {
  const tbody = document.getElementById("checks-tbody");
  tbody.innerHTML = "";
  const filtered = getFilteredLocations();
  document.getElementById("check-count").textContent = `${filtered.length} checks`;

  const frag = document.createDocumentFragment();
  for (const loc of filtered) {
    const tr = document.createElement("tr");
    const isFound = tracking.active && tracking.found(loc.address);
    if (isFound) tr.classList.add("row-found");

    if (tracking.active) {
      const tdStatus = document.createElement("td");
      if (tracking.spoiler && !tracking.room) {
        const btn = document.createElement("button");
        btn.type = "button";
        btn.className = `check-status-btn${isFound ? " found" : ""}`;
        btn.textContent = isFound ? "◆ Purified" : "◇ Open";
        btn.addEventListener("click", () => {
          if (tracking.marks.has(loc.address)) tracking.marks.delete(loc.address);
          else tracking.marks.add(loc.address);
          saveMarks();
          renderAllMapViews();
        });
        tdStatus.appendChild(btn);
      } else {
        tdStatus.textContent = isFound ? "◆ Purified" : "◇ Open";
        tdStatus.style.color = isFound ? "var(--pure)" : "var(--ash)";
      }
      tr.appendChild(tdStatus);
    }

    const tdName = document.createElement("td");
    tdName.className = "col-loc";
    tdName.textContent = loc.name;
    const tdArea = document.createElement("td");
    tdArea.textContent = loc.area;
    const tdGroup = document.createElement("td");
    tdGroup.textContent = loc.group;
    tr.append(tdName, tdArea, tdGroup);

    if (tracking.active) {
      const tdItem = document.createElement("td");
      tdItem.textContent = tracking.item(loc.address) || (isFound ? "…" : "");
      tr.appendChild(tdItem);
    }

    const tdId = document.createElement("td");
    const code = document.createElement("code");
    code.textContent = `0x${loc.address.toString(16)}`;
    tdId.appendChild(code);
    tr.appendChild(tdId);

    frag.appendChild(tr);
  }
  tbody.appendChild(frag);
}

function renderAllMapViews() {
  updateProgressBar();
  renderAtlas();
  renderChecksTable();
}

function setTrackerStatus(kind, message) {
  const pill = document.getElementById("tracker-status");
  pill.textContent = message;
  pill.className = `status-sigil ${kind}`;
  const connected = kind === "connected" || kind === "connecting" || kind === "retrying";
  document.getElementById("btn-ap-connect").hidden = connected;
  document.getElementById("btn-ap-disconnect").hidden = !connected;
}

function activateTab(tabName) {
  document.querySelectorAll(".tab").forEach((b) => {
    const on = b.dataset.tab === tabName;
    b.classList.toggle("active", on);
    b.setAttribute("aria-selected", on ? "true" : "false");
  });
  document.querySelectorAll(".panel").forEach((p) => {
    p.classList.toggle("active", p.id === `panel-${tabName}`);
  });
}

async function init() {
  startRainAtmosphere();

  document.querySelectorAll(".tab").forEach((btn) => {
    btn.addEventListener("click", () => activateTab(btn.dataset.tab));
  });

  document.querySelectorAll(".pill").forEach((btn) => {
    btn.addEventListener("click", () => {
      document.querySelectorAll(".pill").forEach((b) => b.classList.remove("active"));
      btn.classList.add("active");
      renderChecklist(btn.dataset.mode);
    });
  });

  document.getElementById("btn-reset-checklist")?.addEventListener("click", () => {
    const state = loadChecklistState();
    state[activeMode] = [];
    saveChecklistState(state);
    renderChecklist(activeMode);
  });

  renderChecklist("multiworld");

  const [worldResp, metaResp] = await Promise.all([
    fetch("world_data.json"),
    fetch("./assets/maps/maps_meta.json"),
  ]);
  WORLD_DATA = await worldResp.json();
  MAPS_META = await metaResp.json();

  LOC_BY_ADDR = new Map(WORLD_DATA.locations.map((loc) => [loc.address, loc]));
  ROOM_BY_ADDR = new Map();
  for (const [roomId, room] of Object.entries(MAPS_META.rooms)) {
    for (const addr of room.checks || []) ROOM_BY_ADDR.set(addr, roomId);
  }

  renderOptionsForm();
  document.getElementById("player-name").addEventListener("input", updateYamlPreview);
  document.getElementById("yaml-desc").addEventListener("input", updateYamlPreview);

  const copyBtn = document.getElementById("btn-copy-yaml");
  copyBtn.addEventListener("click", async () => {
    await navigator.clipboard.writeText(buildYamlText());
    const prev = copyBtn.textContent;
    copyBtn.textContent = "Copied";
    setTimeout(() => { copyBtn.textContent = prev; }, 1400);
  });
  document.getElementById("btn-dl-yaml").addEventListener("click", () => {
    const player = document.getElementById("player-name").value.trim() || "Lily";
    const blob = new Blob([buildYamlText()], { type: "text/yaml" });
    const a = document.createElement("a");
    a.href = URL.createObjectURL(blob);
    a.download = `${player}.yaml`;
    a.click();
    URL.revokeObjectURL(a.href);
  });

  // Restore saved room address & slot name
  try {
    const saved = JSON.parse(localStorage.getItem(ROOM_PREF_KEY) || "{}");
    if (saved.server) document.getElementById("ap-server").value = saved.server;
    if (saved.slot) document.getElementById("ap-slot").value = saved.slot;
  } catch { /* ignore */ }

  const tracker = new RoomTracker(
    { game: WORLD_DATA.game, minimumArchipelago: WORLD_DATA.minimum_ap_version },
    {
      onStatus: (kind, msg) => setTrackerStatus(kind, msg),
      onChange: (state) => {
        tracking.room = state;
        recentChecks = new Set(state.recent || []);
        renderAllMapViews();
      },
    }
  );

  document.getElementById("tracker-form").addEventListener("submit", (event) => {
    event.preventDefault();
    const server = document.getElementById("ap-server").value.trim();
    const slot = document.getElementById("ap-slot").value.trim();
    const pass = document.getElementById("ap-pass").value;
    try {
      localStorage.setItem(ROOM_PREF_KEY, JSON.stringify({ server, slot }));
    } catch { /* ignore */ }
    try {
      tracker.connect(server, slot, pass, window.location.protocol === "https:");
    } catch (err) {
      setTrackerStatus("error", err.message || String(err));
    }
  });

  document.getElementById("btn-ap-disconnect").addEventListener("click", () => {
    tracker.disconnect(true);
    tracking.room = null;
    recentChecks.clear();
    renderAllMapViews();
  });

  // Spoiler log support
  document.getElementById("spoiler-file").addEventListener("change", async (event) => {
    const file = event.target.files?.[0];
    if (!file) return;
    try {
      const text = await file.text();
      const parsed = parseSpoiler(text, WORLD_DATA);
      tracking.spoiler = { seed: parsed.seed, players: parsed.players, player: 0 };
      tracking.marks = loadMarks(tracking.spoiler);

      const ctrl = document.getElementById("spoiler-controls");
      const sel = document.getElementById("spoiler-player");
      document.getElementById("spoiler-summary").textContent =
        `Spoiler loaded${parsed.seed ? ` (Seed ${parsed.seed})` : ""} — click rows to mark progress.`;
      sel.replaceChildren();
      parsed.players.forEach((p, idx) => {
        const o = document.createElement("option");
        o.value = String(idx);
        o.textContent = p.name || `Player ${idx + 1}`;
        sel.appendChild(o);
      });
      sel.hidden = parsed.players.length <= 1;
      ctrl.hidden = false;
      if (!tracking.room) setTrackerStatus("connected", `Spoiler: ${parsed.players[0].name || "Solo"}`);
      renderAllMapViews();
    } catch (err) {
      setTrackerStatus("error", err.message || String(err));
    } finally {
      event.target.value = "";
    }
  });

  document.getElementById("spoiler-player").addEventListener("change", (event) => {
    if (!tracking.spoiler) return;
    tracking.spoiler.player = Number(event.target.value) || 0;
    tracking.marks = loadMarks(tracking.spoiler);
    renderAllMapViews();
  });

  document.getElementById("spoiler-reveal").addEventListener("change", (event) => {
    tracking.revealUnfound = event.target.checked;
    renderAllMapViews();
  });

  document.getElementById("btn-spoiler-clear").addEventListener("click", () => {
    tracking.spoiler = null;
    tracking.marks.clear();
    document.getElementById("spoiler-controls").hidden = true;
    if (!tracking.room) setTrackerStatus("closed", "Not connected");
    renderAllMapViews();
  });

  const areaSel = document.getElementById("area-filter");
  Object.keys(WORLD_DATA.summary.areas || {}).sort().forEach((a) => {
    const opt = document.createElement("option");
    opt.value = a;
    opt.textContent = `${a} (${WORLD_DATA.summary.areas[a]})`;
    areaSel.appendChild(opt);
  });

  document.getElementById("room-pill").addEventListener("click", () => {
    selectedRoomId = "";
    updateRoomPill();
    renderAllMapViews();
  });

  document.getElementById("check-search").addEventListener("input", renderChecksTable);
  areaSel.addEventListener("change", renderAllMapViews);
  document.getElementById("group-filter").addEventListener("change", renderAllMapViews);
  document.getElementById("status-filter").addEventListener("change", renderAllMapViews);

  renderAllMapViews();
}

init();
