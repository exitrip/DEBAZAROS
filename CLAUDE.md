# DEBAZAROS — project notes for Claude

**What this actually is:** a 2-channel video playback + effects unit (standalone art
installation) built on a reclaimed EBAZ4205 crypto-miner control board (Zynq XC7Z010),
with a custom adapter PCB (`pcb/3xHDMI/`) providing power and two DVI/HDMI connectors.
It plays a looping movie via ffmpeg into a framebuffer and manipulates PL-based video
mixers/oscillators via `devmem` for generative feedback effects.

**What it is NOT:** the top-level `README.md`, `docs/`, and most folders describe the
*upstream project this was forked from* — Guido's "EBAZ4205 SDR and Spectrum" software
defined radio. All SDR/radio documentation is wildly out of date and irrelevant.
Working branch (Nov 2 2026): **`main`** (one tree, no other worktrees) = dsp-pipe
fast-forwarded: signed mixer + global pixel clock + mixer rev 26 (mode 1 and
colour matrix in DSP48 registers, ALL TIMING MET at 108 MHz, on the board as
artifacts/..._dsp). `signed-mixer`, `global-pclk`, `dsp-pipe` are all in main.
`capture-reset` = paused experiments (not merged). `clanker` is the last stable
point; `nuMix` and the other branches are old.
Current work plan and status: `ROADMAP.md` (task 17 = cues/scenes/shows, DOING Nov 2026).
Untested work: ONE list, ROADMAP.md "Test backlog" (consolidated 2026-11-20; add new
untested items there). XADC reads 0 = hardware (VDDA needs 1V8): .137 has the
1V8 rework and its XADC WORKS (2026-11-21, iio:device0, debazd /stats temp_c,
web status chip); the other boards still read 0.

⚠️ **The Vivado project is fragile.** Recent history includes a broken/recovered build
("recovered a decent build... after breaking trying out frame buffer read IP").
Never hand-edit `.bd`/`.xci` files; treat `Vivado/` as regenerate-only via Vivado 2022.2.

**Tcl flow (Oct 2026) — `hw/README.md`:** `hw/bd/<variant>.tcl` is now the BD
source of truth (`ebaz4205_2out1in` = the live 2-out/1-in design).
`hw/build.tcl <variant> project|build [outdir]` regenerates `build/<variant>/` (git-ignored,
deleted every run; normal GUI-openable .xpr) and writes .bit/.bit.bin/.xsa +
`hw_map.h` (address map named by full hierarchy path). After any GUI BD edit:
`hw/export_bd.tcl <variant>` (or `write_bd_tcl -force -include_layout`) → commit
the Tcl diff, else the next build erases it. Only 4 RTL files feed the BD
(DivideBy2N, div16_8_recip, dds_axi_inteface + _logic); all other RTL in
`Vivado.srcs/sources_1/new/` is unused legacy. Those 4 RTL files and the XDC
are now copied to `hw/rtl/` and `hw/xdc/` (Oct 25 2026) and build.tcl reads only
those: the Tcl flow no longer reads anything from `Vivado/`. Digilent TMDS interface def is
vendored in `ip_repo/if/` (was silently resolved from an external
`~/Documents/github/vivado-library` clone). Rebuild vs live netlist: identical
except the K17/E19 GPIO lines (ports `AUDIO_L/R`) moved 0x4120_0000 bits
[7:6]→[5:4] (write_bd_tcl dropped a stale xlconcat_2 IN0_WIDTH=6). `-read_only` project open fails on
this BD, legacy AND rebuilt (empty axi_dynclk s_axi_lite_aclk CLK_DOMAIN) —
batch scripts open a copy or the generated project read-write. Full Tcl build vs
live impl_2: same util (LUT +1, FF −12, BRAM/DSP equal), same timing character
(all fails in PXL_CLK_O @10 ns over-constraint + FCLK0→PXL GPIO crossings).
Export round-trip is clean except assign_bd_address line ORDER (nondeterministic).
Since Oct 27 2026 build.tcl runs phys_opt + post-route phys_opt (AggressiveExplore):
at ~95 % slices FCLK2 has ~0.1 ns inside the capture VDMA S2MM datamover and
the default flow failed it once (-0.39 ns). Always check FCLK2 in the report. Since dz_osc2 (build osc, Oct 29 2026) slices are at 100 %: the default directives failed FCLK2 (-0.017); `DZ_PLACE_DIRECTIVE=ExtraPostPlacementOpt DZ_ROUTE_DIRECTIVE=AggressiveExplore` (env, read by build.tcl) gave +0.268 (Explore: +0.006). ⚠️ Do NOT try the mixer word-only write patch again (user, Nov 2 2026): it failed to help placement 4 times. Parallel runs: the PetaLinux build machine has Vivado 2022.2 too (sources in ~/dz-hwbuild, not its repo): `sh hw/remote_build.sh start|status|fetch|stop <dir> [<srctree>] [DZ_...=]` (2026-11-02). Build speed (2026-11-02): IP cache `~/dz-ipcache` (DZ_IP_CACHE, "off"), launch_runs -jobs = cores − 4 (DZ_JOBS): a build that changes one IP reaches placement in ~5 min. At 100 % slices the placer directive decides: run 2-3 at once (ExtraTimingOpt and AltSpreadLogic_high placed smix4 and gpclkt, ExtraPostPlacementOpt did not). ⚠️ In -filter patterns `[*]` is a character class, not a literal bracket: a constraint on `gen_chan[*].x_reg[*]` matches nothing (CRITICAL WARNING 18-540, check the log).

**Three bench boards (Nov 4 2026, all `_dsp` in BOOT.BIN, HEAD software in
/home/ebaz/bin):** debaz-67b806 = 10.42.0.210 (main bench, HDMI1 -> the only
monitor), debaz-00e1da = 10.42.0.104, debaz-c153e5 = 10.42.0.33 (both: image
debazaros-20261102 burnt Nov 4, BOOT.BIN md5 26dd6362, no media partition).
.104 and .33 have PL_KEY0-5 + GND wired 0-0 .. 5-5 (no fan / 12 V; one of
them lacks the PL_KEY4/5 pull-ups); I/O test results in sw/README.md "User
I/O lines". HDMI ring: .33 HDMI0 -> .210 HDMI2, .104 HDMI0 -> .33 HDMI2 (25"
active cable, unpowered), .210 HDMI0 -> .104 HDMI2. Laptop = DHCP for all
(enp0s31f6, e1000e: the link dropped once and came back at 10 Mb half,
then 1 Gb). ⚠️ After a devmem SLCR write, never lock the SLCR again (Linux
keeps it unlocked; locked = every kernel clock gate write is lost).
Image `debazaros-20261105-speed.wic.xz` (Nov 5; laptop build/images/, build
machine ~/dz-sandbox/): -O2 kernel + tracing, OpenSSH, perf/iperf3/tcpdump/
trace-cmd, hardware groups for ebaz (PetaLinux/README.md). ON A CARD since
Nov 18: debaz-7130d5 = 10.42.0.236 (checked: OpenSSH, no Dropbear, groups +
udev rules, -O2, perf; HEAD software in /home/ebaz/bin). ⚠️ OpenSSH logins are
logind sessions and systemd 249 defaults to KillUserProcesses=yes: a program
started by hand over ssh (setsid too: debazd restart, dzstart.sh,
plreload.sh, dzweb) was stopped at the logout. Fix: /etc/systemd/logind.conf.d/
debaz.conf KillUserProcesses=no (sw/tools/image/debaz-logind.conf, recipe
debaz-sw; set by hand on .236 - cards burnt from the Nov 5 image lack it).
NEWEST image (Dec 3): `debazaros-20261203-mixer.wic.xz` (sha256
090224e7dbe2b7fb…, build machine ~/dz-sandbox/build-20261203.sh, laptop
build/images/) = the -20261202-ro image + commit ea603164 (synth on demand
/synth/start|stop, web Mixer card + /mix/levels meters, mix relay reply-path
match + 2 s backoff when dzaudio hangs, /cue/drop, cue audio marks); checked
in rootfs.ext4, NOT yet booted from a card.
Before: Dec 2 `debazaros-20261202-ro.wic.xz` (sha256
294e1868888af813…, build machine ~/dz-sandbox/build-20261202.sh, laptop
build/images/) = the Nov 30 -ro image + /boot READ-ONLY too (debaz-firstboot
step 4 sets ro on / and /boot; dzroot.sh acts on both; debaz-mac.sh -w
remounts / and /boot for its writes), firstboot unit After=data.mount
media-debaz.mount, debazd LFO literal-address fast path (10k msg/s), make
install remounts first; checked in rootfs.ext4, NOT yet booted from a card
(the same changes run on .27 = debaz-14ba89 by hand, tested there).
Before: Nov 30 `debazaros-20261130-ro.wic.xz` (sha256
e36edf754e9530c9…, build machine ~/dz-sandbox/build-20261130.sh, laptop
build/images/) = commit 07fa2a50 + the working tree of Nov 30 (uncommitted):
READ-ONLY ROOT from the second boot (debaz-firstboot step 4: fstab `ro` on / (and
/boot since Dec 2, NOT in this image: next image; .27 has it by hand)
when /data is mounted, machine-id + ssh host keys first; sw/tools/dzroot.sh
status|rw|ro|boot-rw|boot-ro; make install / pkgpush / pushfonts remount rw;
sw/README.md "Read-only root") + DDS register info; checked in rootfs.ext4,
NOT yet booted from a card. The build machine's clone is at 07fa2a50 (bundle
ff-merge, Nov 30). Before: Nov 23, 13:00 `debazaros-20261123-sigils.wic.xz` (sha256
2ab16bdd3483de21…, build machine ~/dz-sandbox/build-20261123b.sh) = the
-lfo image below + recipe debaz-sigils (73 sprites in /usr/share/debaz/img)
+ example show passthrough (/usr/share/debaz/shows) + debaz-firstboot
copying both once into /media/debaz/img and /data/shows; checked in
rootfs.ext4, NOT yet booted from a card. Before: Nov 23 `debazaros-20261123-lfo.wic.xz` (build machine
~/dz-sandbox/build-20261123.sh, laptop build/images/; sha256 46fbf5fe0085c531…;
same kernel / BOOT.BIN / XSA _dsp, no XSA import) = the laptop WORKING TREE
of Nov 23 (uncommitted): LFO step sequencer + sync/align/fast, /run/debaz/status,
dzaudio stream inputs + /mix in state, edge-run fixes, web fonts / LFO editor;
checked in rootfs.ext4, NOT yet booted from a card.
Before: Nov 21 `debazaros-20261121-dzaudio.wic.xz` (build machine
~/dz-sandbox/, laptop build/images/; sha256 a08c4315a9f311d4…; = the
`-fonts` image of the same evening (5faa93fc…) + dzaudio; same kernel
and BOOT.BIN 26dd6362) = main + the cached-slot software, dzmem v2 in the
image and autoloaded, recipe debaz-fonts (pushfonts -o tarball, git-ignored,
in recipes-graphics/debaz-fonts/files/), the 14 Lua examples
(/usr/share/debaz/scripts, seeded into an empty /media/debaz/scripts at
first boot), dzstart.conf SYNTH= (fluidsynth after debazd), the tap
asound.conf; contents checked in rootfs.ext4, NOT yet booted from a card.
Previous: Nov 19 `debazaros-20261119-data.wic.xz` (build machine
~/dz-sandbox/, laptop build/images/; sha256 3881f6e2f1573c21…) = the Nov 18
modes image + the systemd units / resume / memory / cut-gate / show-bundle
software of Nov 19 + /data config + text rules (same kernel); contents
checked in rootfs.ext4, NOT yet booted from a card. (Replaces
`debazaros-20261119-services.wic.xz` of the same night.) (Nov 18 `debazaros-20261118-modes.wic.xz` = Nov 5 +
logind drop-in + perf sysctl + 12 video modes, also never booted.)
Video modes (Nov 18): debazd /video/modes = hdmi2 -r = all 12 hdmi2 modes
(+ 1280x1024, 1280x720x45Hz, 1280x720x25Hz, before only in the hdmi2 menu).
.33 runs ITS kernel + modules by hand (both sets kept: /boot/uImage.os-20261105
and /lib/modules/5.15.36-xilinx-v2022.2.os-20261105 = -Os, *.O2-20261105 = -O2;
rootfs still Dropbear). A/B results: PetaLinux/README.md (2026-11-05).
Never swap only uImage: the tracing options change struct module, and the
loader checks only the version string (old modules could corrupt memory).
.137 = debaz-88d0e3 (Nov 21): a card burnt from the Nov 18 image (same
kernel, BOOT.BIN 26dd6362 and dtb as .236), brought to .236's state by
hand on Nov 21: software from main + the uncommitted cached-slots work
in /home/ebaz/bin + www (wins over /usr/bin), dzmem v2 autoloaded,
fonts (785, pushfonts), fluidsynth + soundfonts (pkgpush), .236's 14
example Lua scripts. BOTH .236 and .137 (Nov 21): /usr/bin/dzstart.sh,
plreload.sh, dzrun.sh, dzsetup.sh = repo versions and the units in
/etc/systemd/system, so boot now runs debazd / debaz-video / dzweb AS
UNITS (Restart, watchdog, resume; logs: journalctl -u debazd).
Nov 21 (both): dzaudio (sw/dzaudio: fluidsynth + routing matrix, OSC UDP
9002, default HDMI 0 + 1 = 4 ch; sw/README.md "dzaudio") in /home/ebaz/bin;
dzsynth.sh starts it (running on .137, stopped on .236). It owns both
HDMI audio outputs; since Nov 22 movie audio and /audio/play go INTO it as
stream inputs (FIFOs /tmp/dzin.<n>, lib/dz_ain.h, /mix/stream), so movie
sound + synth play together (before: no movie audio while it ran).
Nov 22: debazd forwards /mix/* to dzaudio and keeps /mix/routes, /mix/gain,
/mix/pair/<p>/gain in its state while dzaudio runs (debazd/mix.c): cues
record the mixer. A new tracked feature = a *_state() emitter in the
state dump (state.c) + a rank in rank_of if order matters.
/usr/bin/dzstart.sh with SYNTH= (repo), /usr/bin/dzsynth.sh
(sudo dzsynth.sh works), /etc/debaz/dzstart.conf = repo; no
/data/debaz/dzstart.conf yet (SYNTH off at boot). .137 /etc/asound.conf =
repo (taps; image file kept as asound.conf.image). Before,
the image's old /usr/bin/dzstart.sh ignored the units (setsid start).
.236 bench rig (Nov 21): powered from the laptop's USB-C port 0, console
ttyPS0 = CH340 /dev/ttyUSB0 on the same connector. `sw/tools/boardpower.sh
reboot [-S|-H]` = ssh -> serial login (ebaz, no password) -> power cycle;
`log start` = timestamped serial log ~/debaz-serial/10.42.0.236.log. Power
cycle = root helper /usr/local/sbin/dz-usbpower (sudoers NOPASSWD), UCSI
CONNECTOR_RESET hard (xhci port power off does NOT cut USB-C VBUS); the
connector is found at run time from the adapter id 1a86:7523. tainted 4096
(out-of-tree module) is normal at boot.
Fleet page `www/fleet.html` (Nov 4): the browser connects to each unit's
dzweb itself (no hub relay); dzweb `/units` works again (replies are bundles).

## Folder map (after the cleanup of Oct 25 2026)

| Path | Notes |
|---|---|
| `hw/` | Gateware as Tcl: `hw/bd/<variant>.tcl` (BD source of truth), `hw/rtl/` (module-ref RTL: hdmi_tx, dz_osc, dz_regs, pl_io, fsync_gen, dividers), `hw/xdc/ebaz4205.xdc`, `build.tcl`, `export_bd.tcl`, `repackage_ip.tcl`, `hw_map.tcl`, `patches/` (dvi2rgb vs Digilent f4613ff). See `hw/README.md` |
| `ip_repo/if/`, `ip_repo/mixer_1_0/` | Digilent TMDS interface def (vendored); custom mixer IP, vlnv `user.org:user:mixer:2.0` (folder name says 1_0) |
| `IP_dvi2rgb/`, `IP_rgb2dvi/`, `IP_axi_dynclk/` | Digilent IP repos used by the build (dvi2rgb = local fork, see `hw/patches/`) |
| `artifacts/` | Bitstreams/XSA in use + README (one row per build, always current): BOOT fallback 20250916, legacy dev 20261019_dvi2ms, first Tcl build 20261025, and the dev bitstream in use = `ebaz4205_2out1in_20261029_osc_epo` (= _osc with closed timing). Read that README for the build chain and which build a board runs |
| `sw/` | All userspace code: debazd, dzctl, dzweb (web app), libdz, hdmi2, fbfeed. Plain make. See `sw/README.md` |
| `PetaLinux/` | PetaLinux 2022.2 project-spec + `dtb/`. The project itself is built on the build machine (see below) |
| `pcb/` | 3xHDMI adapter PCB (KiCad); `pcb/3xHDMI/datasheets/` = connector datasheets (untracked, LCSC part numbers as file names) |
| `debazarosit.sh`, `debazit.service` | Old boot runtime: systemd oneshot (disabled on the bench board) → shell script in `/home/ebaz/` |
| `FLEET.md`, `ROADMAP.md` | Fleet/time-sync/transport design; work plan |
| `debazaros-v2.drawio` | Signal-flow diagram of the live design (Oct 30 2026, untracked): summed / modulated / pass-through channel, matrix modulator, colour key, pixel delay, `dz_osc2` detail |

REMOVED Oct 25 2026 (all still in branch `legacy-vivado-project`, commit f2f0b80c; untracked
files of those folders + SD images moved to `~/Documents/github/DEBAZAROS-archive-20261025/`):
`Vivado/` (legacy GUI project), `Vitis/`, `sw/oscreg`, SDR remnants (`ad9851*`, `AD9851_test`,
`CIC_FIR*`, `axi_gen_test`, `jt9-flask`, `qt5`, `fritzing`, `docs`, `matlab`, `xapp888`),
`ip_repo/{ad9851gfsk*,myip_1_0,edit_myip_v1_0.*}`, old root `.xsa/.bit/.bin/.bsp/.img`.
**Paths under `Vivado/...` elsewhere in this file (reports, ipshared copies, impl_2) refer to
that legacy project**: check them out from the branch when needed.

External (not in repo):
- **Vitis workspace:** `/home/aescape/workspace/jerkspace/` — where hdmi2 was edited and
  built until Oct 2026. Its `hdmi2/src` was copied into the repo and is now `sw/hdmi2/src`
  (the board's boot `/home/ebaz/hdmi2.elf` is still the jerkspace build). Others
  (`nuMixer*`, `hdmi22`, `debazaros`, `*_bare`) are experiments.
- **PetaLinux build machine:** `ssh -o IdentitiesOnly=yes -i ~/.ssh/id_ed25519 aescape@192.168.1.239`
  (Ubuntu 22.04; the project is that machine's repo clone `~/Documents/projects/DEBAZAROS/PetaLinux`;
  build/ and images/ live only there).

## PetaLinux (state 2026-11-01; procedure in `PetaLinux/README.md`)

- Builds pass on the build machine with the Tcl XSA (FSBL: FCLK3 = 200 MHz), the
  single dtsi (no PL nodes, NAND on, 96 MB), and a 200 MB rootfs (ffmpeg, LuaJIT,
  libjpeg-turbo, pixman, exFAT, mtd-utils; no package manager, no Qt/SDR load).
  Test card Oct 26 PASS; the bench board debaz-7130d5 runs the **Oct 28 image**
  (XSA `_pwm` = BOOT.BIN bitstream, debaz-firstboot, debaz-audio) + `make install`.
- **Images (2026-11-02, build machine ~/dz-sandbox/):** `debazaros-20261102-dsp.wic.xz`
  = ON THE CARD of the new bench board **debaz-67b806 (10.42.0.210)**: first boot
  passed (MAC, hostname, partitions, ethernet on `_dsp`, debaz.service); its
  software was then updated by hand to commit 1e70b83e. Newest:
  `debazaros-20261102-1e70b83e.wic.xz` (= main 1e70b83e, BOOT.BIN `_dsp`, NOT
  yet on a card). sandbox-build.sh takes ~1 h when the XSA import cleans the
  sstate (6 min otherwise). Hardware test backlog: ROADMAP.md, first section.
- **Recipe `debaz-sw` (2026-11-01, sandbox build on the build machine, NOT yet
  on a card):** builds `sw/` in Yocto (`make image-install`), `/usr/bin`,
  `/usr/share/debaz/www`, `/etc/debaz/dzstart.conf`, `debaz.service` (runs
  dzstart.sh at boot), bitstreams `_sdly` + `_osc_epo` in /lib/firmware, fonts.
  With it the XSA is `_sdly` (ps7_init.c identical to `_pwm`: only the BOOT.BIN
  bitstream changes) -> no PL load at boot. Dev copy in /home/ebaz/{bin,www}
  wins (`sw/lib/dz_path.h`). Sandbox = `~/dz-sandbox/` on the build machine
  (copy of the project + working tree; this project's sstate as a mirror).
- ⚠️ The build machine's clone (`~/Documents/projects/DEBAZAROS`) is at
  c1372066 with uncommitted edits from the Oct 28 builds — ALL are older
  versions of files in commit 725f9751 or identical to HEAD (checked
  2026-11-01; only sw/README.md differs, older too). Stash or reset them
  before the next ff-merge of a bundle (the merge refuses otherwise).
- After EVERY XSA import: `petalinux-build -c fsbl-firmware -x cleansstate` and the
  same for `device-tree` (stale xsct workspace -> "Failed to generate bsp").
- `silentconfig` rewrites `configs/*`: copy the rewritten files back into the repo
  and commit, or the next pull on the build machine is refused.
- LuaJIT recipe needed `meta-user/recipes-devtools/luajit/*.bbappend` (dead
  luajit.org tarball + broken `CCOPT:x86=` make word).
- Workflow used: edit here, commit locally, `git bundle` -> build machine ff-merge
  (same hashes, no push). Cache backup: build machine `~/petalinux-2022.2-cache/`.

## Hardware / gateware architecture (BD `ebaz4205`)

Three hierarchies: `PS`, `HDMI_0`, `HDMI_1`. Both HDMI channels share one pixel clock.

### Clocking
- FCLK0 = 100 MHz: all AXI-Lite, DDS compilers, axi_dynclk REF_CLK
- FCLK1 = 64 MHz → `clk_wiz_128M` (PLL ×14/7 = 128 MHz) → DivideBy2N chains (50/25 MHz legacy)
- FCLK2 ≈ 145.45 MHz (named "140M"): VDMA memory-side + AXIS stream clock for both channels
- FCLK3 = 200 MHz (changed from 25 MHz, Aug 2026): dvi2rgb IDELAYCTRL RefClk (HDMI_2 input)

**⚠️ FSBL-vs-bitstream clock trap (cost a full debug day, Aug 2026):** FCLK
frequencies are programmed by the FSBL at boot from the PS7 init of the XSA it
was built from — a bitstream-only fpga_manager reload NEVER updates them. After
changing any PCW_FPGAx frequency in the BD, either rebuild BOOT.BIN from the new
XSA or poke the SLCR at runtime (unlock 0xF8000008=0xDF0D, then FPGAx_CLK_CTRL
at 0xF8000170/180/190/1A0; IOPLL=1600 MHz, value fields DIV0[13:8] DIV1[25:20]).
The PetaLinux images since Oct 26 set FCLK3 = 200 MHz in the FSBL; only old
cards (Jan 2025 image) need the poke FPGA3=0x00100800 (debazarosit.sh did it).
Symptom of the trap: dvi2rgb aLocked stuck low
(IDELAYCTRL never ready on a 25 MHz "200 MHz" RefClk) with everything else
checking out perfectly.

**Boot/flash workflow (deliberate):** BOOT.BIN carries the OLD stable
bitstream so every boot brings up ethernet (the PHY 25 MHz clock comes from
the PL); the dev bitstream is then JTAG-flashed on top. Consequences: a reboot
loses the dev PL (reflash needed, and the ethernet often needs a cable replug
to renegotiate); do NOT run debazarosit.sh after a JTAG flash — its first line
would reload the old bitstream from /lib/firmware over the dev design. The
FCLK3 SLCR poke must be redone after every reboot.
**fpga_manager reload (new image, 2026-10-26):** works and the ethernet link
stayed up: `sw/tools/plreload.sh` (stops hdmi2 + debazd, loads, restarts them,
re-applies the boot mixer setup). Soft-reset capture first.
- `axi_dynclk_0` (0x43C4_0000) generates **shared** `PXL_CLK_O` (PixelClk) + `PXL_CLK_5X_O`
  (SerialClk) for both rgb2dvi instances; its `LOCKED_O` is the aRst_n for both output stages.
  Both displays therefore always run the same resolution; last `DisplayStart()` wins.

**Global pixel clock: branch `global-pclk`, merged into signed-mixer Nov 2 2026 (from main,
WORKS on the board Nov 2 2026, ROADMAP §17 task 20):** MMCM CLKOUT1 (5 x CLKOUT0's
divide) on a BUFG = PXL_CLK_O for all fabric logic; BUFIO + BUFR only for the
OSERDES (PXL_CLK_DIV_O) behind hdmi_tx_cdc.v (the BUFR phase is one of 5); DRP
table + CLK_O1 register +0x24; hdmi2 dynclk.c writes it (both branches). ⚠️ An
hdmi2 that does not write CLK_O1 breaks every mode with another serial divider.
Pixel WNS −8.1 -> −2.8 ns (only the colour matrix left). The
text below describes the regional design it replaces (ROADMAP §17).
**⚠️ Regional pixel-clock architecture (root cause of "fabric full" + 35 MHz ceiling):**
the deployed axi_dynclk (stock Digilent, `Vivado.gen/.../ipshared/9097/src/axi_dynclk.vhd`)
puts the MMCM 5× clock on a **BUFIO** (SerialClk) and derives PixelClk via **BUFR ÷5** —
both *regional* buffers. Routed report (`impl_2/ebaz4205_wrapper_clock_utilization_routed.rpt`):
pixel clock g1 = BUFR_X0Y5, and **all 5,942 pixel-domain loads are locked into clock region
X1Y1** (one of four regions). The whole effects path (mixer, colorGain, v_tc video side,
vid_out video side, rgb2dvi fabric) must place in ¼ of the die → congestion, the >35 MHz
feedback ceiling, and why global-buffer experiments failed: OSERDES in rgb2dvi needs
CLK/CLKDIV on a *skew-matched pair* (BUFIO+BUFR same region, or BUFG+BUFG); mixing
BUFG pixel + BUFIO serial has undefined skew → garbage TMDS that mimics CDC failure.
The repo-local `IP_axi_dynclk/` IS the IP the BD uses (its `src/axi_dynclk.vhd` is
byte-identical to the live `ipshared/2a7c` copy, verified Oct 25 2026): BUFIO 5× +
BUFR ÷5, plus a `kAddBUFMR` generic (default false) left from these experiments.
(`Vivado/IP_axi_dynclk/` is only an IP-packager project, not used by any build.)
Proper global fix = MMCM emits both 1× and 5× (two CLKOUTs, inherently phase-aligned)
each through BUFG; requires extending the DRP ROM in `mmcme2_drp.v` (currently programs
CLKOUT0/FB/DIV only) + matching updates in hdmi2.elf `dynclk.c`. CLKOUT1 divider is
integer-only — pick serial on fractional CLKOUT0, pixel on CLKOUT1 = 5× that divide.

### Video pipeline (per channel)
```
DDR (HP0 for HDMI_0 / HP2 for HDMI_1)
  → axi_vdma (MM2S only, 3 fstores, 32-bit stream)
  → axis_subset_converter (32→24 bit, TDATA_REMAP: tdata[23:16],tdata[7:0],tdata[15:8])
  → v_axi4s_vid_out (+ v_tc timing gen, enable_detection=false)
  → [effects stage, differs per channel — below]
  → hdmi_tx (hw/rtl/hdmi_tx, since Oct 26/27; was rgb2dvi kGenerateSerialClk=false;
    clocks from axi_dynclk; DE/sync delay ctrl[14:12] since build sdly)
  → TMDS out
```

**HDMI_0 effects** (`mixerMatrix` + `colorGainMain`):
- `mixer_0` (custom IP, IN_WIDTH=16, OUT_WIDTH=24) computes **nine per-pixel gain
  signals** g_rr…g_bb that drive a 3×3 color matrix (`colorGainMatrix`, 9× xbip_multadd)
  applied to the channel's own video.
- **Pixel bus lane order is RBG** (verified in BD, Oct 2026): `[23:16]` = R,
  `[15:8]` = B, `[7:0]` = G (TDATA_REMAP {R,B,G} + Digilent rgb2dvi "RBG packing").
  Every per-colour gain byte multiplies the pixel byte in the same lane, so gain
  words are R[23:16], B[15:8], G[7:0] — NOT RGB. (sw/lib/dz_fields hides this.)
- Mixer inputs: din0/1/2 = slices [23:16]/[15:8]/[7:0] = **R / B / G** of **HDMI_1's
  output pixel** (stream A); din5/6/7 = same slices of the BRAM-delayed copy (stream B,
  `blk_mem_gen_0` line delay, read offset = 0x4121_0000 ch2 [29:16], delay = 16384 −
  value px); din3 = HDMI_0 DDS sine ÷ den (0x4121_0000 ch1 [31:24]) + offset (ch2
  [15:0]); din4 = DDS phase ÷ den (0x4120_0008 [31:24]) (sawtooth).
- Then `colorGainMain`: static per-channel 8×8-bit gain multiply; gains packed one
  byte per lane (R/B/G as above) in 0x4121_0000 ch1 [23:0].

**HDMI_1 effects** (video feedback):
- `colorGainFeedback1` (traced Oct 2026): gains 0x4126_0000 ch1 [23:0] × HDMI_1's own
  VDMA video, gains 0x4126_0000 ch2 [23:0] × **HDMI_0's output pixel** (feedback) →
  summed (c_addsub_1). There is no separate HDMI_1 colorGainMain any more.
- Two oscillator layers: `colorGainOscSin` (gains 0x4123_0000 ch1 [23:0]; sine ÷ den
  ch1 [31:24] + offset ch2 [15:0]) and `colorGainOscPhase` (gains 0x4120_0008 [23:0];
  saw ÷ den 0x4126_0000 ch1 [31:24] + offset 0x4123_0000 ch2 [31:16]). Full field
  table with OSC names: `sw/lib/dz_fields.c` (`debazd -l`).
- outputs summed (c_addsub_2) → rgb2dvi

**DDS divider layer (Aug 2026):** every DDS output (sine and phase, both
channels) now passes through a `div16_8_recip` module-ref before its adder/
gain stage — unsigned 16÷8 via a ceil(2^24/den) ROM-reciprocal multiply
(1 DSP + 1 BRAM, bit-exact, 3-cycle latency, den=0 → 0xFFFF). Denominators
come from GPIO fields (see address map; all default to 1 = passthrough), so
integer attenuation composes with the multiplication-based gains.
HDMI_1 also gained a second osc gain stage (colorGainOscSin + colorGainOscPhase,
c_addsub_3/4). **Since build `osc` (Oct 29 2026) the two DDS compilers +
dds_axi_interface_0/1 are replaced by `dz_osc2_0`** (`hw/rtl/dz_osc/dz_osc2.v`
+ `dz_osc_ch.v` + `dz_sine_rom.v`, FCLK0, top level; ROADMAP.md section 14;
testbench `sh hw/sim/run_dz_osc_tb.sh`): both channels on one AXI port,
sequencer, raster sync, shapes, own sine, AWG. wave<n> -> HDMI_<n>/osc_wave
-> div16_8_recip_0/num (the old sine leg), phase<n> (= phase[31:16]) ->
HDMI_<n>/osc_phase -> div16_8_recip_1/num (the old xlslice_4 leg),
phase0_full -> hdmi_audio_regs dds_phase; the dividers' ce = an xlconstant 1
(was the compiler TVALID); raster in = HDMI_0/vsync_out, hsync_out,
active_video_out (RISING edges: with negative-polarity VTC modes that is
the end of the sync pulse); ext_trig = 0 for now. BD edit:
`hw/bd_edits/2026-10-29_dz_osc2.tcl`. The wrap/fold math after it is
unchanged (intentional). Bench-tested on the board: old fields, square,
bars (phase reset at hsync), checkerboard (sequencer) on HDMI_1. ⚠️ The MSB
invert (CTRL[19]) is for the sine only: the other shapes are unsigned, and
the flip makes a square almost invisible (0x8000 / 0x7FFF).

The two channels cross-feed each other's final pixel output → the video-feedback
architecture. **Known limitation (git log 2025-09-11): feedback loop only stable below
720p@30 Hz / ~35 MHz pixel clock.** This is the main gateware stability issue to fix.

### HDMI_2 capture path (third port as INPUT — **WORKING end-to-end Aug 2026**)

Live 720p60 video from an external HDMI source captures to DDR and routes to
either display, toggled live via hdmi2.elf -m key 'a' (off → disp1 → disp0 →
off). Verified stable with live video. Getting here required three stacked
fixes: the FSBL clock trap (above), the VDMA driver channel-base fix, and the
VDMA address-latch recommit (both below).

```
TMDS in (N20/P20 clk; N17/P18, M19/M20, M17/M18 data — pins split across
banks 34+35, so dvi2rgb is patched for BUFG+BUFG clocking)
  → dvi2rgb 2.0 (local IP_dvi2rgb fork: MMCM CLKOUT1 1x + BUFG replaces BUFR;
    kClkRange=2, kAddBUFG=false; EDID ROM "DGL 720P CEA" served over DDC_2 —
    edited Aug 2026: advertises 720p60 native + 1080p30 [VIC 34 + DTDs at
    74.25 MHz], 1080p60 REMOVED [silicon can't deserialize 1.485 Gbps];
    verified live on the wire. 1080p30 capture also needs CAPTURE_W/H
    1920x1080 in hdmi2.elf)
  → v_vid_in_axi4s (async FIFO CDC, depth 8192 ≈ 6 lines of 720p;
    vid_io_in_ce = pLocked)
  → axis_subset_converter 24→32 (TDATA_REMAP 8'b11111111,tdata[23:16],
    tdata[7:0],tdata[15:8] — inverse of display-side swap, alpha 0xff)
  → axi_vdma S2MM (0x4302_0000, 3 fstores all pointed at slot 4 for now)
  → HP1 → DDR slot 4 (0x09FA_4000)
```

**⚠️ VDMA frame-address latch gotcha (cost most of a debug day, Aug 2026):**
writing a VDMA START_ADDRESS register reads back correctly but the scanout
KEEPS FETCHING the previously committed address until VSIZE is rewritten
(VSIZE write = the arm/commit point). Applies to every VDMA channel in the
design. Symptom: "parked the display on the capture slot, still shows stale
memory noise" while devmem readback of the address register looks perfect.
Correct sequence after changing FrameStoreStartAddr on a RUNNING channel:
XAxiVdma_DmaSetBufferAddr then XAxiVdma_DmaStart (on a running channel this
skips the RS write and just rewrites VSIZE = recommit). By devmem: write the
address reg, then write VSIZE (MM2S 0x50 / S2MM 0xA0). Park-pointer-only
changes between already-committed frames need no recommit.

**Capture wedge: how to avoid it (user decision Nov 2 2026; the gateware fix,
branch capture-reset, is paused: it did not place).** Seen twice on Nov 2:
the capture VDMA, its interconnect and converter are reset by the OUTPUT
dynclk LOCKED (HDMI_2/aRst_n), and an input that glitches while streaming
can leave a half burst. In use: (1) do not switch the output mode
(`/video/mode`, hdmi2 -r) while the capture streams a live input; (2) keep
the laptop source from blanking during sessions that use it (GNOME switches
its HDMI output off when idle: `gnome-session-inhibit --inhibit idle sleep
N`; wake: gdbus org.gnome.Mutter.DisplayConfig PowerSaveMode <0>); (3) never
pulse `/capture/replug` while frames arrive; (4) plreload refuses to load
over a wedged capture: reboot (a PS reset clears the HP1 AFI; a reboot over
ssh is enough, the user allows it to clear a wedge).
**⚠️ NEVER halt an S2MM channel mid-frame (DMACR.RS=0 while streaming) — and
NEVER JTAG-reflash the PL while capture is running (same wedge, confirmed by
a second incident Aug 2026: reflash over live capture → stuck soft reset →
capture dead until power cycle; stop capture with a soft reset BEFORE
flashing):** the
datamover abandons an in-flight burst inside the HP-port AFI write FIFO (in
the PS). After that: DMASR.Halted never asserts, soft reset (DMACR bit2)
sticks forever, and NO PL-side reset recovers it (FPGA_RST_CTRL, dynclk
relock pulse, full driver re-init — all tried, all useless). Only a PS reset
(reboot/power cycle) clears the AFI. This is the probable anatomy of the
mysterious full-board hangs. To stop capture safely, use soft reset while the
stream is healthy (reset completes when beats can flush), or gate at a frame
boundary. Symptom chain if it happens anyway: armed channel + locked input +
zero DMASR activity + stuck reset bit.

Display of the capture = repoint a display VDMA frame index at slot 4 and park
(hdmi2.elf menu key 'a' cycles off / disp1 / disp0). HPD_2 = PL pin R18 driven
by an xlconstant (high) into Q9 on the adapter PCB — software HPD control is a
gateware-only change; 49.9Ω pull-up terminations on all TMDS lines.
**User I/O (PCB v2):** 6 GPIO lines with active-low buttons (PCB labels
PL_KEY0-5), also on header P1 (pins 1-6, +3V3, GND). PL_KEY[3:0] =
U19/V20/T19/U20 (J7/DATA3). The other two GPIO lines = J9/DATA1 pins 19/17 =
FPGA K17/E19. They are GPIO, not audio: the BD/XDC ports are still named
`AUDIO_L/R` from an old PCB label. From the netlists (Oct 26): PL_KEY4 = K17
(SW6, MRCC clock-capable), PL_KEY5 = E19 (SW5); 10 kΩ pull-ups, no capacitors
(fit for MHz I2C/SPI/UART/I2S via EMIO). Pressed 2026-10-28 (event block, `_pwm`
bitstream): PL_KEY0-3 give events on lines 0-3 in order; the 5th/6th press gave
NOTHING on lines 4/5 (K17/E19) - SW5/SW6 fitted? mapping right? OPEN.
**Fan connectors as I/O (Oct 27 2026, build `fan`, NOT yet on hardware):**
BD ports J3P3_INPUT/J5P3_INPUT -> GPIO 0x4120_0000 ch1 [15]/[16] (raw, active
low; the GPIO change interrupt GIC 66 covers them), J3P4_OUTPUT/J5P4_OUTPUT
<- hdmi_audio_regs IO_OUT (0x43C6_0044) [9:8] opto on (= pin 4 low), [11:10]
pin 4 = VTC vsync pulse (frame sync to other units). Reset = optos off.
debazd `/fan/{3,5}/{in,out,vsync}`. **J3 hardware PWM (build `pwm`, Oct 27
2026, simulated only):** IO_OUT [13] selects it; 0x90 PWM_CTRL ([23:0] period
in 10 ns counts, [30] invert = active pin 4 high, [31] restart at each vsync
start), 0x94 PWM_DUTY (active counts, taken at the period start), 0x98 ID
"PWM1". J5 = level / vsync (+ software PWM). `sw/debazd/pwm.c`: `/fan/<n>/pwm
hz duty`, `/fan/<n>/duty`, `/fan/<n>/servo pos [min max]` use the hardware on
J3 (>= 6 Hz, if the ID reads) and an RT software thread otherwise
(`/fan/pwm/stats`; spins the last 100 us at <= 200 Hz). dz_field_write now holds one mutex (fields share registers; the PWM
thread writes IO_OUT).
**Function select (Oct 27 2026, branch hdmi-audio, simulated — NOT yet on
hardware):** `hw/rtl/pl_io/` (module ref `pl_io_0`, IOBUFs; the BD ports
PL_KEY/AUDIO_L/AUDIO_R are now inout, names unchanged) gives each line one of:
in (reset default = as before), out, PS I2C0 SCL/SDA (open drain), PS SPI0
SCLK/COSI/CISO/CS0/CS1, PS UART0 TXD/RXD, PL I2S master BCLK/LRCLK/DOUT/DIN
(16 in 32, 48 kHz, NCO on FCLK0 steered by the TX FIFO level; DOUT = HDMI_2
audio, DIN can replace the loop as HDMI_1 audio). PS7: I2C0/SPI0/UART0 on
EMIO (XSA change; no FSBL change needed for EMIO routing). Registers
0x43C6_0040-54 (in hdmi_audio_regs, address bits 7). GPIO 0x4120_0000 ch1
[5:0] still reads the line levels. debazd: `/io/pin <n> <name>`, `/io/pins`,
fields `/io/func|out/<n>`, `/io/level`, `/i2s/...`. Linux (needs a PetaLinux
rebuild): i2c0, spi0 (spidev 0.0/0.1), uart0 = ttyPS1 nodes + kernel fragment
`user_2026-10-27-plio.cfg` + i2c-tools. Sim: `sh hw/sim/run_pl_io_tb.sh`.
Lines 0-3 = PL_KEY[3:0], 4 = AUDIO_L (K17), 5 = AUDIO_R (E19). Keep all 6 live in every variant —
see ROADMAP.md "User I/O". Fleet use (2-12+ units, network control first)
is in ROADMAP.md "Fleet".
**Other board I/O (traced EBAZ4205 schematic, Oct 26; details ROADMAP.md
"PS buttons and reset" + §11):** S2 = PS MIO 20 (S3, not fitted = MIO 32),
active HIGH with 10 kΩ pull-down — the PS7 internal pull-up fights it (TODO).
Reset button = U65 SGM706 ~MR pin 1 to GND (resets PS_POR_B + PHY). Fan
connectors J3/J5 = 12 V opto level shifters, NOT isolated (GND3 tied to GND
by L36): pin 4 out (U12 J3, V12 J5; inverted open collector), pin 3 in (V13
J3, V15 J5; active low), a few kHz max — triggers, relays, servo PWM,
contact inputs, a vsync pulse between units. MIDI/DMX/RS485 need UART0 on
PL_KEY + an add-on board. SD0 = MIO 40-45 (CD MIO 34); NAND W29N01HV on the
SMC (MIO 0, 2-14) = /dev/mtd0; no QSPI. Factory NAND dump: `original_flash/`.
Debug bits readable at 0x4120_0000 GPIO ch1 (see address map; verified in BD
Oct 2026). `sw/tools/capstat.sh [-w ms]` decodes them + capture DMASR + a
frame-content checksum. ⚠️ debazd clears the S2MM FrmCnt bit (W1C) every
poll: any second reader that also clears it (old capstat) shows "no frames"
while the capture runs, and steals debazd's frame events (it then re-arms
with a soft reset). capstat leaves DMASR alone while debazd holds
/tmp/debazd.lock and prints debazd's state as `frm(d)` (Oct 29 2026); else
use `dzctl /capture/status` (3rd value = frames). IntErr/SOFLate after an
arm are stale latches. Requires FCLK3 = 200 MHz
(see the FSBL clock trap above). hdmi2.elf CaptureInitialize prints per-step
diagnostics; stdout is unbuffered so prints survive crashes.

**Hot-plug delay/freeze — FIXED Oct 2026 (ROADMAP.md §1):** replug used to
take 17-45 s (looked frozen). Cause: dvi2rgb alignment sweep waits
`kBlankTimeoutMs` per IDELAY tap per bitslip (10×32×50 ms = 16 s per sweep;
a marginal source fails several sweeps). Fix: `IP_dvi2rgb/src/DVI_Constants.vhd`
kBlankTimeoutMs 50→2 (sweep ≈0.64 s), IP coreRevision 12. Verified: frames
resume within 250 ms of pLocked. Remaining (robustness only): capture resets
still hang off the OUTPUT dynclk LOCKED; `vid_io_in_reset` tied 0; pLocked =
MMCM lock only. Latched S2MM SOF/EOL errors are non-fatal (c_flush_on_fsync=1);
the ELMO presenter source latches them every frame (not exactly 1280×720).
Edit packaged-IP RTL in `IP_dvi2rgb/` (NOT IP_rgb2dvi, NOT ipshared copies),
then `hw/repackage_ip.tcl IP_dvi2rgb` + `hw/build.tcl` (the old
`tools/vivado/dvi2rgb_rebuild.tcl` needed the legacy project; removed).

**VDMA driver fork fix (Aug 2026):** the hacked XAxiVdma_ReadReg/WriteReg in
jerkspace hdmi2 used to DISCARD the channel base address, collapsing every
access onto MM2S offsets — invisible for the MM2S-only display VDMAs, fatal for
S2MM. Now they apply (BaseAddress − mm_IP base); the 0x50/0x54/0x58/0x5c
hardcoded offsets were reverted to stock relative macros. Do not reintroduce
absolute offsets in that driver.

### IRQ chain
`HDMI_0` concat (In0 v_tc, In1 VDMA, In2 GPIO, In3 capture S2MM, In4 PCM, In5
events) → `HDMI_1` concat (In0 tied 0, In1 HDMI_1 VDMA, In2 spare, In3 = HDMI_0's
6 bits) → PS IRQ_F2P[8:0]. IRQ_F2P[7:0] = GIC 61-68, [8] = GIC 84; DT number =
GIC − 32: VTC <0 32 4>, GPIO 34, HDMI_0 VDMA 33, HDMI_1 VDMA 30, capture 35, PCM
36, events 52. Table + generic-uio nodes: overlay `hw/dt/ebaz4205_2out1in.dtso`
(dtc: `~/Xilinx/Vitis/2022.2/bin/dtc -@`). Linux used none of them until then:
debazd polled. With the overlay, debazd's vsync thread sleeps on the VTC
interrupt (`dz_vsync_wait`, sets VTC IRQ_ENABLE = bit 13 only), else it polls.
**Events (build `ev`, Oct 27 2026, simulated only):** hdmi_audio_regs page 1
(0x43C6_1000, own 4K for a UIO node; ID "EVNT"; dz_map probes it, since older
bitstreams alias page 1 onto page 0): sources [0] J3 pin 3, [1] J5 pin 3, [7:2]
user I/O lines, [8] vsync; RISE/FALL enables, PEND (W1C), IRQ_EN, 100 MHz
EV_TIME, timestamps of the last J3 / J5 / line / vsync edge, HDMI_0 DDS phase
now and at the last vsync. Map in hdmi_audio_regs.v; debazd `/ev/...`,
`/dds/0/phase`, `/dds/0/phase_vs`. LED_RED (W14; WORKS, user 2026-11-20) = IO_OUT
[12], `/led/red`.

### Address map (PS view)
(verified against live BD, Aug 2026 — several old entries are GONE; poking a
removed address bus-errors with SIGBUS "external abort", which crashed hdmi2)

| Base | Block |
|---|---|
| 0x4120_0000-0x4127_FFFF | **dz_regs_0** (Oct 29 2026, build regs3, `hw/rtl/dz_regs/dz_regs.v`; ps7_axi_periph M00): ONE block in place of the four AXI GPIOs below, which keep their addresses, register offsets (ch1 +0, ch2 +8, TRI +4/+C, bank 0 GIER 0x11C / ISR 0x120 toggle-on-write / IER 0x128) and reset values as banks 0/1/3/6 (bank = addr[18:16]). New: byte and halfword writes (WSTRB; the word address is decoded, so a byte store to +1..+3 works); free banks 0x4122/4/5/7 read 0 (no bus error); reads take one more FCLK0 clock. ROADMAP.md section 14 |
| 0x4120_0000 | bank 0 (was axi_gpio_hdmi_in_phase0_div_gPhase1, renamed Aug 2026): ch1 @+0 INPUT = {[9:8] HPD[1:0], [10] pLocked, [11] aLocked, [12] vid_in overflow, [13] underflow, [14] fid; [5:0] user I/O lines, [15]/[16] fan pin 3 J3/J5; 2-FF synchronized, false path to in_s1 in the XDC}; ch2 @+8 OUTPUT (default 0x0100_0000) = {[31:24] HDMI_0 DDS-phase divider den, [23:0] HDMI_1 gPhase} |
| 0x4121_0000 | bank 1 (was HDMI_0 axi_gpio_mainG_shift_memdelay; ch1 reset 0xFFFF_FFFF) (ch1 also feeds HDMI_0 DDS-sine divider den via slice) |
| 0x4123_0000 | bank 3 (was HDMI_1 axi_gpio_divOsc_gosc_shiftPhaseOsc) (dual all-out, ch1 default 0x0101_0101; osc dividers + gains + shifts) |
| 0x4126_0000 | bank 6 (was HDMI_1 axi_gpio_divPhase_gmain_shiftPhase_gfeedback) (ch1 default 0x01FF_FFFF, ch2 default 0x0080_8080) |
| 0x4300_0000 | HDMI_0 VDMA (MM2S) |
| 0x4301_0000 | HDMI_1 VDMA (MM2S) |
| 0x4302_0000 | HDMI_2 capture VDMA (S2MM only, 3 fstores; S2MM regs at +0x30/+0xA0..AC) |
| 0x43C2_0000 | v_tc (shared, lives in HDMI_0) |
| 0x43C4_0000 | axi_dynclk |
| 0x43C5_0000 | HDMI_0 mixer_0 (the "nuMixer") |
| 0x43D0_0000-0x43D0_7FFF | **dz_osc2_0** (build osc, Oct 29 2026; ps7_axi_periph M07 of 9): channel 0 (HDMI_0 DDS) at +0x0000, channel 1 (HDMI_1 DDS) at **+0x4000** (was dds_axi_interface_1 at 0x44D0_0000, GONE). Per channel +0 PINC (bit 31 valid, as before), +4 STATUS, +8 CTRL, ... +0x28 ID "DOSC"; map in `hw/rtl/dz_osc/dz_osc_ch.v`. Before build osc: dds_axi_interface_0 at 0x43D0_0000 (4K) + _1 at 0x44D0_0000 |
| 0x43C6_0000 | hdmi_audio_regs_0 (Oct 26 2026, branch hdmi-audio; ps7_axi_periph M12, NUM_MI 12→13; since regs3 M09 of 10): HDMI audio TX ctrl / RX status, ID 0x3C = "HAUD". Not in bitstreams before it: dz_map probes the ID under a SIGBUS guard |

REMOVED (do not touch): 0x44D0_0000 (since build osc: DDS 1 is 0x43D0_4000), 0x4122_0000, 0x4124_0000 (old LED GPIO — LED is
xlconstant-driven now; inside dz_regs since regs3 they read 0), 0x43C3_0000 (HDMI_1 VTC), 0x43D1_0000, 0x44D1_0000.

VDMA memory ports: HDMI_0 → S_AXI_HP0, HDMI_1 → S_AXI_HP2, HDMI_2 capture → S_AXI_HP1
(all 256M window at 0). Capture writes slot 4 = 0x09FA_4000.

### Custom IP register maps

**mixer 2.0** (`ip_repo/mixer_1_0/hdl/mixer_v1_0.v`, 0x43C5_0000): 9 output channels
("gain planes"), register index = `chan*10 + n` (word addressing, so byte offset =
(chan*10+n)*4):
- n=0..4: GAIN_chan_0..4 (weights for din0..din4)
- n=8: CTRL_chan_0 — [7:0] mode, [31:16] constant value K
- n=9: CTRL_chan_1 — [0] stream select (0 = stream A din0/1/2, 1 = stream B
  din5/6/7; per-channel, added Aug 2026), [23:16] threshold lo, [31:24] threshold hi;
  coreRevision 25 (branch signed-mixer, Nov 2 2026): [3] DIFF (mode 1 R/B/G
  inputs = A − B), [4] CENTRE (input − 128), [5] DSIGN (din3/din4 two's complement)

Modes: 0=zero; 1=Σ gains[n]·din[n]; 3={din,8'hff} passthrough; 4=constant K;
5=signed constant GAIN_chan_0[23:0] (coreRevision 25, Q8.16, 0xFF0000 = −1.0);
0x10/0x11/0x12/0x13 = clip din (≥lo / ≤hi / ==lo / band) → {din,0xff} else 0;
0x20/0x21/0x22/0x23 = same comparisons but output K else 0.
Comparison/passthrough source: chans 0-2 use din0 (R), 3-5 din1 (**B**, lane
[15:8]), 6-8 din2 (**G**, lane [7:0]) of the selected stream (A: din0/1/2; B:
din5/6/7). The RTL calls din1 "G" — the bus is RBG, see HDMI_0 effects. Mode 1 multiplies the selected
stream's R/G/B in the gains[0..2] slots; din3/din4 (DDS) are never muxed.
The 9 always blocks were collapsed into one generate loop (Aug 2026);
select bit 0 = old behavior, bit-for-bit.
Output→matrix wiring: dout0→g_rr, dout1→g_br, dout2→g_gr, dout3→g_rg, dout4→g_gg,
dout5→g_bg, dout6→g_rb, dout7→g_gb, dout8→g_bb.
(dout7 ctrl[6]-vs-ctrl[7] copy-paste bug: FIXED and verified Aug 2026.)
Multiply path is unregistered single-pixel-clock — a likely timing
limiter at higher pixel clocks. **Signed gains (coreRevision 25, Nov 2 2026,
branch signed-mixer, ON THE BOARD as build smix4_ExtraTimingOpt; ROADMAP §17):**
mode 1 and the colour matrix both keep only the low 24 bits of their sums,
so signed and unsigned give the same bits: a gain word read as 24-bit two's
complement is a signed gain, and negative results WRAP (as row sums > 1.0
do; no stage of the chain clamps). Mode 1 = shared input regs -> one
combinational 5-DSP48 group (`mixer_mac5`, keep_hierarchy) -> fabric reg ->
dout, latency 3 px (other modes 1); routed ~17 ns = untimed (XDC false
path), not supported, as before. Mode 5 = GAIN_0 [23:0] signed constant.
GAIN [31:24] is not stored (reads 0; −360 FF, what made it fit); CTRL keeps
32 bits (reserved). ⚠️ A DSP48 with ANY internal register is a load of the
regional BUFR pixel clock and must sit in clock region X1Y1 (20 DSP sites,
17 already clocked): a systolic version with DSP registers failed placement
(Place 30-657). Keep pixel-domain DSPs register-free until the global pixel
clock (branch global-pclk). Sim: `sh hw/sim/run_mixer_tb.sh`. Software:
`/mixer/<c>/g/<n>` (signed alias of gain/<n>: int = raw two's complement,
float 1.0 = 0x10000; web table uses ints), `/diff`, `/centre`, `/dsign`;
`/fx/signed 1` writes the matrix as mode 5 (exact hue, `/fx/hue/sat`).

**Colour matrix math (traced from the BD, Oct 26 2026; confirmed on the board
by `/fx/matrix` readback):** the matrix multiplies **HDMI_0's own video**; the
mixer (fed from HDMI_1's pixel) only supplies the 9 gains.
out = (Σ in·gain) >> 16, so gain 0x10000 = 1.0; mode-4 K is 16 bits, max 0xFFFF
= 0.99998. xbip_multadd A/B are UNSIGNED (no negative coefficients) and the
24-bit sums do NOT saturate: a row sum > 1.0 wraps bright pixels to dark.
Channel per entry (true R/G/B, out row × in column): out R ← R ch0, G ch2,
B ch1; out G ← R ch6, G ch7, B ch8; out B ← R ch3, G ch4, B ch5 (the boot
setup's diagonal = chans 0/7/5). `sw/debazd/fx.c` (`/fx/hue`, `/fx/matrix`,
`/fx/map`, `/fx/identity`, `/fx/wrap`) writes these as mode-4 constants; hue
rotation clips the negative terms and normalises rows (exact at 0/120/240°,
less saturated between).

**Colour key + register-file slim-down (mixer coreRevision 22, Oct 26 2026 —
key WORKS on hardware 2026-10-28, `_pwm` bitstream: `/fx/key/source 1` + `/fx/key/color
0x00FF00` replaced exactly the green bar of HDMI_0's bars with HDMI_1's picture):** per channel CTRL_1 [1] KEY = this
channel's lo..hi band joins the key mask (AND of all joined bands; lo > hi =
outside hi..lo), CTRL_1 [2] SRC = compare HDMI_0's video (vid_in) instead of
HDMI_1 — also for modes 3/0x1x/0x2x. Globals in channel 0 CTRL_0 [15:8]: [8]
invert mask, [9] fill from stream B. Key on = any KEY bit. Keyed pixel = HDMI_1's
pixel instead of the matrix result. The box for a 24-bit colour = ch0 (R lane),
ch3 (B lane), ch6 (G lane); KEY is independent of the channel's mode, but a
joined channel's clip mode uses the same lo/hi. New ports bg_in (matrix
result) / vid_in (HDMI_0 vid_data) / pix_out; mixerMatrix/dout = pix_out,
registered ALWAYS (1 px later than before, also with the key off; it also cuts
the HDMI_0 → HDMI_1 feedback cone after the matrix). All new bits 0 = old
behaviour (old bitstreams store and ignore them). The duplicate output-register
stage of `mixer_v1_0_S00_AXI.v` (63 × 32-bit copies on the same AXI clock) is
now continuous assigns (measured −311 FF, slices 4302 → 4209: synthesis had merged most copies already). **coreRevision 23 (Oct 29 2026, build regs3):** the AXI write is registered (enable, word index, data, strobes; max_fanout 16) and taken one FCLK0 clock after the handshake: the decode + 63 × 32 clock enables from axi_awaddr failed FCLK0 by 0.29 ns (9 ns of routing). Same behaviour (run_mixer_tb ALL PASS, read-back included). `hw/sim/run_mixer_tb.sh`: the new mixer equals the
4e2d1820 mixer on 12,000 random pixel clocks × 9 channels (all modes, random
gains/thresholds/streams), plus directed key tests. OSC: `/mixer/<c>/key`,
`/mixer/<c>/src`, `/key/invert`, `/key/stream`, `/fx/key/color 0xRRGGBB [tol]`,
`/fx/key/range lo hi`, `/fx/key/source i`, `/fx/key/off`.

**HDMI audio (branch `hdmi-audio`, Oct 26 2026 — WORKS on hardware: out, in,
loop; laptop i915 needs a >= 15 s unplug after PL reloads (HPD storm → polling); details ROADMAP.md §11 "HDMI audio out"):** ONE format, 48 kHz
2-ch 16-bit L-PCM (media is pre-rendered).
- Output: BOTH rgb2dvi are replaced by `hw/rtl/hdmi_tx/hdmi_tx.v` (module
  refs HDMI_1/hdmi_tx_0 Oct 26, HDMI_0/hdmi_tx_0 Oct 27; rgb2dvi is no longer
  used). Each has its own ctrl (HDMI_1 TX_CTRL 0x00, HDMI_0 TX0_CTRL 0x0C) and
  audio source (pl_io: HDMI_2 loop or I2S DIN, i2s_ctrl[2] HDMI_1 / [4]
  HDMI_0); TX_FS_INC is shared (one pixel clock). The island scheduler has a
  register stage (Oct 27): worst hdmi_tx path 10.05 ns routed, +3.4 ns at
  720p60 (was 12.58 ns). Oct 28 (build p148, for 1080p60 = 6.73 ns): one more
  scheduler stage (p = hc_n - act_w registered), npk/blank/llm1 registered,
  packet bits by shift registers instead of 56:1 muxes, no SRLs in the
  encoder; latency LOOK + 6 = 16 px.
- HDMI_2 hot-plug (Oct 27; WORKS on hardware Oct 28: laptop re-locked 0.75 s after
  HPD high, EDID re-read): HDMI_HPD_2 = ~RX_CTRL[2] (was an xlconstant 1;
  reset = high as before). `/capture/replug [s]` pulses it low: the source
  re-reads the EDID and redoes its mode set (use 12 s if the source fell back
  to polling after an HPD storm). `/hdmi/2/hpd_low` = the raw bit.
- 48 kHz rate setting: debazd (audio.c) sets `/audio/tx/fs_inc` from the
  measured frame rate x VTC GHSIZE x GVSIZE once vsync runs (`/audio/fs`,
  `/audio/fs/auto 0` = hands off). ALSA card design: ROADMAP.md section 13. ctrl = 0 → DVI, symbol-identical to rgb2dvi (simulated against
  a copy of TMDS_Encoder.vhd), latency +10 px for sync and data together.
  HDMI: data islands placed from the incoming VTC timing (line length from
  HSYNC edges, active width from DE, 10-px look-ahead); AVI + Audio InfoFrame
  from a generated ROM (`gen_rom.py` → `hdmi_tx_rom.v`, ECC included); ACR
  (CTS measured) + 1-sample Audio Sample packets; test tone on an NCO.
- Input: dvi2rgb fork rev 13 exports `pRawSym[29:0]` (bonded 10-bit
  symbols). ⚠️ dvi2rgb calls every non-control symbol video (DE = 1 in data
  islands and guard bands) and keeps stale syncs inside islands (HSYNC lies
  inside the island at 720p): `hw/rtl/hdmi_tx/hdmi_rx.v` sits between
  dvi2rgb and v_vid_in_axi4s, classifies periods from the preambles (DVI
  source = unchanged), takes syncs from TERC4 in islands, extracts Audio
  Sample + ACR packets (BCH checked), status → regs, loop → async FIFO →
  hdmi_tx aud_* (rx_ctrl[0]). EDID (`hw/edid_audio.py`): + basic audio,
  Audio Data Block (only 48 kHz 16 bit 2 ch), HDMI VSDB — without the VSDB a
  source sends DVI.
- Registers 0x43C6_0000: 0x00 TX_CTRL (HDMI_1: [0] HDMI, [1] audio, [2] tone,
  [9:8] AVI VIC 4/34/16/none), 0x04 TX_FS_INC (720p60: 2776544, both outputs),
  0x08 RX_CTRL ([0] loop, [1] clear peaks), 0x0C TX0_CTRL (HDMI_0, as TX_CTRL), 0x10 RX_STATUS, 0x14 samples, 0x18 peak R|L, 0x1C N,
  0x20 CTS, 0x3C ID. OSC fields `/audio/...` (`sw/lib/dz_fields.c`).
  RX_CTRL [2] = HDMI_2 HPD low. 0x40-0x54 = pl_io (user I/O + I2S).
- **Media root = `/media/debaz/{img,movies,audio}` (2026-10-28):** the exFAT
  partition DEBAZMEDIA made at first boot (debaz-firstboot.sh, ROADMAP §10),
  or a folder on the root without free space; `/home/ebaz/{img,movies,audio}`
  are symlinks. Never rsync -r INTO /home/ebaz/<kind> (it would replace the
  symlink with a folder): mkmedia uploads to /media/debaz.
- **ALSA card DEBAZ (driver debaz-audio, 2026-10-28, WORKS on the board):**
  playback HDMI 0/1 + capture HDMI 2 In tested (ROADMAP.md section 13 for
  results and lessons). Route controls Auto/Linux/Other per output. The
  driver touches the PL only while a PCM is open / a control is written;
  plreload.sh refuses while a DEBAZ PCM is open and unbinds/binds it.
  `pcmplay` (userspace) must not run while ALSA plays the same FIFO.
- **Linux PCM for an ALSA card (2026-10-27, build `pcm`, simulated only):**
  0x60-0x8C, 3 playback FIFOs (HDMI_0, HDMI_1, I2S DOUT) + 1 capture FIFO
  (HDMI_2), BRAM 512 x 32 each, paced by a 48 kHz NCO on FCLK0; IRQ =
  HDMI_0/In4 = GIC SPI 36 (`<0 36 4>`); routing I2S_CTRL [6]/[5]/[7].
  Register table + driver sequence: ROADMAP.md §13. Sim: `sh
  hw/sim/run_pl_io_tb.sh` (pl_io_tb + pcm_tb). Kernel driver not written yet.
- Sims: `sh hw/sim/run_hdmi_tx_tb.sh` (7 × ALL PASS: TX 4 modes, regs, RX
  loop DVI + HDMI). ⚠️ `hw/repackage_ip.tcl <ip> ports <top>` DROPS non-HDL
  files of an IP (dvi2rgb's EDID/xdc/xci): the script now refuses; add the
  port element by hand for such IPs.

**dds_axi_interface** (bitstreams before build `osc`; `hw/rtl/dds_axi_inteface.vhd` — note
filename typo; dz_osc2 keeps +0 PINC and +4 STATUS compatible): single 32-bit reg at +0. Bit31 = TVALID enable, bits[30:0] = phase
increment to dds_compiler (100 MHz, 32-bit phase acc → f = PINC × 100e6/2³² ≈
0.0233 Hz/LSB; PINC 0xa11 ≈ 60 Hz). Reg +0x4 (slv_reg_4 bit0; ADDR_LSB=2, index 1)
reads back TVALID status (+0x10 was wrong). Reg +0 reads back. **A PINC written without
bit 31 is ignored** — always write 0x8000_0000 | PINC (dz_fields does).

## Software stack

Boot NOW (Nov 2026): the Oct 28 image starts only debaz-firstboot; bring-up =
`sudo sh /home/ebaz/bin/dzstart.sh` by hand (below). The next image (recipe
debaz-sw) runs it at boot as `debaz.service`.

HISTORY - boot of the Jan 2025 image (first installation): SD card PetaLinux →
`debazit.service` (systemd oneshot) → `/home/ebaz/debazarosit.sh`:
1. Loads bitstream via fpga_manager (`debaz4205_wrapper_20250916.bit.bin` in /lib/firmware)
2. Mixer setup via devmem: chans {1,2,3,4,6,8} → mode 0x23 band-clip (0x20..0xed → out
   0xffff); chans {0,5,7} → mode 4 constant 0x8000
3. Launches `/home/ebaz/hdmi2.elf &` (display init) then
   `ffmpeg -stream_loop -1 -re -i test24-1280-8MBps.mp4 -pix_fmt bgra -f fbdev /dev/fb0 &`
4. Sets DDS0 ≈60 Hz (0x80000a11), DDS1 PINC=2, sets assorted mixer gains
   (reg 83=GAIN_8_3, 81=GAIN_8_1, 33=GAIN_3_3, 30=GAIN_3_0, 10/11=GAIN_1_0/1)
5. Infinite devmem loop: cycles DDS1 PINC {2,5,1290}, ramps colorGainFeedback gains
   (0x4126_0000/+8) up/down at 10 Hz, ping-pongs DDS0 freq and HDMI_1 main/DDS-layer
   gains (0x4123_0008)

**hdmi2.elf** (source now `sw/hdmi2/` in this repo, plain Makefile, Oct 2026 —
moved from Vitis/hdmi2, identical to jerkspace/hdmi2 at the move; main =
`src/colorbars/display_demo.c`): Linux userspace app that runs once at startup to set
display timing and init PL. Reuses Xilinx baremetal drivers (xaxivdma v6_10, vtc v8_4,
Digilent dynclk/display_ctrl) on Linux by mmapping /dev/mem (`src/IP_Driver.c`,
`mm_IP` struct). Default mode 1280x720@30 both channels. Framebuffers: physical
0x0800_0000, 2 frames per display, frame size `DEMO_MAX_FRAME = 1920*1080*4`;
disp0 frames 0-1, disp1 frames 2-3. Has vestigial commented-out UDP server (port 8888)
and a menu mode (`-m`). CLI: `-r <res>`. **Since 2026-10-29 hdmi2 is a video-only CLI
tool** (mode set, displays, test patterns, capture when debazd is not running): it no
longer writes the GPIO banks (it set the sine dividers den = 0 at every start), the
mixer or the gains (debazd / plreload do that), and it no longer maps the Cortex-A9
private timer 0xF8F0_0600 (TimerInitialize did a read-modify-write of Linux's per-CPU
clock-event timer; a possible cause of hangs). Verified on debaz-7130d5: after a restart
0x4121_0000 / 0x4123_0000 keep their values, both display VDMAs run.
⚠️ Boot mode (no `-m`, as debazarosit.sh starts it) runs "Loop furever": it redraws
display 1's frame (slot 2) EVERY 10 s — with only 16 MB reserved that is 3.4 MB of
Linux RAM (see Device tree). sw/hdmi2 now refuses frames outside reserved memory
and moves the capture to slot 1 when slot 4 is not reserved.

**Device tree — NEW (2026-10-25):** the only dtsi is now
`PetaLinux/project-spec/meta-user/recipes-bsp/device-tree/files/system-user.dtsi`
(96 MB, one simplefb 1280x2160, fpga-full region, NO PL nodes via
`CONFIG_SUBSYSTEM_REMOVE_PL_DTB=y`; the root copy was removed). In use on the
bench board since the Oct 28 image. (Old Jan 2025 cards: `/boot/system.dtb` 96M,
still bind xilinx-vdma/vtc and have stale audio_formatter/i2s/mixer1-8 nodes.)
History of the old dtsi:
**Device tree** (old root `system-user.dtsi`): reserved-memory `removed-dma-pool`
**128 MB** @0x0800_0000 in the REPO (no-map, `reg = <0x08000000 0x08000000>`, commit
45a668cb, Jul 2026) — that value FAILS on this U-Boot (see below); use 96 MB. Until 2026-10-24 **the bench board ran 16 MB** (verified Oct 2026:
/proc/device-tree reg = 0x08000000 0x01000000, /proc/iomem System RAM 0x0900_0000+):
the 128 MB dtsi was never built into its image. So slots 2-5 (0x08FD_2000+) are Linux
RAM, and capture slot 4 + hdmi2's display-1 redraw + any slot 2-5 writer corrupted
running programs (seen: malloc heap corruption; probable cause of the "mysterious
full-board hangs"). FIXED + VERIFIED 2026-10-24: `PetaLinux/dtb/system-96M.dtb` = /boot/system.dtb
(iomem hole 0x0800_0000-0x0DFF_FFFF, /dev/fb0 ok, 6/6 slots, capture back in slot 4). ⚠️ 128 MB (`<0x08000000 0x08000000>`, as in the repo dtsi) is
REJECTED by the kernel on this board — region reaches top of RAM where U-Boot puts the
DTB blob (-EBUSY for no-map) → NO reservation at all, simplefb fails -12, no /dev/fb0,
while /proc/device-tree still shows the node. Use 96 MB; check the HOLE in /proc/iomem,
not the DT node. Guards (dz_map, fbfeed, hdmi2) now also check /proc/iomem.
Was: `PetaLinux/dtb/system-128M.dtb` (running
DTB, one line changed) → copy to `/boot/system.dtb` (boot.scr prefers it over BOOT.BIN's
DTB), reboot. Until then the running capture was moved to slot 1, and debazd / fbfeed /
sw hdmi2 refuse slots outside the running reservation. simple-framebuffer 1280×2160 (3×720 stacked frames!)
a8r8g8b8 → `/dev/fb0` (ffmpeg writes top 720 lines = disp0 frame 0). bootargs:
`clk_ignore_unused cma=256M uio_pdrv_genirq.of_id=generic-uio`, root mmcblk0p2.
UIO nodes (running board): 0x4120_0000 (with IRQ, GIC 66), 0x4121_0000, 0x4123_0000,
0x43C5_0000, plus STALE nodes for removed blocks 0x4122_0000 and mixers 1-8
(0x43C6_0000-0x43CD_0000) — any access = bus error. 0x4126_0000 has no UIO node.
sw/lib/dz_map maps only blocks listed in hw_map.h.

**Two independent framebuffers — MEASURED on hardware, Aug 2026:**

⚠️ **`simplefb` allows exactly ONE instance system-wide.** Confirmed on the target
(5.15.36-xilinx-v2022.2): a second `simple-framebuffer` node probes and is rejected with
`simple-framebuffer 8384000.framebuffer1: simplefb: a framebuffer is already registered`.
The cause is upstream commit "fbdev: Prevent probing generic drivers if a FB is already
registered" (Javier Martinez Canillas, 2021), present in the Xilinx 5.15 LTS rebase:

```c
	if (num_registered_fb > 0) {
		dev_err(&pdev->dev, "simplefb: a framebuffer is already registered\n");
		return -EINVAL;
	}
```

Its intent was "do not probe a generic FB driver when a real one already bound"; blocking
multiple simplefb instances is a side effect. Multiple nodes are legal in the *binding* —
only this driver check forbids them. Do not repeat this test unpatched.

Second, independent bug in that same test: the node was placed at 0x0838_4000 (the "stacked
fb rows" address). Display 1 does NOT scan out there. Both displays park on frame index 0
(`curFrame = 0` + `XAxiVdma_StartParking`), so disp0 = 0x0800_0000 and
**disp1 = 0x08FD_2000** (= 2 × DEMO_MAX_FRAME). Each 1280×720, stride 1280·4
(`display_ctrl.c:363` sets VDMA stride = width·4). Even if simplefb had allowed the second
node, fb1 at 0x0838_4000 would have shown nothing.

Ways to get two independent surfaces, cheapest first:

1. **Patch out the `num_registered_fb` guard** (5-line deletion, kernel patch in
   `meta-user/recipes-kernel/linux/`), two DT nodes at 0x0800_0000 / 0x08FD_2000. No Kconfig
   change (`CONFIG_FB_SIMPLE=y` already). Per-frame kernel overhead: zero — simplefb has no
   IRQ and no per-frame work. **Recommended.**
2. **No kernel change at all**: keep one fb0, write disp1's slot through `sw/fbfeed/`
   (mmaps `/dev/mem` at 0x08FD_2000, or `/dev/fbN` at a byte offset; fed by
   `ffmpeg ... -pix_fmt bgra -f rawvideo pipe:1`). Same copy cost as the fbdev muxer.
   `/dev/mem` on a no-map region maps **uncached** on ARM — run `fbfeed -v` and check the
   MB/s before trusting it. If too slow, grow fb0 to 1280×3960 (row 3240 = 0x08FD_2000)
   and feed both displays through `/dev/fb0` at offsets, which is write-combined.
3. **`simpledrm`** (no singleton check; `devm_aperture_acquire_from_firmware` per range, so
   two instances are fine): swap `CONFIG_FB_SIMPLE` → `CONFIG_DRM_SIMPLEDRM` +
   `DRM_GEM_SHMEM_HELPER` + `DRM_FBDEV_EMULATION`. Costs one extra full-frame blit per flush
   (`drm_fb_blit_rect_dstclip` from the shadow plane) ≈ 3.69 MB/frame/display, ~220 MB/s at
   720p30 ×2, plus deferred-IO faults. Gives no real mode setting. Already tried and backed
   out in 2023: `user_2023-03-13-15-42-00.cfg` enables it, `user_2023-03-13-17-53-00.cfg`
   disables it and selects `CONFIG_FB_SIMPLE=y`.
4. **Real DRM/KMS (`xlnx,pl-disp`)** — a project, not a config change. `DRM_XLNX_PL_DISP`
   depends on `XILINX_FRMBUF` (the frame-buffer-read IP that once broke the Vivado build);
   it takes a dmaengine channel named `dma0` + `xlnx,vformat`, and does NO clock work.
   Timing needs the `xlnx,bridge-v-tc-6.1` VTC bridge (`DRM_XLNX_BRIDGE_VTC`), which demands
   `s_axi_aclk` + `clk` as CCF clocks — axi_dynclk is not a CCF provider, so a `fixed-clock`
   stub (or a new clk driver) is required, and DRM could not change resolution. An
   encoder/connector must also be invented, since rgb2dvi has no I2C/EDID. hdmi2.elf would
   have to stop touching the VDMAs and VTC. Note ffmpeg has no KMS output, so through fbdev
   emulation this path is *slower* than option 1.

## Third HDMI/DVI port (hard constraint)

The adapter PCB (`pcb/3xHDMI/`) has a **third TMDS pinout laid out** — future input or
output. Therefore: **never remove memory or bus capacity that accommodates a third
frame/channel**: keep VDMA `c_num_fstores = 3`; keep spare ps7_axi_periph `M**_AXI` ports
and address-map gaps; HP1/HP3 stay free for a third VDMA; DDR framebuffer budgeting
assumes up to 6 frames (3 disp × 2). The dtsi fb is already 3 frames tall (1280×2160).
Clocking note: a third TMDS bank outside region X1Y1 cannot be served by the current
single BUFIO/BUFR — needs either BUFMR → per-region BUFIO/BUFR (the `ADD_BUFMR` stub in
the local dynclk copy) or the dual-BUFG MMCM scheme.

## VTC sharing (resource win — correct recipe verified against RTL, Jul 2026)

Both v_tc always ran identical timing (shared PixelClk, same mode). Sharing one VTC
saves ~1.3k LUTs + 3.2k FFs, much of it inside crowded region X1Y1. Implemented Jul 2026:
VTC deleted from HDMI_1; the five vtiming signals (vsync/hsync/vblank/hblank/
active_video) cross hierarchies as discrete nets (interface "monitor pin" hookup was
abandoned; discrete nets verified correct in BD); HDMI_1 `xlconcat_IRQ/In0` tied 0;
hdmi2.elf display 1 reuses vtc_0 (correct).

**⚠️ Timing-mode gotcha (cost a debug cycle):** in v_axi4s_vid_out 4.0 (rev 15 RTL,
`ipshared/1b6c/hdl/v_axi4s_vid_out_v4_0_vl_rfs.v`) the mode names are the OPPOSITE of
what PG044 suggests for this use. Below, modes are named by behavior;
`C_VTG_MASTER_SLAVE` is the Xilinx parameter that selects them:
- **VTC-pausing mode (`C_VTG_MASTER_SLAVE=0`) PAUSES the VTC via vtg_ce during alignment**
  (`gen_fifo_vtg_en_slave_mode` gates VTG_EN in CALN/lagging states; `vtg_lag` counter
  gives up → IDLE → retries forever). With gen_clken tied high the VTG never lags, and
  since VDMA and VTG frame rates are identical the bad phase repeats deterministically —
  a channel either locks by boot-time luck or never locks at all.
- **Free-running-VTC mode (`C_VTG_MASTER_SLAVE=1`) holds VTG_EN = VID_CE constantly** and aligns by
  dropping FIFO data (EOL/SOF slip) — works fine with a free-running/shared VTC. The
  original two-VTC design used this mode with vtg_ce effectively always high.
- The output formatter **zeroes hsync/vsync/DE whenever not LOCKED** — an unlocked
  vid_out gives "no signal" on the monitor (not black), only the TMDS clock lane runs.

**Correct shared-VTC config: both vid_outs in free-running-VTC mode (`C_VTG_MASTER_SLAVE=1`)
+ VTC gen_clken tied 1** (or wired to either vtg_ce — equivalent, this mode never
deasserts it). Behavior:
each channel locks independently by data-slip within a frame or two; an underflow kills
only that channel's output until re-lock. No software change beyond the single-VTC
edits already in hdmi2.elf.

**⚠️ IPI interface-vs-member-pin gotcha (Aug 2026, cost another debug cycle):** an
interface connection (v_tc vtiming_out → vid_out vtiming_in) drawn in the BD was
**silently generated as all-zero tie-offs** because the same interface's member pins
(vsync_out etc.) were simultaneously connected to discrete nets for the cross-hierarchy
fanout. IPI refuses to *branch* an interface net, allows the mixed hookup in the
diagram, then drops the interface side at generation — no warning. Rule: **when any
member pin of an interface is individually connected, connect ALL consumers via
discrete member nets; never leave a parallel interface-level connection.** Verify after
generation: both vid_out instantiations in
`Vivado.gen/sources_1/bd/ebaz4205/synth/ebaz4205.v` must show real nets on all five
vtg_* ports (only vtg_field_id may be 1'b0).
**Connector names = BD names, NO swap** (checked by the user Oct 28 2026 in
KiCad, the BD, the XDC and the PCB): PCB J1 "HDMI0" (HDMI-OUT, via J9 DATA1)
= ports TMDS_*_0 (clk F19/F20, HPD D18, CEC H18) = BD HDMI_0 = display 0 =
PCM stream 0 / TX0_CTRL; "HDMI1-INOUT" = TMDS_*_1 (clk L16/L17) = BD HDMI_1 =
display 1 = stream 1 / TX_CTRL; "HDMI2-INOUT" = TMDS_*_2 (clk N20/P20) = BD
HDMI_2 (capture). Earlier notes that said the labels were swapped were WRONG.
Channel-identity kill test:
`devmem 0x41210000 32 0` blacks out BD HDMI_0's output (restore **0x01ffffff**: bits
[31:24] are the HDMI_0 sine divider den, and den=0 sticks the oscillator at 0xFFFF —
the board was found in that state, Oct 2026).

**1080p60 output timing (analysis Oct 28 2026, build pwm2 routed):** with the
old 10 ns constraint, at 720p60 (13.47 ns) ONLY the dormant mixer mode-1 MAC
paths fail; at 1080p60 (6.73 ns) the shared VTC (1373 endpoints, 1-3 logic
levels but up to 9.9 ns = routing, never optimised for it), both hdmi_tx
schedulers/encoders (up to 10.5 ns) and the MACs fail. Build p148 constrains
the pixel clock for 148.5 MHz (`create_generated_clock dynclk_ser` on the dynclk
MMCM CLKOUT0, x297/40 of FCLK0), makes FCLK0 and the pixel clocks asynchronous
(set_clock_groups), and false-paths the mixer_0 DSPs (mode 1 NOT supported).
1080p60 TMDS = 1.485 Gb/s per lane, at/over the data-sheet limit of this speed
grade (works on Digilent Zybo Z7-10, same part). DDR: one 16-bit DDR3 at 533
MHz = 2.13 GB/s peak; 1080p60 x 2 displays + 1080p30 capture = 1.24 GB/s (58 %),
720p60 case 31 %. HP ports are AXI3 (16-beat bursts max).
**Capture follows the display mode (sw/hdmi2, Oct 28):** cap_w/h/stride from
dispCtrl0 at start-up and after each menu mode change (CaptureResize: soft reset,
then the same arm/verify sequence); `-r` now sets BOTH displays (one shared
pixel clock + VTC), new `-r 1920x1080x30Hz`. Verified: laptop 1080p30 -> slot 4
-> display 0 at 1080p60 fills the screen. The laptop (i915) sends LIMITED range
RGB (16-235) in CE modes. The 1080p30 input latches EOLEarly every frame while
every pixel lands right (probably one short "line" in the vertical blanking;
build p148's RX_SIZE_V counts short lines). Blanking footprints (p148): event
bits [13:9] = vid_out locked x2, underflow x2, dynclk lock; debazd logs them
("VIDEO t=... HDMI_0-UNDERFLOW ...", /event/video).
**Memory bandwidth = the 1080p60 limit (MEASURED Oct 28 2026, rx2 bitstream):**
at 1080p60 two display reads (1.0 GB/s) + capture (0.25 GB/s) run clean alone,
but ANY heavy CPU memory traffic starves both display VDMAs: a 1080p MPEG-4
movie (6.9 fps) -> 760 video events in 40 s, `dd if=/dev/zero bs=4M` -> 634 in
13 s (542 without capture); both outputs underflow + lose lock together, no
clock event (footprints, `debazd: VIDEO ...`). DDR read-port priority
(`sw/tools/ddrprio.sh on`: axi_priority_rd_port2/3 = 4) did NOT help: the
traffic is CPU WRITES. Untried fix: HPR (axi_priority_rd_portN [19] +
ctrl_reg1 0xF8006060 [6:1] lpr_num_entries < 0x1F), best set at boot via the
PS7 config. 720p60 is robust: live input + 720p movie (MPEG-4 23-24 fps,
H.264 18.5 fps) and even H.264 + dd hog -> 0 events, 0 underflows.
**Software geometry (Oct 28):** debazd/libdz read the running mode from display
0's VDMA (`dz_geom_w/h/stride`, fallback 1280x720); surfaces restart on a mode
change, movies stop; hdmi2 boot mode no longer redraws slot 2 every 10 s;
movie scaling fast_bilinear; vsync thread wakes 0.4 ms early (was 1.5).
Frame rate (Nov 2): the median of the last 16 vsync intervals, and the poll
never sleeps longer than the period from the clock registers (dynclk FB/DIV/
CLK_O1 + VTC totals): the old filter read 60 Hz for ever after 60 -> 30 Hz
(and 30 after 30 -> 60: the poll slept a measured 33 ms). The images have no
UIO nodes at boot ("vsync by polling"), but the overlay works on the Nov 2
image (2026-11-03): `hw/dt/ebaz4205_2out1in.dtso` minus firmware-name ->
`dtc -@` -> `mkdir /sys/kernel/config/device-tree/overlays/x; cat x.dtbo >
.../x/dtbo` (no PL reload) -> restart debazd -> "vsync by interrupt". It
needed `interrupt-parent = <&intc>` (the root of this tree has none).
**debazd threads (branch spawn-worker, 2026-11-03):** a pixel thread
(`sw/debazd/pix.c`) owns /draw /img /movie /surface /sprite /ascii, ASCII
frames and movie ticks; the main thread keeps OSC, fields and the frame
tick (ping p99 24 -> 1.5 ms). posix_spawn instead of fork (a fork of debazd
= 9-19 ms), dz_kill_group SIGKILLs after 0.5 s (arecord without input
blocked a recall / a stop for 10 s), react auto waits for the HDMI_2 lock.
**Picture N px right of DE (found Nov 1 2026):** the effects stages register
the pixel data after v_axi4s_vid_out, but HSYNC/VSYNC/DE go straight to
hdmi_tx: HDMI_1 data 3 clocks late (colorGainFeedback1 mult PipeStages 1 +
c_addsub_1 + c_addsub_2), HDMI_0 2 (mixer pix_out + colorGainMain). The
first N columns = blanking data, the last N source columns lost (seen on
HDMI_1 as a bar at the left edge with a crop at x ~700). Fix: hdmi_tx
ctrl[14:12] = DE/sync delay 0..7 (`/hdmi/<n>/sync_delay`, TX0_CTRL /
TX_CTRL, reset 0 = old; not in /state); sim +sdly cases in
run_hdmi_tx_tb.sh (10 x ALL PASS). Build `sdly` (artifacts, the DEFAULT
since Nov 1; back to _osc_epo on timing trouble: FCLK2 +0.102, colour-matrix
path 0.2 ns inside 720p60). Set by eye on the board: HDMI_1 = **5** (only 3
registers counted in the BD), HDMI_0 = 0 (no visible change at any value);
plreload sets 0 / 5. The HDMI_0 ->
HDMI_1 feedback leg is 2 px later still than HDMI_1's own video (not
compensated).
**Output mode from OSC (Nov 1 2026, on the board):** `/video/mode` -> w h hz
name; `/video/mode <name>` (names = `/video/modes` = hdmi2 -r names) stops
hdmi2.elf by pid and starts `/home/ebaz/bin/hdmi2.elf -r <name>` (double
fork, all fds closed: the OSC socket + debazd.lock flock; `DZ_HDMI2` = other
program for host tests); the main loop then sees the geometry (/event/mode).
Not saved: the boot mode stays HDMI2_ARGS in dzstart.conf. Wall tab: Output
card (mode select + Apply), per-display source range, "Fit" grid. Each
switch relocks the output dynclk, and the capture resets hang off its
LOCKED: after 640x480 -> 720p the HDMI_2 audio rate read 46235/s for 3 s,
audio.c replugged, and the laptop then sent a clock with no picture. Now no
audio-rate replug for 10 s after a mode change (audio_rx_hold).
**Auto follow + playlists (Nov 4 2026, branch spawn-worker, HOST-TESTED
only, not on the board yet):** cue.c `/cue/follow <scene> <n> secs` (from
the go, frame tick, stays in its scene), `/scene/loop` (follow and next
wrap), `/cue/put` + `/cue/add` (cues from targets), show.json "follow" /
"loop"; `/img/<s>/file` state target (black + own size); `/media/info`
(ffprobe, pixel thread). Hold times first; then (user, Nov 4: slow
decode cut movies short) `/cue/follow ... end [secs]` = the real end of the
cue's movies (`/movie/<s>/loop 0` = play once; dz_draw play_alive/play_gen
atomics, read by cue.c on the main thread) and audio files; desynced sound
is accepted (one movie with sound at a time).
Web: Media tab "Playlist → scene" (playlist.js), Cues tab follow column +
repeat box. /show/check ignores /disp/<d>/source absence and arg types.
**Slots, not modes (Nov 4 2026, branch spawn-worker, ON THE BOARD):** a
slot is 1920 x 1080 in every mode and sources keep their own size in it:
movies are never scaled to the mode (shell ffprobe size, odd -> even, the
only scale; `/movie/<s>/pos x y`, NOT clamped: running on into the next
slot is wanted by the user), images / anim frames at the top left
(DZ_IMG_TOPLEFT, no borders), draw surfaces = whole slot
(`/surface/<s>/canvas full|mode`, `/surface/<s>/free`, refused below 24 MB
free; 11 x 8.3 MB fit). Limits are a USAGE RULE, not code (user): max 1920
wide (fbfeed refuses), above 720p decode is too slow. Paint tab = whole slot
+ output-size guides + display windows; Wall tab = slot per display.
Details: sw/README.md "Video mode and video wall".
**Crops / video wall (Oct 28 2026, software only):** ONE fixed line pitch of
7680 bytes (1920 px) for every slot, VDMA and mode (hdmi2 DISPLAY_STRIDE,
libdz DZ_STRIDE); `/disp/<d>/crop x y` shows the mode-sized window at x, y of
the shown slot (x even; the capture's real size when it is shown; since
Nov 20 also OUTSIDE the slot: y < 0 = the slot before, x < 0 = the slot's
own lines wrapped; disp.c at() keeps every address in reserved memory);
debazd sets the capture size from the INPUT (RX_SIZE; dz_capture_arm = soft
reset + arm; /capture/auto). New hdmi2 mode 1024x768@60 (65 MHz). EDID (build
`edid`): + 1600x1200@30 (81 MHz, DMT blanking at half clock: dvi2rgb
locked, hdmi_rx found NO frames) and 1280x960@60 (108 MHz: works; 640x480
quarters of it verified at 640x480@60 out). Build `edid2` (Oct 28, ON THE
BOARD): extension DTDs = exactly `hw/edid_add_dtd.py` MODES (1280x1024@60,
1600x1200@30 CVT-RB 64.25 MHz, 1600x1200@25 DMT 67.5 MHz, 1280x960@60; the
720p60/1080p30 copies stay in the base block only). **1600x1200@30 CVT-RB
WORKS**: 1600x1200 clean, 800x600 quarters on both outputs. The laptop sends
limited-range RGB.
**Capture wedge by two owners (Oct 28, twice, reboot each time):** hdmi2
armed the capture at the DISPLAY size (wrong line length -> errors -> its
reset + retry loop), then the debazd re-arm reset left CR bit 2 stuck, HP1
AFI write FIFO level 0xF8009020 stuck non-zero (0x80, 0x1E; normal 0).
Fixed: hdmi2 never touches the capture while debazd holds /tmp/debazd.lock;
plreload stops debazd BEFORE its own capture soft reset and refuses to load
if the reset sticks (a manual devmem reset with debazd running is undone at
once: debazd re-arms a halted channel). debazd waits for a slow reset (no
"watch off"; wedge reported after 10 s) and survives SIGBUS (a VTC read
during an hdmi2 pixel-clock switch bus-errored at 0x43C2_0004 and killed it):
the handler waits 1 ms and the load runs again; 2 s of faults = default.
**800x600 drop-outs (Oct 28):** clkConf x6/3 put the dynclk VCO at 600 MHz
(the minimum) -> one monitor dropped in and out while the board saw no fault;
now x10/5 (VCO 1000, as 640x480). Check other modes' VCO (1024x768 = 650).
DVI monitor "out of range" at 1080p30 AND 1080p60 = the monitor (follows
monitor + cable); the cheap 60 Hz monitor shows 1080p60 on both outputs.
**Display VDMA wedge (MEASURED Oct 28 2026):** moving crops (60 changes/s)
made BD HDMI_1's vid_out lose lock; on builds WITHOUT the interconnect data
FIFOs (_fan and later) the HP2 AFI read FIFO then sticks at 122 words, the
MM2S soft reset never finishes, only a reboot recovers (hdmi2 then reports
"VDMA 1 Configuration Initialization failed"). On _pcm (with the FIFOs) the
same demo gave short drop-outs that recover. Cause of the drop-outs: the
display VDMAs run without frame sync, so each address commit (VSIZE write)
cuts a frame. FIXED in build `fs` (Oct 28): `hw/rtl/fsync_gen.v` (VTC vsync ->
FCLK2 pulse) drives mm2s_fsync of both display VDMAs (c_use_mm2s_fsync = 1;
hdmi2 unchanged: CR fsync source 00 = external), the display interconnects have
their 512-deep packet data FIFO + register slice back (the capture's stays
off), and the pixel clock is timed for 108 MHz (1080p60 selectable but untimed).
Verified on the board: 1734 crop changes per display in 30 s -> 0 lock
losses, 0 underflows, smooth on both monitors; 5 hdmi2 restarts all recover;
moving 640x480 quarters of a live 1280x960 input: 0 events. Check: AFI read FIFO level at 0xF800800C (HP0) /
0xF800A00C (HP2) - streaming 0-8, stuck = 0x7A. BD HDMI_1 (= PCB HDMI1) also drops out at
times with no crop activity: cause open (not the feedback gain).
**Timing-report hygiene (Aug 2026):** PXL_CLK is constrained at 10 ns (100 MHz dynclk
default) so every build "fails" with WNS ≈ −39 ns — all on DORMANT mixer mode-1 MAC
paths (synthesis builds 10-DSP cascades ACROSS channels, e.g. dout3_reg→dout7_reg,
19 logic levels; harmless while no channel uses mode 1 — script uses modes 0x23/4).
⚠️ The summary only prints top paths per clock — the −39 ns mixer paths HIDE other
real violations below the cutoff; use targeted `report_timing -to <endpoint>`.
Fix later: constrain PXL_CLK to realistic 74.25 MHz max + false-path or pipeline the
MAC paths; the cross-channel DSP cascading is also why the time-multiplexed mixer
redesign must re-structure the adder trees.

**HDMI_1 content-dependent dropout ROOT CAUSE (Aug 2026, MEASURED):** the entire
effects chain is one unregistered combinational mega-cone. Worst measured path
(routed impl_2): `HDMI_0/v_axi4s_vid_out_0/FORMATTER_INST/in_data_mux_reg` →
colorGainMatrix xbip_multadd → HDMI_0 colorGainMain mult → cross-hierarchy pixData →
HDMI_1 feedback mult → c_addsub_1 → HDMI_1 colorGainMain mult → c_addsub_2 →
`HDMI_1/rgb2dvi_0/DataEncoders[*]/n1d_1_reg` (TMDS encoder popcount): **arrival
≈35.5 ns** (slack −25.5 vs the 10 ns constraint). 4 mults + 2 adders + encoder
front-end, zero registers (mult_gen PipeStages=0, multadd latency 0, c_addsub_1/2
Latency 0). At 720p60 (13.5 ns) violated by ~22 ns → dropouts; at 720p30 (28.6 ns)
violated by ~7 ns worst-case but typical-corner silicon ≈ passes → the historical
"touchy, only below 720p30/35 MHz" ceiling WAS this cone. DDS leg additionally enters
via HDMI_1/c_addsub_0 registered on the ASYNC 145M stream clock (HDMI_0's on 100M).
Symptoms: solid with gains=0 (no transitions on violating paths); unstable with
feedback gain ≥~0x08 or DDS-layer content; monitor drops sync every few seconds
(encoder disparity corruption); MMCM lock + HDMI_0 unaffected. PCB exonerated
(4-layer, GND zones, port 0 measures worse than port 1 on pair skew yet is stable).

**Fix (all free/near-free, BD re-customize only, no address/software changes):**
1. all mult_gen PipeStages 0→1 (DSP-internal regs), 2. all 9 xbip_multadd: GUI only
offers latency 0 or **−1 (auto; forces both fields)** — use −1. They form 3 C-cascaded
chains of 3, so nonzero C latency skews R/G/B matrix contributions by (Actual C
Latency) px per cascade stage — cosmetic chromatic offset in the matrix layer only;
compensable later with SRL delays on the G (+1×C-lat) and B (+2×C-lat) slices. Record
the "Actual AB/C Latency" values the GUI reports. (Alternative: leave multadds at 0 —
sync dropouts still fixed at all rates since mult_gen regs bound every encoder-facing
segment; the residual ~20 ns comb multadd chain inside HDMI_0 then only corrupts
matrix-layer pixel VALUES at 720p60, sparkle not sync loss; pixel-perfect at 720p30.)
3. c_addsub_1/2 Latency →1 with CLK=PixelClk, 4. both c_addsub_0 reclocked to PixelClk
(confines DDS CDC to one registered slow value). Adder-regs-only is NOT enough for
720p60 (front segment still ~20 ns). Side effects: few-px shift vs sync + small
inter-layer shifts (imperceptible). Verify pre/post on routed dcp:
`report_timing -from [get_clocks axi_dynclk_0_PXL_CLK_O] -to [get_clocks
axi_dynclk_0_PXL_CLK_O] -max_paths 1000 -nworst 1 -sort_by slack -file pxl.rpt`
then grep for HDMI_1/rgb2dvi. (GUI Tcl console can wedge/queue silently — use
`vivado -mode batch` against the checkpoint instead.) After this fix, feedback at
720p60 becomes plausible for the first time; remaining offender = dormant mixer
mode-1 MAC paths (−39 ns, masked by mode muxing).

**Debug visibility TODO:** make both axi_gpio_hdmi dual-channel, ch2 inputs = local
vid_out locked/underflow/overflow → readable at 0x4120_0008 / 0x4122_0008, no address
moves. In free-running-VTC mode, "no signal" ⇔ not locked ⇔ usually no stream SOF (VDMA not
running) — check MM2S DMACR/DMASR (0x4300_0000/4, 0x4301_0000/4) before suspecting
the BD.

## Driver-code direction (analysis Aug 2026 — no API designed yet)

Goal: live-performance control of mixers/DDS. Agreed pain points and direction:

- hdmi2 = three things: an **invasive frozen fork** of Xilinx baremetal drivers
  (146 mm_IP touchpoints in xvtc.c, 107 in xaxivdma.c — never extend, never update),
  a reusable 60-line /dev/mem mmap shim (IP_Driver.c), and bring-up sequencing worth
  keeping (vga_modes.h MMCM tables, start ordering). Hardware truth is quadruplicated
  by hand: stale xparameters.h (Feb 2025) + xvtc_g.c/xaxivdma_g.c + hardcoded consts +
  debazarosit.sh.
- **Control plane ≠ bring-up**: new control code = thin dependency-free register layer;
  discover devices at runtime via UIO (/sys/class/uio scan; dtsi generic-uio nodes
  already exist) so BD address changes propagate with zero C edits.
- **Address-stability contract**: bitstream-only fpga_manager swaps work because
  addresses never move. Do the GPIO/interconnect consolidation ONCE before driver work,
  then freeze the map except additions (third channel = pure addition).
- DONE Oct 2026: app code is in `sw/` with plain Makefiles (`sw/README.md`): `debazd`
  (hardware daemon, OSC/UDP 9000: fields, display routing `/disp/<d>/show|home|capture`,
  capture status, `/subscribe` events, drawing), `dzctl` (OSC client, board + laptop),
  `libdz` (`sw/lib`), `hdmi2` (bring-up), `fbfeed`. Remote gdb via VS Code
  (`sw/tools/vscode/`). Tested on the board.
- **`sw/oscreg/` (Aug 2026) — DEPRECATED Oct 2026, replaced by debazd/libdz. Never deploy:
  its table uses removed blocks (0x4122_0000, 0x4124_0000, 0x43D1_0000, 0x44D1_0000 → SIGBUS)
  and swaps the G/B lanes. Its local build was x86 (CC ?= bug). History only:**
  One `oscreg_field` table maps each OSC address to base+offset+bit range; UIO is tried
  first (matching `/sys/class/uio/*/maps/map0/addr` against the base) and `/dev/mem` is the
  fallback, so the dtsi generic-uio nodes are used when present. 121 endpoints:
  `/hdmi/{0,1}/gain/{r,g,b,rgb}`, `/hdmi/1/{dds,fb/a,fb/b}/*`, `/dds/{0,1}/{hz,pinc,enable,offset}`,
  `/mixer/0..8/{gain/0..4,mode,k,stream,lo,hi}`, `/led`, plus `/get`, `/list`, `/ping`.
  Arg rule: int = raw register value, float = 0..1 across the field (Hz for `/dds/*/hz`).
  Writes are read-modify-write against a shadow word, because mode+K, stream+lo+hi and
  R+G+B share one register. ⚠️ Do not run it at the same time as the devmem loop in
  debazarosit.sh — both write the same words and the shadow will fight the shell script.
- **`sw/oscreg/oscdraw.{c,h}` (Aug 2026): drawing/playback layer on the same OSC port.**
  A "surface" = one VDMA frame slot (0x0800_0000 + n × DEMO_MAX_FRAME, n = 0..3).
  **Surface 0 = display 0, surface 2 = display 1** (both park on frame index 0);
  surfaces 1 and 3 are the back slots and are not scanned out until someone calls
  DisplayChangeFrame. Each surface keeps a cached shadow buffer; draws hit the shadow and
  `present()` copies only the dirty rectangle to the slot, because the slot is uncached
  (/dev/mem) or write-combined (/dev/fb0) and terrible for read-modify-write. It probes
  /dev/fb0 via FBIOGET_FSCREENINFO and uses it when smem covers the slot, else /dev/mem.
  Ops: solid (rect optional = whole screen), gradients (h/v/angle/4-corner), rect, square,
  circle, ellipse (filled or outline), per-surface alpha, image load and movie play
  (both shell out to ffmpeg; movie pipes into `sw/fbfeed`, runs in its own session, and any
  later draw stops it). File args are a bare name inside `/home/ebaz/{img,movies}` —
  no slashes, since the port is on the network. `/surface/<n>/save` dumps a PPM for
  debugging. Every op is also a plain C entry point, for scripting or a future GPIO poller.
- **Framebuffer geometry trap**: hdmi2 slot pitch = DEMO_MAX_FRAME (1920·1080·4 ≈
  8.29 MB, disp0=slots 0-1, disp1=slots 2-3) but dtsi fb0 = 1280×2160 = 3×720p at
  3.69 MB pitch — fb0 rows 720+ land mid-slot-0 (rows 1620+ spill into disp0 slot 1),
  NOT in a second frame, and never reach disp1 at 0x08FD_2000 (fb0 ends at 0x08A8_C000).
  Unify in one memory_map.h (keep 1080p pitch, 6 slots for 3 displays, fb0 = slot 0 only)
  — done for sw/ in `sw/lib/dz_hw.h`. Needs the 128 MB reservation on the board (see
  Device tree: 96 MB on the board since Oct 24; 128 MB is rejected).
- MEASURED Oct 2026: slot WRITES via /dev/fb0 ≈ 630 MB/s and via /dev/mem ≈ 660 MB/s (not
  slow); fbfeed through a pipe ≈ 25 fps @720p (pipe-limited); ffmpeg mpeg4 720p: decode
  36 fps, +bgra 20 fps, +uyvy422 6 fps. ffmpeg's yuv→rgb has no ARM fast path: debazd
  /movie now pipes yuv420p into `fbfeed -y` (NEON, sw/lib/dz_yuv.c, BT.709 default):
  two 720p movies at once 12.5 fps each (was 7). Decode is now the limit. A PL YUV→RGB
  converter was considered: needs packed 4:2:2 (ffmpeg's packing is too slow), BRAM 96%
  and DSP 91% used — only a LUT version in the AXIS (FCLK2) domain would fit.
- Video painter (Oct 2026, sw/lib/dz_draw.c, ex-oscdraw): + brush (soft stamp), stroke,
  line, fade (NEON, fused with present), blend normal/add/lighten/multiply, grab (copy a
  slot, e.g. capture 4, into the paint buffer), peek. Light painting with trails: 35 fps
  idle, 16 fps with a movie on the other display (fade is DDR-bandwidth bound). Demo +
  OSC example: sw/tools/osc_paint_demo.py. Host tests via peek in sw/tools/selftest.sh.
- debazd Oct 24 additions (sw/README.md): 12 slots (11 = black), vsync = VTC ISR bit 13
  (W1C; 60.03 Hz; the display VDMA SR bit 12 is equally exact — vsync_probe uses that one
  so it does not steal debazd's bit), real-time vsync thread applies /disp show/blank/seq
  right after vsync (frame-exact: 30 Hz strobe, 60 fps 5-slot flipbook verified by
  per-frame sampling), lfo.c (16 LFOs, field or "/msg $0 $f1" template targets, every k),
  sprites (dz_sprite.c), text (dz_text.c: Terminus-derived pixel font OFL + stb_truetype),
  transforms (dz_xform.c: double buffer + row-wise present, 22-29 ms full frame idle).
  dzctl: getopt "+" so negative values after the /address work.
- **Bring-up after a reboot (Oct 29 2026): `sudo sh /home/ebaz/bin/dzstart.sh`**
  (sw/tools/dzstart.sh; config /home/ebaz/dzstart.conf: BITSTREAM, HDMI2_ARGS,
  WEB): plreload of the dev bitstream (hdmi2, debazd, mixer setup) + dzweb as
  ebaz (setpriv: `su` kills it at session end; remove the old /tmp/dzweb.log
  first, root may not write ebaz's file in sticky /tmp), then checks; runs
  itself detached (setsid), log /tmp/dzstart.log; `-n` = no PL load. The Oct 28
  card starts NONE of the software at boot, and the installed debazd needs the
  dev bitstream (osc map: DDS 1 at 0x43D0_4000 is a bus error on the boot PL).
  Nov 1: the boot setup (mixer + sync delays) is `sw/tools/dzsetup.sh` (plreload
  and dzstart run it; dzstart only when it started hdmi2 itself = fresh PL);
  config fallback /etc/debaz/dzstart.conf (image); BITSTREAM empty = no PL load
  (BOOT.BIN's bitstream); programs from $DZ_BIN, /home/ebaz/bin, else /usr/bin.
- **Services + memory (Nov 19 2026, sw/README.md "Services, restart and
  memory"):** units debaz-video (hdmi2), debazd (Restart=always,
  WatchdogSec=15, OOMScoreAdjust=-800, stop kills its movies), dzweb (as
  ebaz); `tools/dzrun.sh` = their command; dzstart/plreload start units when
  `debazd.service` exists (else the old setsid way). Logs:
  `journalctl -u debazd` (NOT /tmp/debazd.log any more on such a card).
  debazd/resume.c: state autosave /run/debaz/autosave.bin every 5 s; a
  restart resumes show + cue + state; /run/debaz/fresh (PL at reset) = no
  resume + dzsetup in ExecStartPost. Install debazd with `mv` (cp over the
  running file: "Text file busy"), then `sudo systemctl restart debazd`
  (no dzstate needed: it resumes). ON .236 (Nov 19, by hand: units in
  /etc/systemd/system, dzrun.sh in /usr/bin; hdmi2 still runs outside its
  unit until the next /video/mode or boot). Hardware watchdog config
  prepared (tools/image/debaz-watchdog.conf), NOT enabled anywhere. Memory:
  clean paint buffers freed (60 s idle / RAM < 48 MB) and rebuilt from the
  slot; saves in-process (PNG libpng / JPG TurboJPEG); movie start guard.
  Cut flashes fixed: `/disp/<d>/source show` ends a sequence; cue media
  gate (switches wait for the pixel thread's media jobs, max 3 s). Show
  bundles: Cues tab Download/Upload (dzweb /shows/<name>.json, /show/import).
  Slit scan (Nov 19, ROADMAP §18, debazd/slit.c, /slit/<d>/...: row, col,
  scan, scanv, tiles, waterfall via disp_slot_scroll; tested on .236).
  Persistent files: only on /data (DEBAZDATA): /data/shows,
  /data/debaz/dzstart.conf (old /home/ebaz/dzstart.conf still read, copied
  once); the root fs goes read-only later (ROADMAP §10 inventory). Text:
  lib/dz_text.c text_norm (\n \t \\, controls dropped; same rules in the
  Paint preview, paint.js normText; Paint text box = textarea).
- **Lua scripts (Nov 20 2026, ON .236):** `sw/dzlua/` (dzlua: LuaJIT by
  dlopen of the image's libluajit-5.1.so.2.1.0, no headers; drawing in C,
  API in prelude.lua built in by .incbin, exported to the FFI with
  -rdynamic) + `sw/debazd/lua.c` (`/lua/<s>/start|run|stop|p/<key>|status|log`,
  pixel thread; `dz_draw_claim_hook` in dz_draw_movie_stop stops a script
  when anything else takes the slot; on that path NO dz_draw_adopt: the
  draw's get() has just built the buffer it writes). Scripts in
  /media/debaz/scripts (dzweb kind "scripts"). Web: Console tab, Lua.
  Nov 20: `osc()`/`osc_get()` (prelude: FFI UDP to 127.0.0.1:9000),
  `audio` = react.c via /dev/shm/dzreact (lib/dz_react_shm.h; ⚠️ the
  prelude repeats the struct: change both + the version), MIDI by FFI on
  ALSA raw MIDI (VirMIDI card 1; no fluidsynth in the image), web editor
  highlighting + lint (vendored www/luaparse.js) + reference
  (www/luaapi.js = the prelude API as data: keep in step).
  ⚠️ debazd memory (Nov 20): main() sets mallopt(M_MMAP_THRESHOLD, 1 MB):
  without it freed 5-8 MB paint buffers stayed resident (glibc's rising
  threshold), RAM ran out, paint buffers / ASCII were refused. Do not remove.
  MIDI synth (Nov 20): fluidsynth (bbappend: no PulseAudio) + recipe
  debaz-soundfonts in debaz-sw RDEPENDS; `sudo dzsynth.sh start [out]`;
  quick deploy of built packages to a RUNNING unit without an image:
  `sh sw/tools/pkgpush.sh pkg...` (laptop; rpm2cpio on the build machine,
  never unpacks "." over /; lists in /var/lib/debaz-pkgpush).
  Cached slots (Nov 20, EXPERIMENT, ROADMAP §19 step 5): kernel module
  dzmem (recipes-modules/dzmem, not in the image; sw/include/dzmem.h,
  sw/tools/dzmemtest) maps the slot region WB/WT/WC/UC + SYNC by range.
  ⚠️ Never call outer_flush_all() from a module (BUG_ON irqs on: oopsed).
  libdz uses it when loaded (sw/README.md "Cached slot memory"): dz_slot()
  = WT (writers unchanged, no clean), dz_slot_rd() = WB READ ONLY (all
  slot reads; never write through it), capture slot uncached, fbfeed -d
  /dev/dzmem; DZ_DZMEM=0 = old path (use it for A/B: rmmod fails while
  debazd holds the device). A/B: grab -18 %, rect splat 3x, rest equal;
  USB-captured output clean. Part 2 (debazd paint buffer = dz_slot_wb(),
  present = dz_slot_clean): RAM 24 MB -> 0, first draw 88 -> 0.7 ms; then
  .236 HUNG in a test with dirty write-back lines in a live slot that
  fbfeed wrote write-through. ⚠️ Never dirty write-back lines in a slot
  another mapping writes at the same time (now: no direct on live slots;
  untested after the hang, ROADMAP test backlog).
  ⚠️ (found after the hang) the Cortex-A9 L1 treats WRITE-THROUGH pages
  as NON-CACHEABLE (TRM 7.4.3): WT and WB mappings of one slot are NOT
  coherent (stale WB reads, lost writes), so the whole part 1 + part 2
  design is wrong. Target: one memory type per slot at a time (STILL = WB,
  STREAM / capture = WC, no WT), enforced by dzmem v2; problem statement +
  test plan with rules for trusted numbers: `sw/SLOTMEM.md`. Since Nov 21
  (T3/T4/T5 passed, user) the CACHED path is the DEFAULT on .236 and
  .137: dzmem v2 loads at boot (/etc/modules-load.d/dzmem.conf, set by
  hand; not in an image yet), guard=0; DZ_DZMEM=0 in debazd's
  environment = the old uncached path. MEASURED Nov 21
  (dzmemtest coh): every two-type mix loses writes (WB+WT 5 %, WB+WC,
  WT+WC); same-type pairs 0. dzmem v2 (guard, flush on last close,
  nocache slot 4, WT refused) + libdz v2 (one mapping per slot, WC by
  default, dz_slot_cache() swaps WB in place with MAP_FIXED; libdz needs
  module v2, else /dev/mem) are BUILT; board tests in SLOTMEM.md section 7.
  sw/README.md "Lua scripts into a slot" (API, costs: DDR bound, trails()).
- **Shared slots (Nov 20 2026, ON .236, ROADMAP §19 / task 26):** a slot is
  LIVE while a movie plays there, it is the capture slot, or a script runs
  there (dz_draw_live_hook = lua.c). Bounded ops SPLAT (dz_draw.c SPLAT
  macro: rectangle read into a buffer with origin ox/oy = rd redirect in
  get(), dz_draw_movie_stop is a no-op for it); text/shapes/sprites use
  dz_surf_splat_area (full-size malloc, only the box read; lazy pages);
  get() on a live slot re-reads once per OSC message (surf.job) and
  dz_draw_job_end (after every pixel message + frame tick) frees those
  buffers. Unbounded ops still take over. ⚠️ Any new bounded op must get a
  SPLAT guard as its FIRST line (before get(): get() on a live slot reads
  the whole slot, 80-200 ms). dzlua -l = layer mode (NEON run scan, black
  = transparent), grab(). NEXT: the cached-slot experiment (u-dma-buf) on
  the build machine; fbfeed overlay only as a cheap toggle (user).
- **Oct 29 2026 web/draw additions:** tab DDS (sw/dzweb/www/dds.js: patterns,
  step table, AWG draw panel; hover = OSC address), tab Wall (wall.js: crop
  tiles + exerciser that counts /event/video, PASS = 0 events); debazd
  `/dds/<n>/shift f` (LINESTEP only, LFO target "/dds/1/shift $f0");
  `/draw/<s>/text ... [angle]`, `/draw/<s>/ttf ... ["font"] [angle]` (rotated
  about the text centre, dz_text.c put_rotated); in-place transforms
  (rotozoom/scroll/mirror/wave/transform) grab the frame of a movie playing on
  the slot first. ⚠️ The Oct 28 image has NO TrueType fonts (/usr/share/fonts
  missing: /draw/<s>/ttf fails "file missing"). Nov 1: `sw/tools/pushfonts.sh
  -u ebaz@<host>` copies 9 free fonts + licences from the laptop's Debian
  packages to /usr/share/fonts/debaz (debaz-7130d5 has them; the image still
  needs a font package). TrueType text and ASCII chars fall back per
  character to DejaVuSans, FreeSerif, DroidSansFallbackFull (dz_text.c
  font_with; ✫ ✌ were missing in LiberationSans and the ASCII picture
  showed only " ." - the "." drawn as a square); `/files fonts` lists the
  fonts; ASCII card has a font picker; /ascii/<d>/status ends i:drawn
  i:chars.
- **dzmosh (Oct 30 2026; ON THE BOARD Nov 1, debaz-7130d5):** MPEG-4 Part 2
  movies (what mkmedia makes) now play as ffmpeg `-c:v copy -f m4v` -> `dzmosh`
  (paces at the file's rate, so no -re; FIFO `/tmp/dzmosh.<slot>`) -> ffmpeg
  decode (`-use_wallclock_as_timestamps 1 -vsync passthrough`, loglevel fatal:
  corrupt = one error line per frame) -> fbfeed; other codecs use the old
  one-ffmpeg path. OSC `/movie/<s>/mosh N` (drop key frames, -1 = all),
  `bloom N` (-1 = hold), `corrupt p`, `pause [1|0]` (audio ffmpeg SIGSTOP/CONT).
  Board ffmpeg = stock Yocto 4.4-r0, --disable-gpl, no freetype/zmq/libcaca:
  m4v mux/demux, dump_extra, -vsync, -use_wallclock_as_timestamps all there
  (drawtext and zmq filters are NOT). Measured Nov 1: a 24 fps 720p movie at
  23 fps through the chain (copy ffmpeg 5 % CPU, dzmosh 5 %, decoder 130 %,
  fbfeed 30 %); mosh/bloom/smear/corrupt/pause all work; pause = audio PCM
  XRUN, resumes by itself. A stop logs one harmless "Broken pipe" line. Scrub/seek/ff are NOT
  planned (user, Oct 30): render it into the media or use an HDMI source.
  `/movie/<s>/fx` = state for cues. Web: Media tab "Datamosh" card (movfx.js).
- **Movie filters (Nov 1 2026, on the board):** board ffmpeg 4.4 filter speed
  at 720p (decode alone 60 fps): swapuv / random / shuffleframes ~59, hflip /
  chromashift / hue ~43, negate / lutyuv / noise ~36, tblend ~20, lagfun 10,
  tmix 6, colorchannelmixer 3, rgbashift 1; working at 640x360 does NOT pay
  (down + up scale alone = 22 fps); eq/boxblur missing (GPL). 96 audio
  filters + 13 visualizers (showcqt, showspectrum, showwaves, avectorscope..)
  are in; rubberband/LADSPA/LV2 not. `/movie/<s>/vf` / `/af` "preset|chain"
  (dz_draw.c filter_chain: strict character set, no file filters; a playing
  movie restarts). TRAILS / GHOST are done in fbfeed instead (NEON on the
  yuv420p frame, ~10 % of a core, live via FIFO /tmp/fbfeed.<slot>):
  `/movie/<s>/trails d` (luma max(new, old*d), colour from the winner),
  `/movie/<s>/ghost k`; `/movie/<s>/fx` ends f:trails f:ghost. Web: Media
  tab "Movie effects" card; choosing a video / audio effect opens a parameter
  dialog (sw/dzweb/www/fxdialog.js: ranges, defaults, chain builder; Apply =
  restart) or a custom chain. ffmpeg options that can change while running
  ("T" flag in `ffmpeg -h filter=x`): hue h/s/b, chromashift, scale w/h,
  lagfun decay, tblend mode/opacity, low/highpass f, acrusher, volume,
  atempo; NOT negate, noise, edgedetect, echo, chorus, flanger, phaser,
  tremolo, vibrato. LIVE (Nov 1 2026, on the board): the decoder reads the
  video from fd 3 (`-i /dev/fd/3`: a "pipe:" name would turn ffmpeg's command
  input off) and its stdin is the FIFO /tmp/ffv.<slot> (`0<>`: read-write,
  never blocks / EOF); the audio ffmpeg has /tmp/ffa.<slot> (no -nostdin).
  `/movie/<s>/vf|af/<filter>/<option> v` -> ffmpeg's "c<filter> -1 <opt>
  <val>"; ffmpeg reads stdin only every 100 ms, so debazd queues (latest value
  per option, one line per 110 ms, dz_draw_movie_tick) and also writes the
  value into the stored chain. Those ffmpegs' stderr goes to /dev/null (a
  reply line per command). Proof on the board: "q" into each FIFO quit it.
  Web: ⚙ next to each effect list = the running effect's dialog, ● sliders
  act live.
- **ASCII picture (Oct 30 2026, host-tested only):** `sw/debazd/ascii.c`,
  `/ascii/<d>/run src` draws slot src as text into slot d each k frames;
  modes ascii (pixel font), shade/braille/half (drawn, no font), chars
  (any UTF-8 via TrueType: ttf text is UTF-8 since Oct 30); `/status` =
  all settings + ms per frame. Nov 1: only CHANGED cells are drawn and
  copied (key per cell, colours rounded to 32 steps, full redraw every 120
  frames / after a setting); 4 uncached reads per cell (8 braille/half,
  ~200 ns each). A9, still source: 160 cols 9 ms, 80 cols 2.5, 40 cols 1,
  braille 160 17 (the first full-frame version: 22-44 ms). Next to a movie
  the wall time varies a lot (both cores decode). Main loop: blocks OSC
  while it draws.
  ASCII never draws into a slot with a movie: /run is refused there, and a
  movie started on the target stops the ASCII run (dz_surf() stops movies).
- **Spawn race FIXED (Nov 1 2026, hung debazd on the board):** a movie stop
  right after a start sent kill(-pid) before the child's setsid() (no group
  yet: ESRCH), then waitpid(pid) waited for a movie that kept running ->
  debazd blocked in do_wait, no OSC replies. Now dz_spawn() (dz_draw.c, also
  used by sound.c) returns only after the child's exec (CLOEXEC pipe), and
  dz_kill_group() falls back to the pid. Diagnose such hangs:
  /proc/<debazd>/task/*/wchan + /proc/<pid>/syscall (wait4 arg0 = the pid).
  Recover: SIGTERM the PIPE'S dzmosh by plain PID (`sudo /bin/kill -s TERM
  <pid>`); never `sudo kill -TERM -<pgid>` on the board: procps kill hit the
  ssh session instead. Effects tab: "Cross-fade (HDMI_1)" card first. Web: Media
  tab "ASCII" card.
- **Audio reactivity (Nov 1 2026, on the board):** `sw/debazd/react.c`, one
  analyser per frame before the LFOs. `/audio/react/source capture` =
  `arecord hw:DEBAZ,2` -> FIFO /tmp/dzreact.fifo (O_RDWR, 256 KB pipe), our
  own radix-2 real FFT (`/audio/react/fft 256|512|1024`, default 1024 = 47
  Hz bins); `peak` = the PL hdmi_rx peak meter (toggle RX_CTRL[1] clears
  it; level/peak only, no ALSA). Features level peak bass low mid high air
  flux beat band0..15 (full-scale sine = 1; laptop audio measured ~0.1-0.3,
  so LFO gain 4-8). LFO shape `audio`: `/lfo/<n>/audio <feature>` (also
  selects the shape; the state dump emits it BEFORE shape), gain, attack,
  release. `/dds/<n>/scope gain [h|v|keep]`: newest 2048 samples into the
  AWG table each frame (bars 1 awg / hbars 1 awg; visible only with the
  osc layer gains up). Measured: FFT 512 = 73 us (plain C; libavcodec
  av_rdft NEON 28 us, no FFTW in the image); debazd 3.6 % with capture
  analysis, 9 % with the scope (2048 uncached writes per frame). LFO
  `gain 0` = auto (feature / its recent peak, halves in 10 s). Scope
  channel per DDS: `/dds/<n>/scope gain mode sum|l|r`, `/scope/gain|mode|
  channel` (L, R and (L+R)/2 rings in react.c). The capture PCM has ONE
  owner: `/audio/rec` calls react_hold (react stops its arecord, status
  "held: recording", resumes after); before each start react reads
  /proc/asound/DEBAZ/pcm2c/sub0/status and reports "busy: <pid> <name>"
  (retry 2 s). `/audio/react` ends with s:status. Web: DDS tab audio-scope
  cards + source/status; Oscillators tab audio row. Host tests:
  DZ_REACT_CMD = tone generator, a fake arecord in PATH (hand-over).
  Movie-audio source (Nov 4, branch spawn-worker, ON THE BOARD): the audio
  ffmpeg has a 3rd output `-f s16le pipe:3` into FIFO /tmp/dzmaudio.<slot>
  (after /af); react.c drains all slots every frame (else the sound stops);
  `/audio/react/source movie`, auto = movie first, then HDMI_2. Verified:
  -6 dBFS tones -> level 0.353, peak 0.498; HDMI out 48 kHz with the tap.
  Movie audio 4 (I2S) blocks ALL outputs of the audio ffmpeg while the I2S
  master does not run. Since Nov 4 dz_spawn closes fds 3+ in every child
  (a movie that outlived debazd held debazd.lock: the next start failed).
  Nov 2: scope source `fft` (log Hz, 60 dB) / `fftlin` of L, R or sum
  (react_spectrum, one FFT per channel and frame), mode `free` (awg, no
  reset, PINC stays), `/dds/<n>/scope/skew` (h: LINESTEP; v: PINC +
  LINESTEP, negative = table written backwards), `/seam mirror|fade`,
  `/trigger` (RING 4096), `/smooth`, `/table` readback. Tested on the board
  with DZ_REACT_CMD = an ffmpeg lavfi tone (440 L, 1800 R): peaks at the
  computed entries, registers as computed. CPU: off 4 %, fft 13 %, two
  channels fft 22 %.
- **Image sequences (ROADMAP.md section 16, task 18; WORKS on the board
  Nov 1 2026):** `debazd/anim.c` (`/anim/<d>/play name [fps]`, ring slots
  5-8 / 9 10 1 3, vsync flips, both displays at once), `lib/dz_img.c`
  (TurboJPEG/libpng dlopen, JPEG encoder), `/anim/save <folder>
  [slot|capture|disp0|disp1]` + `/anim/undo` (web Paint "Save frame"),
  Media tab player card, timing sheet (hold on save, `/anim/sheet[/put]`,
  web editor), Paint tab Live/Batch + undo, colour picker, paint bucket
  `/draw/<s>/flood`, onion skin `/anim/<d>/onion`, web folder upload (dzweb
  `/media/anim/<folder>/<file>`), `/anim/delete`, `mkmedia -A`; ⚠️ snap
  Chromium (headless tests) cannot read /tmp: put upload test files in
  $HOME; test folders on the board /media/debaz/anim/
  {clip46,pan250,grain550,long1000,grain1000}. ⚠️ dz_slot() parses /proc/iomem per call:
  cache its pointer. Measurements:
  measured TurboJPEG (dlopen libturbojpeg.so.0, decode straight into a
  slot): 720p 31 ms at 46 KB, 63 ms at 250 KB, 110 ms at 550 KB per frame
  (decode time follows the FILE size); 2 cores scale (30 / 62 fps idle);
  ffmpeg image2 2.8 fps, PNG 3-7 fps, today's /draw/img 0.8-1.7 s. SD card
  10-11 MB/s. The exFAT media partition is noexec (test binaries go to
  /home/ebaz). Test files in /media/debaz/bench/. Recipe debaz-sw
  RDEPENDS libturbojpeg + libpng (Oct 28 card: no libpng).
- **Single-value OSC setters (Nov 1 2026; for LFO targets, scripts, cues):**
  `/disp/<d>/crop/x|y i`, `/fx/hue/deg f` + `/fx/hue/gain f` (+ `/fx/hue` query;
  `/fx/hue deg` without gain now KEEPS the last gain, was 1.0), `/fx/key/tol i`
  (+ `/fx/key/color` without tol keeps the last tol; query with no args),
  `/fx/matrix/<out><in> f` (r|g|b; the row normalisation still applies with
  wrap off), `/lfo/<n>/min|max f`, `/dds/<n>/count|cols|rows` (re-apply the
  last bars/hbars/slant/checker; `/dds/<n>/pattern` -> its parameters). Web:
  every control's hover text shows its OSC message (Paint: the draw message
  the setting goes into).
- **Cues / transitions (plan ROADMAP.md section 15, Oct 30 2026):** step 1 =
  `sw/debazd/trans.c`: field ramps in the frame tick (before the LFOs),
  `/fx/xfade t [s] [smooth]` (HDMI_1 own <-> HDMI_0 output, own + feedback
  = G exactly per lane: one paired ramp, never 256 = wrap), `/trans/field`,
  `/trans/stop`, `/trans/status`. On the board Nov 1. Plan REVISED Nov 1:
  keyframe + delta cues with tracking (a scene starts with a keyframe; a
  keyframe holds ALL targets); state = flat list of single-value OSC
  targets from one state_dump(); ROADMAP.md section 15 data model + steps.
  Step 2 DONE on the board (sw/debazd/state.c): `/state` dump (~467
  targets), `/state/snap|recall|diff [name]`; recall < 60 ms. Step 3 DONE
  on the board (sw/debazd/cue.c): `/cue/record <scene> <n> keyframe|delta
  [name]`, `/cue/go`, `/next`, `/back`, `/list`, `/get`, `/resolve`,
  `/scene/...`, `/show/new|save|load|list` (JSON in /data/shows). A cue go
  changes only what differs; filter chains that differ only in live options
  switch without a movie restart. Step 4 DONE on the board: transitions
  cut | fade | dip per cue (`/cue/fade <scene> <n> secs [smooth] [dip]`, or
  given in /cue/go | next), `/cue/stop`. The web Cues tab (step 5) is next.
  LFOs are free running (decided): cues set them up / on / off, they may
  compete with fades. Tracked state added (pause, audio players + sources,
  fan PWM incl. software, /fx/wrap, auto flags): ~477 targets. A cue go
  4.8-6.2 ms (hash index; was 30-58 ms), debazd 4-7 % CPU. ALL replies to
  one packet are OSC bundles now (a dump as single datagrams lost ~15 %).
  sw/Makefile: a debazd/*.h change now rebuilds debazd (it did not).
  Step 5 DONE (Nov 1): show FOLDERS /data/shows/<show>/{show.json,
  baseline.json, looks/*.json}, looks by reference, decimal cue numbers,
  record into the cue only, `/look/save|update|apply|list|get|delete`,
  `/cue/look <scene> <n> add|remove <look>`, `/cue/move`, `/show/check`,
  `/show/reload`, `/show/baseline`, mtime guard ("force"); key = address for
  every target; fixed apply order by kind (state.c rank_of). Web tab Cues.
  Headless-Chromium screenshots of tabs that list things: use real time over
  CDP (scratchpad cdpshot.mjs pattern: --remote-debugging-port, Page.navigate,
  wait, captureScreenshot), not --virtual-time-budget (lists come back
  empty); the snap Chromium ignores kill: close it with CDP Browser.close.
- **Edge tests (Nov 22 2026): `sw/tools/bench/stress/edge.py all`** (~7 min,
  laptop; sw/README.md "Edge-case and stress tests"). First run found +
  fixed: OSC bundle negative size = debazd crash (32-bit wrap in
  lib/dz_osc.c, all OSC programs), NaN/inf stored by many handlers (now
  refused at debazd handle() + dzaudio), 12-movie burst = OOM storm + no
  ssh for 1 min (pending-claim guard), writes to black slot 11, dzaudio
  restart lost stream routes, dzweb locked by idle connections. Run it
  after parser / dispatch / slot changes. Burn-in (stress.sh) is not the
  point (user): edge cases are.
- **`cat /run/debaz/status` (Nov 22 2026, debazd/status.c):** what runs now
  (slot writers, displays, running LFOs, cue, audio, load), rewritten 1/s;
  OSC `/status`, dzweb `GET /status`. Check it before assuming a board is
  idle (fuzz / tests leave ASCII runs, LFOs, movies behind). A new module
  that runs things: add a *_status_lines() (sline()).
- **Field lookup + fast LFOs (Nov 22 2026):** exact field addresses go
  through a hash (debazd.c do_fields; Lua burst 4.7k -> 18.7k msg/s, 0
  drops); `/lfo/<n>/fast 1` + `/lfo/fastrate` = a SCHED_FIFO thread writes
  field targets at up to 4 kHz (lfo.c, one recursive lock over L[]).
- **dzweb (Oct 24, sw/README.md "Web app")**: board-side HTTP + WebSocket→UDP OSC bridge
  (port 8080, runs as ebaz, pages in /home/ebaz/www, `make install` copies them). One UDP
  socket per browser; WS frame = OSC packet. `/units` = LAN /info broadcast, dedupe by MAC
  (all boards share MAC 00:0a:35:00:1e:53 today → only one shows until MACs are unique).
  debazd gained `/fields` and `/files` list queries for it; the UI builds Effects from
  /fields. Not started by debazarosit.sh yet. Media transfer = dzweb HTTP `/media`
  (GET list/file, PUT raw-body upload → .part + rename, DELETE; CORS for other units;
  64 MB disk reserve; nonblocking chunks in the poll loop). Board root fs: 3.8 GB, ~310 MB free. Headless-Chromium testing: `--virtual-time-budget`
  fakes timers (collect timeouts fire early → empty tabs); drive Chromium over CDP instead.
- After a reboot WITHOUT debazarosit.sh the mixer is all mode 0 → HDMI_0 output BLACK
  (the colour matrix multiplies by 0). Apply the mixer setup (debaz-start.sh / onlySetup.sh).
- "ffmpeg -f fbdev /dev/fb0 doesn't work after running the C code" = ROUTING: hdmi2 'a'
  (or /disp/0/capture) parks display 0 on the capture slot, so ffmpeg's slot 0 is not
  shown. `dzctl /disp/0/home` fixes it.
- Coherence between ffmpeg (fbdev WC), C code (/dev/mem uncached), VDMA (DDR direct)
  is inherent — but uncached A9 reads are slow: benchmark before promising
  full-frame 30 fps CPU processing; slow generative layer + PL data plane is the fit.
  Tear-free flip already exists (write off-screen slot → DisplayChangeFrame park).
  VTC IRQ → UIO would give a clean wait-for-vsync primitive later.

## Known issues / future work (user's stated roadmap)
1. **Cleanup + documentation pass** without breaking the fragile Vivado project
   (READMEs are all SDR-era; legacy folders to prune/archive)
2. **Better driver C code** + proper PetaLinux kernel/DTS config (replace devmem pokes
   and /dev/mem mmap with UIO or real drivers; reserved-memory: 96 MB in the image
   dtsi (done Oct 2026; 128 MB is rejected by this U-Boot). Per-display
   simple-framebuffer nodes need the simplefb patch (see "Two independent
   framebuffers"); not done: debazd/fbfeed write the slots directly)
3. **Gateware stability/usage/timing**: feedback path unstable above ~35 MHz pixel clock
   (720p30 limit) — primary suspect is the BUFR single-region pixel clock (see Clocking)
   plus unregistered multiply chains;
   only HDMI_0 has the mixerMatrix (HDMI_1 uses simpler gain blocks — DSP budget:
   69/80 used, mixer alone = 45); frame-buffer-read IP experiment previously broke the
   build (be careful re-attempting)
4. **Resource budget** (impl_2, Jan 2026): slices 94% (binding), DSP 69/80, LUT 65%,
   FF 54% (19.2k: v_tc ×2 ≈ 6.5k, mixer reg file ≈ 4k incl. a redundant duplicate
   output-register stage on the same clock — REMOVED Oct 26 2026, VDMA ×2 ≈ 2.8k), BRAM 55%. Savings queue:
   shared VTC (above); the dead SDR clock tree (`PS/clk_wiz_128M` etc.) is NOT in
   the Tcl BD any more (only `DivideBy4_25MHz` = ethernet PHY clock on U18 is left;
   FCLK1 64 MHz is unused); the three VDMA memory interconnects lost their
   packet data FIFO + register slice (Oct 27 2026, build `fan`: the VDMA line
   buffers / S2MM store-and-forward and the HP FIFOs do that job); slim mixer register file;
   GPIO consolidation DONE Oct 29 2026 (dz_regs, build regs3: −226 LUT, −733 FF,
   3 crossbar ports, addresses unchanged; ROADMAP.md section 14).
   Slices are limited by CONTROL SETS, not LUTs (Oct 29 2026, build osc: 1012
   sets, 639 with <= 9 regs; slices 100 % at LUT 78 % / FF 58 %): the mixer
   register file has a write enable per byte = ~252 sets, 532 slices at 4.0
   regs/slice; word-only writes would free ~260 slices (ROADMAP.md section 14).
   Synthesis AreaOptimized_high frees ~950 LUT but no slices (tested).
   Do NOT trim VDMA fstores (third-port constraint). DSP relief = time-multiplexed
   mixer MACs at 2× pixel clock (45→~23 DSPs, also fixes timing ceiling).

## Build facts
- Vivado 2022.2, part XC7Z010 (EBAZ4205), top `ebaz4205_wrapper`, pblock constraint on SLR0
- Constraints: `hw/xdc/ebaz4205.xdc` (TMDS pins for two
  DVI ports on adapter PCB, HPD/CEC, ethernet GMII, LED W13, 25 MHz clk U18)
- PetaLinux: machine zynq-generic; build with
  `petalinux-config --get-hw-description=<Vivado dir>` then `petalinux-build`;
  package with `--fsbl zynq_fsbl.elf --fpga ebaz4205_wrapper.bit --u-boot`
- XSA snapshots at repo root and in `Vivado/`; latest-good checkpoint
  `Vivado/checkpoint_20250916.dcp` and `debaz4205_wrapper_20250916.xsa`
