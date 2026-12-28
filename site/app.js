let WORLD_DATA = null;
const OPTION_VALUES = {};

const CHECKLISTS = {
  multiworld: [
    "Download the latest Ender Lilies Decrypted release (xinput1_3.dll).",
    "Copy xinput1_3.dll into your Steam folder: ENDER LILIES\\EnderLilies\\Binaries\\Win64\\ (next to EnderLiliesSteam-Win64-Shipping.exe).",
    "Generate and submit your YAML from the YAML Generator tab.",
    "Launch Ender Lilies through Steam and press F1 (or Insert) to open the in-game Archipelago overlay.",
    "Enter your server:port, Slot Name, and Password, then click Connect before loading your save.",
    "Optional: load enderlilies-poptracker.zip in PopTracker and connect to the same room."
  ],
  host: [
    "Install Archipelago 0.6.8+ and place enderlilies.apworld into Archipelago's custom_worlds folder.",
    "Collect player YAMLs (use the YAML Generator tab for Ender Lilies) into Archipelago's Players folder.",
    "Run ArchipelagoGenerate and host the resulting .zip on archipelago.gg or ArchipelagoServer.",
    "Share the host:port with players — they only need xinput1_3.dll (no LiveSplit required)."
  ],
  solo: [
    "Copy xinput1_3.dll into ENDER LILIES\\EnderLilies\\Binaries\\Win64\\.",
    "Optional: place an EnderLiliesSeed.txt next to xinput1_3.dll for a custom seed.",
    "Launch Ender Lilies, press F1, and click Play Solo to run offline with isolated saves."
  ]
};

const REGION_LAYOUT = [
  { id: "White Parish", x: 380, y: 185 },
  { id: "Cliffside Hamlet", x: 560, y: 185 },
  { id: "Witch's Thicket", x: 190, y: 215 },
  { id: "Catacombs", x: 560, y: 290 },
  { id: "Ruined Castle", x: 560, y: 80 },
  { id: "Twin Spires", x: 750, y: 120 },
  { id: "Hinterlands", x: 750, y: 25 },
  { id: "Stockade", x: 190, y: 315 },
  { id: "Verboten Domain", x: 35, y: 265 },
  { id: "The Abyss", x: 35, y: 355 }
];

const REGION_EDGES = [
  ["White Parish", "Cliffside Hamlet"],
  ["White Parish", "Witch's Thicket"],
  ["Cliffside Hamlet", "Ruined Castle"],
  ["Cliffside Hamlet", "Catacombs"],
  ["Cliffside Hamlet", "Twin Spires"],
  ["Ruined Castle", "Twin Spires"],
  ["Catacombs", "Twin Spires"],
  ["Twin Spires", "Hinterlands"],
  ["Witch's Thicket", "Stockade"],
  ["Witch's Thicket", "Verboten Domain"],
  ["Stockade", "Verboten Domain"],
  ["Verboten Domain", "The Abyss"]
];

function renderChecklist(mode) {
  const list = document.getElementById("checklist");
  list.innerHTML = "";
  (CHECKLISTS[mode] || []).forEach((step) => {
    const li = document.createElement("li");
    li.innerHTML = `<label><input type="checkbox"><span>${step}</span></label>`;
    list.appendChild(li);
  });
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
    if (typeof val === "boolean") {
      lines.push(`  ${opt.name}: ${val ? "true" : "false"}`);
    } else {
      lines.push(`  ${opt.name}: ${val}`);
    }
  }
  return lines.join("\n") + "\n";
}

function updateYamlPreview() {
  document.getElementById("yaml-preview").textContent = buildYamlText();
}

function renderOptionsForm() {
  const container = document.getElementById("options-form");
  container.innerHTML = "";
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
      wrap.style.fontWeight = "400";
      const chk = document.createElement("input");
      chk.type = "checkbox";
      chk.checked = Boolean(opt.default);
      chk.addEventListener("change", () => {
        OPTION_VALUES[opt.name] = chk.checked;
        updateYamlPreview();
      });
      wrap.appendChild(chk);
      wrap.appendChild(document.createTextNode(" Enabled"));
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

function renderRegionMap() {
  const svg = document.getElementById("region-svg");
  const ns = "http://www.w3.org/2000/svg";
  svg.innerHTML = "";

  const posById = {};
  REGION_LAYOUT.forEach((n) => { posById[n.id] = n; });

  for (const [a, b] of REGION_EDGES) {
    const na = posById[a], nb = posById[b];
    if (!na || !nb) continue;
    const line = document.createElementNS(ns, "line");
    line.setAttribute("class", "edge-line");
    line.setAttribute("x1", na.x + 70);
    line.setAttribute("y1", na.y + 24);
    line.setAttribute("x2", nb.x + 70);
    line.setAttribute("y2", nb.y + 24);
    svg.appendChild(line);
  }

  const counts = WORLD_DATA.summary.areas || {};
  for (const node of REGION_LAYOUT) {
    const g = document.createElementNS(ns, "g");
    g.setAttribute("class", "region-node");
    g.dataset.area = node.id;

    const rect = document.createElementNS(ns, "rect");
    rect.setAttribute("x", node.x);
    rect.setAttribute("y", node.y);
    rect.setAttribute("width", 140);
    rect.setAttribute("height", 48);
    g.appendChild(rect);

    const t1 = document.createElementNS(ns, "text");
    t1.setAttribute("x", node.x + 70);
    t1.setAttribute("y", node.y + 20);
    t1.setAttribute("text-anchor", "middle");
    t1.textContent = node.id;
    g.appendChild(t1);

    const t2 = document.createElementNS(ns, "text");
    t2.setAttribute("class", "sub");
    t2.setAttribute("x", node.x + 70);
    t2.setAttribute("y", node.y + 37);
    t2.setAttribute("text-anchor", "middle");
    t2.textContent = `${counts[node.id] || 0} checks`;
    g.appendChild(t2);

    g.addEventListener("click", () => {
      const sel = document.getElementById("area-filter");
      sel.value = sel.value === node.id ? "ALL" : node.id;
      document.querySelectorAll(".region-node").forEach((el) =>
        el.classList.toggle("selected", el.dataset.area === sel.value)
      );
      renderChecksTable();
    });
    svg.appendChild(g);
  }
}

function renderChecksTable() {
  const q = document.getElementById("check-search").value.trim().toLowerCase();
  const area = document.getElementById("area-filter").value;
  const group = document.getElementById("group-filter").value;
  const tbody = document.getElementById("checks-tbody");
  tbody.innerHTML = "";

  const filtered = WORLD_DATA.locations.filter((loc) => {
    if (area !== "ALL" && loc.area !== area) return false;
    if (group !== "ALL" && loc.group !== group) return false;
    if (q && !`${loc.name} ${loc.area} ${loc.vanilla_content}`.toLowerCase().includes(q)) return false;
    return true;
  });

  document.getElementById("check-count").textContent = `${filtered.length} checks`;
  const frag = document.createDocumentFragment();
  for (const loc of filtered) {
    const tr = document.createElement("tr");
    tr.innerHTML = `<td>${loc.name}</td><td>${loc.area}</td><td>${loc.group}</td><td><code>0x${loc.address.toString(16)}</code></td>`;
    frag.appendChild(tr);
  }
  tbody.appendChild(frag);
}

async function init() {
  document.querySelectorAll(".tab").forEach((btn) => {
    btn.addEventListener("click", () => {
      document.querySelectorAll(".tab").forEach((b) => b.classList.remove("active"));
      document.querySelectorAll(".panel").forEach((p) => p.classList.remove("active"));
      btn.classList.add("active");
      document.getElementById(`panel-${btn.dataset.tab}`).classList.add("active");
    });
  });

  document.querySelectorAll(".pill").forEach((btn) => {
    btn.addEventListener("click", () => {
      document.querySelectorAll(".pill").forEach((b) => b.classList.remove("active"));
      btn.classList.add("active");
      renderChecklist(btn.dataset.mode);
    });
  });
  renderChecklist("multiworld");

  const resp = await fetch("world_data.json");
  WORLD_DATA = await resp.json();

  renderOptionsForm();
  document.getElementById("player-name").addEventListener("input", updateYamlPreview);
  document.getElementById("yaml-desc").addEventListener("input", updateYamlPreview);

  document.getElementById("btn-copy-yaml").addEventListener("click", async () => {
    await navigator.clipboard.writeText(buildYamlText());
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

  const areaSel = document.getElementById("area-filter");
  Object.keys(WORLD_DATA.summary.areas || {}).sort().forEach((a) => {
    const opt = document.createElement("option");
    opt.value = a;
    opt.textContent = `${a} (${WORLD_DATA.summary.areas[a]})`;
    areaSel.appendChild(opt);
  });

  document.getElementById("check-search").addEventListener("input", renderChecksTable);
  areaSel.addEventListener("change", renderChecksTable);
  document.getElementById("group-filter").addEventListener("change", renderChecksTable);

  renderRegionMap();
  renderChecksTable();
}

init();
