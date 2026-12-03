// mixer.js - the audio mixer card (dzaudio, 2026-12-02): which input goes to
// which output, gains, live levels, and a warning when an output gets sound
// but its HDMI audio is off. debazd passes /mix/* on to dzaudio and returns
// the replies of queries (levels, info, status, streams, routes, gains).
// Cues record the routing (/mix/routes, /mix/gain, /mix/pair/<p>/gain): what
// is set here is what the next Rec stores, and a cue go sets it again.
import * as net from "./net.js";
import { h, card, row } from "./ui.js";

const N_MIDI = 16;
let el = null;            // the card's parts
let info = null;          // { outch, fx, voices, sbase, pairs: [{ label, dev }] }
let routes = new Map();   // "<in>><pair>" -> gain (stereo routes; streams included)
let mono = 0;             // mono entries (not shown, counted)
let src = [];             // /audio/out/<n>/source per DEBAZ device
let lv = { out: [], inp: [] };
let open = false;         // MIDI channel rows shown
let built = "";           // the layout key the table was built for

const inName = (i) => (i < N_MIDI ? `MIDI ${i + 1}` : i === N_MIDI ? "reverb" : i === N_MIDI + 1 ? "chorus" : `s${i - info.sbase}`);
const strmLabel = (n) => (n < 12 ? `movie, slot ${n}` : `file → out ${n - 12}`);
const devName = (d) => (d === 3 ? "I2S" : d >= 0 ? `HDMI ${d}` : null);

function parseRoutes(t) {
  routes = new Map();
  mono = 0;
  for (const tok of t === "none" ? [] : t.split(" ")) {
    const m = /^(ch(\d+)|rev|cho|s(\d+)|m(\d+))>(\d+):([-\d.e]+)$/.exec(tok);
    if (!m) continue;
    if (m[4] !== undefined) { mono++; continue; }
    const i = m[2] ? Number(m[2]) - 1 : m[1] === "rev" ? N_MIDI : m[1] === "cho" ? N_MIDI + 1 : info.sbase + Number(m[3]);
    routes.set(`${i}>${m[5]}`, Number(m[6]));
  }
}

function gain(i, p) { return routes.get(`${i}>${p}`) || 0; }

// the synth group: every MIDI channel (+ the effect returns) to pair p
function synthState(p) {
  const ins = [...Array(N_MIDI).keys()];
  const n = ins.filter((i) => gain(i, p) > 0).length;
  return n === 0 ? "off" : n === N_MIDI ? "on" : "some";
}

function setSynth(p, on) {
  const ins = [...Array(N_MIDI).keys(), ...(info.fx ? [N_MIDI, N_MIDI + 1] : [])];
  for (const i of ins) net.msg("/mix/route", i, p, net.float(on ? 1 : 0));
  refresh(150);
}

function cellFor(i, p, editable) {
  const g = gain(i, p);
  if (!editable) return h("td.amix-c", { title: "set by the movie's / file's audio setting (Media tab)" }, g ? g.toFixed(2) : "–");
  const inp = h("input", { type: "number", min: 0, max: 4, step: 0.05, value: g ? String(+g.toFixed(3)) : "",
    placeholder: "off", class: "amix-g",
    title: `${inName(i)} → ${info.pairs[p].label}: gain (empty / 0 = off)\n/mix/route ${i} ${p} <gain>`,
    onchange: () => { net.msg("/mix/route", i, p, net.float(Math.max(0, Number(inp.value) || 0))); refresh(150); } });
  return h("td.amix-c", {}, inp);
}

let bars = [];            // [element, () => level] updated in place
function bar(get) {
  const b = h("i");
  bars.push([b, get]);
  setBar(b, get());
  return h("div.meter.amix-m", {}, b);
}
function setBar(b, v) {
  b.style.width = `${Math.min(100, 100 * (v || 0))}%`;
  b.style.background = v >= 1 ? "var(--bad)" : "";
}
function levels() { for (const [b, get] of bars) setBar(b, get()); }
const streamsShown = () => (info ? [...Array(16).keys()].filter((n) => info.pairs.some((q, p) => gain(info.sbase + n, p)) || lv.inp[info.sbase + n] > 0) : []);
let shownKey = "";

function render() {
  if (!el) return;
  bars = [];
  if (!info) {
    el.table.replaceChildren();
    el.warn.replaceChildren(h("span.hint", {}, "dzaudio is not running: no mixer. Start the synth (card above) or a MIDI script."));
    el.stat.textContent = "";
    return;
  }
  const P = info.pairs;
  const head = h("tr", {}, h("th", {}, "input"), h("th", {}, "level"),
    ...P.map((q, p) => h("th", { title: `output pair ${p}: ${q.sink}` }, q.label,
      bar(() => Math.max(lv.out[2 * p] || 0, lv.out[2 * p + 1] || 0)))));
  const rows = [];
  // the synth: one row for all 16 channels, opens into them
  rows.push(h("tr", {},
    h("td", {}, h("button.amix-open", { title: "show / hide the 16 MIDI channels", onclick: () => { open = !open; render(); } }, open ? "▾" : "▸"),
      " synth (MIDI 1-16)"),
    h("td", {}, bar(() => Math.max(0, ...lv.inp.slice(0, N_MIDI)))),
    ...P.map((q, p) => {
      const st = synthState(p);
      return h("td.amix-c", {}, h(`button${st === "on" ? ".primary" : ""}`, {
        title: `all MIDI channels${info.fx ? " + reverb / chorus" : ""} → ${q.label}: ${st}\nclick: ${st === "on" ? "off" : "on"} (/mix/route <in> ${p} 1|0)`,
        onclick: () => setSynth(p, st !== "on") }, st));
    })));
  const ins = [];
  if (open) for (let i = 0; i < N_MIDI; i++) ins.push(i);
  if (info.fx) ins.push(N_MIDI, N_MIDI + 1);
  for (const i of ins)
    rows.push(h("tr.amix-sub", {}, h("td", {}, inName(i)), h("td", {}, bar(() => lv.inp[i])), ...P.map((q, p) => cellFor(i, p, true))));
  // the streams that are routed or have sound: movie audio, /audio/play
  const shown = streamsShown();
  shownKey = shown.join(",");
  for (const n of shown) {
    const i = info.sbase + n;
    rows.push(h("tr", {}, h("td", { title: `stream ${n} (/tmp/dzin.${n})` }, strmLabel(n)), h("td", {}, bar(() => lv.inp[i])),
      ...P.map((q, p) => cellFor(i, p, false))));
  }
  // master + pair trims
  rows.push(h("tr", {}, h("td", {}, "trim"), h("td", {}),
    ...P.map((q, p) => {
      const t = h("input", { type: "number", min: 0, max: 4, step: 0.05, class: "amix-g", value: q.gain ?? "",
        title: `output pair gain\n/mix/pair/${p}/gain <f>`,
        onchange: () => { net.msg(`/mix/pair/${p}/gain`, net.float(Number(t.value) || 0)); refresh(150); } });
      return h("td.amix-c", {}, t);
    })));
  el.table.replaceChildren(h("thead", {}, head), h("tbody", {}, ...rows));
  if (document.activeElement !== el.master) el.master.value = info.master ?? 1;

  // warnings: sound routed to an output whose HDMI audio is off
  const w = [];
  P.forEach((q, p) => {
    const routed = [...routes].some(([k, g]) => g > 0 && Number(k.split(">")[1]) === p);
    if (routed && q.dev >= 0 && q.dev <= 2 && src[q.dev] === "off")
      w.push(h("div.warn-text", {}, `⚠ ${q.label} gets sound but its audio is off (source "off"). `,
        h("button", { title: `/audio/out/${q.dev}/source auto`, onclick: () => { net.msg(`/audio/out/${q.dev}/source`, "auto"); net.msg("/audio/status"); } },
          "Turn on")));
  });
  P.forEach((q, p) => {
    const routed = [...routes].some(([k, g]) => g > 0 && Number(k.split(">")[1]) === p);
    if (!routed) w.push(h("div.hint", {}, `${q.label}: nothing routed (silent).`));
  });
  if (mono) w.push(h("div.hint", {}, `${mono} mono route(s) set by hand (/mix/routes) are not shown.`));
  el.warn.replaceChildren(...w);
}

// a number field of the card has the focus: no rebuild under the cursor
const editing = () => el && el.table.contains(document.activeElement) && document.activeElement.tagName === "INPUT";

// ---- replies -----------------------------------------------------------------
function onInfo(a) {
  const [outch, fx, voices, sbase, sinks] = a;
  const pairs = [];
  for (const sk of (sinks || "").split(";").filter(Boolean)) {
    const [name, ch, dev] = sk.split(/:(?=[^:]*:[^:]*$)|:(?=[^:]*$)/);
    for (let c = 0; c + 1 < Number(ch); c += 2)
      pairs.push({ sink: name, dev: Number(dev), label: (devName(Number(dev)) || name) + (Number(ch) > 2 ? ` ${c / 2 + 1}` : "") });
  }
  const old = info;
  info = { outch, fx, voices, sbase, pairs, master: old?.master };
  pairs.forEach((q, p) => { if (old?.pairs[p]) q.gain = old.pairs[p].gain; });
  if (!old || old.pairs.map((q) => q.label).join() !== pairs.map((q) => q.label).join()) { render(); refresh(0); }
}

export function init(root) {
  el = {
    chip: h("span.chip", { title: "dzaudio: running / off" }, "–"),
    stat: h("span.hint", {}, ""),
    table: h("table.amix"),
    warn: h("div", {}),
    master: h("input", { type: "number", min: 0, max: 4, step: 0.05, class: "amix-g", title: "master gain\n/mix/gain <f>",
      onchange: () => { net.msg("/mix/gain", net.float(Number(el.master.value) || 0)); refresh(150); } }),
  };
  const preset = (p, t) => h("button", { title: `/mix/preset ${p}: ${t}`, onclick: () => { net.msg("/mix/preset", p); refresh(150); } }, p);
  root.append(card(["Mixer", el.chip],
    el.warn,
    h("div.amix-wrap", {}, el.table),
    row("master", el.master, preset("both", "every input to every output"),
      preset("split", "MIDI 1-8 → first output, 9-16 → second"), preset("off", "all synth routes off (streams keep theirs)")),
    row(null, el.stat),
    h("p.hint", {}, "dzaudio's routing matrix: the synth's MIDI channels and the movie / file audio streams → the outputs. " +
      "Cues record it (/mix/routes, /mix/gain, /mix/pair/<p>/gain): Rec stores what you see here, and a cue go sets it again " +
      "(🔊 marks those cues in the Cues tab). Movie audio follows the movie's audio setting.")));

  net.on("/mix/info", (m) => { if (m.path === "/mix/info") { onInfo(m.args); el.chip.textContent = "running"; el.chip.className = "chip ok"; el.chip.title = ""; } });
  let lastRoutes = "";
  net.on("/mix/routes", (m) => {
    if (m.path !== "/mix/routes" || !info) return;
    parseRoutes(m.args[0]);
    if (m.args[0] !== lastRoutes && !editing()) { lastRoutes = m.args[0]; render(); }
  });
  net.on("/mix/gain", (m) => {
    if (m.path !== "/mix/gain" || !info) return;
    info.master = +(+m.args[0]).toFixed(3);
    if (document.activeElement !== el.master) el.master.value = info.master;
  });
  net.on("/mix/pair", (m) => {
    const p = /^\/mix\/pair\/(\d+)\/gain$/.exec(m.path);
    if (!p || !info?.pairs[p[1]]) return;
    const g = +(+m.args[0]).toFixed(3);
    if (info.pairs[p[1]].gain !== g) { info.pairs[p[1]].gain = g; if (!editing()) render(); }
  });
  net.on("/mix/levels", (m) => {
    if (m.path !== "/mix/levels") return;
    const [o, i] = m.args[0].split("|");
    lv = { out: o.trim().split(/\s+/).map(Number), inp: (i || "").trim().split(/\s+/).map(Number) };
    if (streamsShown().join(",") !== shownKey && !editing()) render(); else levels();
  });
  net.on("/mix/status", (m) => {
    if (m.path !== "/mix/status") return;
    const t = m.args[0], cpu = /cpu ([\d.]+)%/.exec(t), v = /voices (\d+)/.exec(t);
    const xr = [...t.matchAll(/xruns (\d+)/g)].reduce((s, x) => s + Number(x[1]), 0);
    const down = [...t.matchAll(/(\S+) (down|stalled) xruns/g)].map((x) => `${x[1]} ${x[2]}`);
    el.stat.textContent = `voices ${v ? v[1] : "?"} · CPU ${cpu ? cpu[1] : "?"} % · xruns ${xr}` + (down.length ? ` · ⚠ ${down.join(", ")}` : "");
    el.stat.title = t;
  });
  net.on("/audio/out", (m) => {
    if (m.path !== "/audio/out" || src[m.args[0]] === m.args[3]) return;
    src[m.args[0]] = m.args[3];
    if (info && !editing()) render();
  });
  net.on("/error", (m) => {
    if (typeof m.args[1] === "string" && m.args[1].startsWith("/mix/") && /not running/.test(m.args[0])) {
      info = null; el.chip.textContent = "off"; el.chip.className = "chip off"; render();
    } else if (typeof m.args[1] === "string" && m.args[1].startsWith("/mix/") && /does not answer|no reply/.test(m.args[0])) {
      el.chip.textContent = "no answer"; el.chip.className = "chip warn";	// hung: the table stays
      el.chip.title = "dzaudio runs but does not answer (stopped / overloaded): Stop + Start on the synth card";
    }
  });
}

// the routing, gains and outputs again (after a change)
export function refresh(ms = 0) {
  setTimeout(() => {
    net.msg("/mix/info");
    if (!info) return;
    net.msg("/mix/routes");
    net.msg("/mix/gain");
    info.pairs.forEach((q, p) => net.msg(`/mix/pair/${p}/gain`));
  }, ms);
}

// from the Audio tab's poll (4 Hz): everything once a second (the meters
// hold the peak since the last query, so slow is enough)
let tick = 0;
export function poll() {
  if (tick++ % 4) return;
  if (!info) { refresh(); return; }
  net.msg("/mix/levels");
  net.msg("/mix/status");
  refresh();
}
