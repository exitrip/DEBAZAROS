// audio.js - audio routing, file playback, recording and input levels
// (debazd sound.c + the ALSA card DEBAZ). Files: the Media tab's "Audio" list.
import * as net from "./net.js";
import { h, card, row, toast } from "./ui.js";
import * as mixer from "./mixer.js";

const OUTS = [
  { name: "HDMI 0", sources: ["auto", "linux", "input", "i2s", "tone", "off"] },
  { name: "HDMI 1", sources: ["auto", "linux", "input", "i2s", "tone", "off"] },
  { name: "I2S out", sources: ["auto", "linux", "input", "off"] },
];
const SOURCE_HELP = {
  auto: "Linux audio while something plays on this output, else the HDMI 2 input",
  linux: "only audio played by the board (files, movies)",
  input: "the audio of the HDMI 2 input",
  i2s: "the I2S input (user I/O pins)",
  tone: "the test tone",
  off: "no audio (HDMI 0/1: plain DVI signal, for DVI monitors)",
};
let synth, ticks = 0;
let timer, files = [], outEls = [], fileSel, outSel, loopBox, recName, recSecs, recState, meters;

function setSource(n, src) {
  net.msg(`/audio/out/${n}/source`, src);
}

async function loadFiles() {
  const r = await net.collect(net.message("/files", "audio"), "/file", "/file/end").catch(() => []);
  files = r.map((a) => a[0]).sort();
  fileSel.replaceChildren(...(files.length ? files.map((f) => h("option", { value: f }, f))
    : [h("option", { value: "" }, "no files in /media/debaz/audio")]));
}

function poll() {
  if (ticks++ % 4 === 0) net.msg("/synth");
  mixer.poll();
  net.msg("/audio/status");
  net.msg("/audio/rx/peak/l");
  net.msg("/audio/rx/peak/r");
  net.msg("/audio/rx/active");
  net.msg("/audio/rx/clear", 1);
}

function outCard(n) {
  const sel = h("select", { title: `what this output plays\n/audio/out/${n}/source <name>`,
    onchange: () => setSource(n, sel.value) },
    h("option", { value: "?" }, "(not set)"),
    ...OUTS[n].sources.map((s) => h("option", { value: s, title: SOURCE_HELP[s] }, s)));
  const now = h("span.hint", {}, "");
  const stop = h("button", { title: `/audio/stop ${n}`, onclick: () => net.msg("/audio/stop", n) }, "Stop");
  outEls[n] = { sel, now };
  return card(OUTS[n].name, row("source", sel), row("playing", now, stop),
    h("p.hint", {}, n < 2 ? "Any source but off switches the output to HDMI mode with audio. Off = a plain DVI signal: " +
      "use it for a DVI monitor (the HDMI data islands can make one lose sync)."
                          : "I2S needs the user I/O pins set to bclk/lrclk/dout (Effects → /io)."));
}

// the MIDI synth (dzaudio, debazd /synth): off at boot, Lua midi starts it
function synthCard() {
  const chip = h("span.chip", { title: "/synth: running | starting | stopped" }, "–");
  const outs = h("select", { title: "/synth/start <outs>: the DEBAZ outputs it plays on (it owns them; movie audio goes through it)" },
    h("option", { value: "0,1" }, "HDMI 0 + HDMI 1"),
    h("option", { value: "0" }, "HDMI 0"),
    h("option", { value: "1" }, "HDMI 1"));
  const start = h("button.primary", { title: "/synth/start <outs>", onclick: () => { net.msg("/synth/start", outs.value); setTimeout(() => net.msg("/synth"), 1500); } }, "Start");
  const stop = h("button", { title: "/synth/stop: frees ~7 % of a core and ~18 MB RAM", onclick: () => { net.msg("/synth/stop"); setTimeout(() => net.msg("/synth"), 800); } }, "Stop");
  synth = { chip, start, stop };
  return card(["MIDI synth", chip],
    row("outputs", outs),
    row(null, start, stop),
    h("p.hint", {}, "General MIDI (fluidsynth in dzaudio). Off at boot; a Lua script's first midi.* call starts it. " +
      "Idle it uses ~7 % of a core and ~18 MB RAM: stop it when no script plays MIDI. " +
      "Routing: /mix/... (sw/README.md \"dzaudio\")."));
}

let lastSynth = "";
function synthState(st) {
  if (!synth) return;
  if (st !== lastSynth) { lastSynth = st; mixer.refresh(st === "running" ? 300 : 0); }
  synth.chip.textContent = st;
  synth.chip.className = "chip " + (st === "running" ? "ok" : st === "starting" ? "warn" : "off");
  synth.start.disabled = st !== "stopped";
  synth.stop.disabled = st === "stopped";
}

function meter() {
  const bar = h("i");
  return { el: h("div.meter", {}, bar), bar };
}

export function init(root) {
  fileSel = h("select", { title: "/audio/play <out> <file> [loop]: the file (/files audio)" });
  outSel = h("select", { title: "/audio/play <out> ...: 0 HDMI 0, 1 HDMI 1, 2 I2S" },
    OUTS.map((o, i) => h("option", { value: i }, o.name)));
  loopBox = h("input", { type: "checkbox", title: "/audio/play ... <loop 0|1>" });
  recName = h("input", { type: "text", value: "capture", title: "file name (.wav is added)\n/audio/rec <name> [secs]" });
  recSecs = h("input", { type: "number", min: 0, max: 3600, value: 0, title: "seconds, 0 = until stop\n/audio/rec <name> <secs>" });
  recState = h("span.hint", {}, "");
  meters = { l: meter(), r: meter(), state: h("span.hint", {}, "") };

  const mix = h("div", { style: "grid-column:1/-1" });
  mixer.init(mix);
  root.append(h("div.grid", {},
    synthCard(), mix, outCard(0), outCard(1), outCard(2),
    card("Play a file",
      row("file", fileSel, h("button", { title: "/files audio", onclick: loadFiles }, "↻")),
      row("output", outSel, h("label", {}, loopBox, " loop")),
      row(null,
        h("button.primary", { title: "/audio/play <out> <file> <loop>", onclick: () => {
          if (!fileSel.value) return toast("no file", true);
          net.msg("/audio/play", parseInt(outSel.value), fileSel.value, loopBox.checked ? 1 : 0);
        } }, "Play"),
        h("button", { title: "/audio/stop", onclick: () => net.msg("/audio/stop") }, "Stop all")),
      h("p.hint", {}, "Upload files in the Media tab (Audio). ffmpeg plays wav, mp3, flac, ogg, " +
        "and the audio of movie files. Movies can also play their own audio: Media → Movies.")),
    card("Record the HDMI 2 input",
      row("name", recName, h("label", {}, "s"), recSecs),
      row(null,
        h("button.danger", { title: "/audio/rec <name> <secs>", onclick: () => net.msg("/audio/rec", recName.value, parseFloat(recSecs.value) || 0) }, "● Record"),
        h("button", { title: "/audio/rec/stop", onclick: () => net.msg("/audio/rec/stop") }, "Stop"), recState),
      h("p.hint", {}, "48 kHz 16 bit stereo WAV into /media/debaz/audio (11 MB per minute).")),
    card("HDMI 2 input level",
      row("left", meters.l.el), row("right", meters.r.el), row(null, meters.state))));

  net.on("/audio/out", (m) => {
    if (m.path !== "/audio/out") return;
    const [n, file, loop, src] = m.args;
    if (!outEls[n]) return;
    outEls[n].now.textContent = file ? file + (loop ? " (loop)" : "") : "—";
    if (src && document.activeElement !== outEls[n].sel) outEls[n].sel.value = src;
  });
  net.on("/synth", (m) => { if (m.path === "/synth") synthState(m.args[0]); });
  net.on("/audio/rec", (m) => {
    if (m.path !== "/audio/rec") return;
    const [file, secs] = m.args;
    recState.textContent = file ? `recording ${file}: ${secs.toFixed(0)} s` : "";
  });
  net.on("/value", (m) => {
    const [path, raw] = m.args;
    if (path === "/audio/rx/peak/l") meters.l.bar.style.width = `${(100 * raw) / 32768}%`;
    else if (path === "/audio/rx/peak/r") meters.r.bar.style.width = `${(100 * raw) / 32768}%`;
    else if (path === "/audio/rx/active") meters.state.textContent = raw ? "audio arrives" : "no audio on the input";
  });
  net.on("/ok", (m) => {
    if (m.args[0] === "/audio/play") toast(`playing ${m.args[2]} on ${OUTS[m.args[1]].name}`);
    if (m.args[0] === "/audio/rec") toast(`recording ${m.args[1]}`);
    if (m.args[0] === "/audio/rec/stop") { toast(`saved ${m.args[1]}`); loadFiles(); }
  });
}

export function connected() {
  loadFiles();
  net.msg("/synth");
}

export function show() {
  loadFiles();
  clearInterval(timer);
  timer = setInterval(() => {
    if (document.getElementById("tab-audio").classList.contains("active")) poll();
    else clearInterval(timer);
  }, 250);
}
