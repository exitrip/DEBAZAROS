# DEBAZAROS roadmap (written 2026-10-19)

Goal: move the bitstream changes from the one good bench setup into a
repeatable system, so that we can test new hardware. Do the PetaLinux
rebuild one time only, and prepare it for later bitstream variants.

Status words: TODO, DOING, PAUSED, DONE, BLOCKED. Reordered 2026-11-02:
open work first, finished work at the end.

## Contents

Open (first, in this order):
- Hardware test backlog (audit 2026-11-02)
- User I/O: buttons and the P1 GPIO header
- Fleet: 2-12+ units on a LAN
- 4. PetaLinux rebuild (overlay support still open)
- 6. Hardware daemon
- 8. Variants
- 9. Display views: crop, pan, zoom, split
- 10. SD card image and software deploy
- 11. Audio, extra I/O, PL resources, 1080p

Finished (at the end, under "Finished work"):
- 1. HDMI input hot-plug
- 2. Vivado project as Tcl
- 5. C code without Vitis
- 12. Mixer video functions
- 13. Linux audio: the ALSA card
- 14. DDS pattern engine `dz_osc` (+ section 14's resource notes, for task 22)
- 15. Cues, scenes and shows
- 16. Image sequences
- 17. Signed mixer gains, global pixel clock, DSP48 registers (open items -> tasks 21, 22)

Section numbers are fixed labels (CLAUDE.md, the READMEs and code comments
refer to "section 14" etc.): open sections come first, finished sections
last, so the numbers are not in order. Sections 3 and 7 were never written.

## Test backlog (one list, consolidated 2026-11-20)

What is built but not yet exercised by hand. Bench board .236 (debaz-7130d5,
HEAD software by hand). Tick an item with the date when it passes; add new
untested work here, not in other sections.

- [ ] Read-only root, image `debazaros-20261130-ro` (2026-11-30). 2026-12-02,
  card in a new unit, debaz-14ba89 = 10.42.0.27 (boot watched on the UART
  by the user): PASSED / ro root, write refused, /var/lib tmpfs copy, /data
  + /media rw, MAC 0a:4f:4f:14:ba:89 from the CID, machine-id + 3 ssh host
  keys, passthrough show + 73 sigils seeded, all units active, no failed
  unit; dzroot rw -> write -> ro works with debazd running. Network: ping
  1400 B 0.63 ms avg / 0 loss; TCP 94 Mb/s both ways (line rate, PHY is
  100 Mb), board 89 % idle while receiving; OSC /ping 0.40 ms median, p99
  0.59, 0/200 lost; /state 49 KB in 5 ms; field writes 15k msg/s (51 of
  45000 dropped), /ping 5k/s 0 lost; LFO setters capped at ~2100 msg/s:
  NOT the journal line per message (removed anyway: only on/target log) but
  lfo.c dispatch = 16 x 28 snprintf + OSC pattern matches per message. FIXED
  2026-12-02: literal /lfo/<n>/<op> parsed directly (patterns keep the
  loop; sim: wildcards, query, bad addresses unchanged, make test passes);
  ON .27: 10k msg/s, 0 drops; an unpaced 230k msg/s flood = eth0 rx errors
  (MAC overrun) + socket drops, no harm; dzweb: / 20 ms, upload 20 MB to
  /media 5.2 MB/s (SD write), download 11.7 MB/s (line), identical, delete
  ok. Found: debaz-firstboot raced the nofail /data mount on later boots
  ("mount /data failed: already mounted") -> unit After=data.mount
  media-debaz.mount (2026-12-02, next image). Reboot (user, 2026-12-02):
  same DHCP address, MAC, machine-id 809c0142, and the ssh host keys offered
  = the files on the ro root (ED25519 SHA256:TUHQX4nk9i5Z...): PASSED. Note:
  no RTC and the timesync clock file is in the tmpfs /var/lib, so every boot
  starts at the build date (2021-11-19) until NTP (early files get 2021
  times; harmless today; fix = the clock file on /data). make install
  against the ro root (2026-12-02): PASSED after a fix: hdmi2's install
  step wrote /home/ebaz/bin BEFORE the dzroot rw line -> dzroot rw is now
  the first step of `make install` (and in hdmi2/Makefile). .27 now has a
  dev copy in /home/ebaz/{bin,www} (newer debazd with the LFO fix) and its
  root stays rw until the next boot. Power cut (user, 2026-12-02): two
  movies uploaded in the web UI, both playing, power cut, boot: PASSED. /
  was RW at the cut (after make install): kernel journal recovery, fsck
  clean, ro again; /data journal recovered, clean; media exFAT dirty but
  fsck.exfat -n: no errors; /boot vfat dirty bit only (fsck.vfat -n); both
  movies md5-identical to board-media/movies/. All units active. Second
  cut, / read-only from boot + /boot remounted ro by hand, both movies
  playing: PASSED, / needed NO journal recovery (fsck clean), /data
  recovered, movies identical. /boot READ-ONLY (user: very important,
  2026-12-02): debaz-firstboot step 4 sets ro on / AND /boot, dzroot.sh
  acts on both, debaz-mac.sh -w remounts / and /boot for its writes (tested
  on .27 with the same MAC: both ro after, no FAT dirty bit). Installed on
  .27 by hand (/usr/sbin/debaz-firstboot.sh, debaz-mac.sh, /usr/bin/dzroot.sh
  + dev copies), fstab both ro, the old FAT dirty bit cleared (fsck.vfat -a).
  OPEN: a power cut with /boot ro from boot (dirty bit must stay clear);
  the exFAT media partition is rw by design, so a cut always leaves its
  dirty flag (fsck.exfat -n: no errors both times; no checker at boot).
  Original item:
  card: first boot writable (partitions, machine-id, ssh keys, MAC reboot),
  second boot `/` ro (`dzroot.sh` status; /var/lib a tmpfs copy); same
  hostname, ssh host key and DHCP address at the 3rd boot; debazd, dzweb,
  cues, uploads, Lua scripts, dzaudio, movies work; `make install` from the
  laptop (remount rw); power cut during playback, then boot (no fsck
  trouble). Only tested: the fstab step on the laptop, dzroot.sh on .137.
- [ ] Image `debazaros-20261123-sigils` first boot (2026-11-23): sigils
  copied once into /media/debaz/img (73 sigil-*.png, marker
  /media/debaz/.debaz-sigils; a second boot copies nothing), show
  passthrough in /data/shows; `/show/load passthrough` + `/cue/go main 1`
  with a movie in slot 0 and 2: both outputs show the movie as rendered
  (the show itself passed on .236, by OSC readback only, not by eye).
- [ ] LFO step editor lengths drag (2026-11-23, www/lfo.js minLen): the
  bottom of a drag = the shortest step (1 frame / 1 fast tick / 1 clock
  step), never 0; the "shortest" readout follows clock, fast, rate and the
  board's frame rate. Playhead: board step <= 2 steps/s, own playhead
  <= 12, then 1 step/s (headless check on .236: 1/3/6/11/30 steps/s as
  planned). Flip button + values / lengths boxes (headless: board /state
  matches). Per-card Copy from LFO k (page only) + Update (headless:
  nothing sent before Update, board /state right after). Cards load from
  the board (`/state "/lfo/"` prefix filter, debazd): on connect / tab
  show / on-off mismatch / button (headless: a cue-like change followed,
  a 2nd load = 0 changed). On .236 / .137, not tried by hand.
- [ ] dzaudio (2026-11-21, sw/dzaudio): HEARD on both HDMI outputs?
  (tested only by status / tap / xrun counts on .137: no listening yet);
  `/mix/preset split` puts MIDI 1-8 / 9-16 on HDMI 0 / HDMI 1; reverb with
  `dzsynth.sh start 0,1 default.sf2 1`; a soak with movie video + synth.
  /mix in debazd's state / cues DONE 2026-11-22 (mix.c). Next: web mixer card.
- [ ] Edge-run fixes (2026-11-22, sw/README.md "Edge-case and stress
  tests"; edge.py all = 0 anomalies on .236; debazd / dzaudio / dzweb /
  dzctl / dzlua on .236 + .137): by hand with a live HDMI_2 input (the
  laptop HDMI was disconnected: capture under load NOT covered), and the
  web app in a real browser after the dzweb idle-eviction change.
- [ ] LFO step sequencer (2026-11-22, lfo.c + web LFO card; on .137 +
  .236; host tests + selftest pass, web editor checked headless on .236):
  by eye on a display: a bpm step clock on a field, smooth glide, a clock
  chain (3 against 4), every step firing a cue / an image per step, a
  1024-step string from the web text box, state recall in a cue.
- [ ] Movie audio + /audio/play INTO dzaudio (2026-11-22, stream inputs,
  lib/dz_ain.h; on .137 + .236): HEARD on .137 with dzaudio running
  (tested by counters only: stream s0 85-105 ms buffered, 0 short, 0
  dropped in 30 s; /audio/play tone via s13)? Lip sync acceptable (about
  +100 ms vs the direct path)? Two movies with sound at once; pause /
  resume; a dzaudio stop while a movie plays (the movie's ffmpeg then
  blocks on the full FIFO: restart the movie = direct path).
- [ ] Image `debazaros-20261121-dzaudio.wic.xz` (2026-11-21, not booted):
  burn a card; check first boot (partitions, example scripts in
  /media/debaz/scripts), `lsmod | grep dzmem` + debazd "slot memory dzmem
  v2", /usr/share/fonts/debaz (784 files), `SYNTH="1"` in
  /data/debaz/dzstart.conf -> dzaudio on HDMI 0 + 1 after boot, Lua
  midi-arp plays.

Done / settled on 2026-11-20 (user):
- [x] LED_RED (W14) works.
- [x] HDMI_1 audio out: heard in several configurations (all USB-dongle
  audio goes out of HDMI_1).
- XADC: every channel reads 0 = HARDWARE: VDDA needs a 1V8 supply (board
  rework). 2026-11-21: .137 (debaz-88d0e3) has the 1V8 rework and its XADC
  WORKS (Linux xadc driver, /sys/bus/iio/devices/iio:device0; 5 samples,
  load 1.1 = dzlua 70 % + debazd + dzaudio): die 69.3-69.6 C, VCCINT /
  VCCBRAM / VCCPINT 1.00-1.02 V, VCCAUX / VCCPAUX 1.80-1.81 V, VCCO_DDR
  1.50-1.52 V, VREFP 1.25 V, VREFN 5 mV (all nominal). debazd /stats
  temp_c and the web status chip show it already (no change needed).
  Alarm thresholds are all off (temp rising 4095, events disabled).
  OPEN: temperature at idle and under full load (0-85 C commercial part,
  no heat sink?); an over-temperature warning (IIO threshold event or a
  debazd check at ~80 C); rework the other boards.
  External XADC inputs (traced 2026-11-21: Vivado pin list + the unofficial
  EBAZ4205 KiCad + pcb/3xHDMI; the DATA headers are MIRRORED between the two
  schematics: EBAZ pin n = adapter pin n+1 (odd) / n-1 (even), checked
  against every XDC pin): VP/VN are tied to GND, VREFP = GNDADC by 0R =
  internal reference. Of the 16 VAUX pairs (bank 35) only 3 pairs have both
  balls routed on the EBAZ, and all go to the adapter: VAUX11 = K19 (P,
  HDMI1 DDC SCL, FPGA side of the Q4 shifter, R24 2K2 to 3V3, NOT in the
  design) + J19 (N, HDMI1 CEC, R5 27K to 3V3, driven by an xlconstant); VAUX4
  = J18 (HDMI1 HPD input) + H18 (HDMI0 CEC); the rest are TMDS. NO free pin
  takes ADC readings as is. Best candidate = VAUX11 (both functions unused):
  remove R24 + Q4 and R5 on the adapter, free K19/J19 in the BD/XDC,
  instantiate the XADC in the PL with VAUXP/N[11] (hard block, no slices;
  check that the PS-XADC / Linux driver still works next to it), DT
  xlnx,channels for vaux11; input 0-1 V (divider), J19 = signal ground.
  The unofficial schematic says XC7Z010-1CLG400I (industrial, Tj 100 C):
  check the chip marking.
  Second channel VAUX4 = J18 (P, HDMI1 HPD) + H18 (N, HDMI0 CEC): move HPD1
  to K18 (HDMI1 SDA line, MRCC): cut /HDMI1_HPD (all B.Cu, 25 mm, no via)
  between J8.5 and the Q8/R41 node, remove Q3 + R21, wire the Q8/R41 node
  to J8.12 (K18); remove R6 (27K on HDMI0 CEC). XDC: HDMI_HPD[1] -> K18
  (same GPIO bit). The headers are full (each: 2 x 5V, 3 x GND, 15
  signals, EBAZ pin 10 NC); lines with unused functions: H16/H17 (HDMI0
  DDC, MRCC), K18/K19 (HDMI1 DDC), H18/J19/R19 (CEC 0/1/2).
  ⚠️ HDMI0 cannot be a TMDS INPUT: its clock pins F19/F20 are
  IO_L15_DQS, not clock-capable (HDMI1 L16/L17 and HDMI2 N20/P20 are
  SRCC). A 2-input variant uses HDMI1 + HDMI2 as inputs, and an HDMI1
  input needs K18/K19 for its EDID and J18 for HPD: it conflicts with
  VAUX11 / VAUX4 unless HDMI1's DDC shifters are rewired to H16/H17.
- Fan ports / PL_KEY function select / events: DEFERRED (user), see the
  gateware group below.

Retest after the sprite / pixel-path changes, PASSED on .236 2026-11-20
(saved slots + pixel reads): solid / rect / outline / ellipse fills, slot
alpha 0.5, blend add + multiply (exact pixel values), bars; rotated ttf,
pixel text, star + polygon with a linear fill, rotated ellipse; ASCII into a
slot at alpha 0.5; splats on a playing movie (the movie keeps playing);
movie stop clean-up (ffmpeg, FIFOs, stats files gone), live vf option (hue
h); sprites at scale 1 .. 0.15 (smaller copies), 5 angles, alpha 0.4, a slot
with blend add, text / ttf / grab+key sprites, a sprite splat on a movie, a
sprite on an LFO target; cues + show save / load with sprite targets (go 6-7
ms); 300 brush strokes in a burst next to ASCII (30 fps held) and a movie (19
-> 16 fps during it); osc-control (osc_get, undo exact); slit scan / scanv /
tiles / waterfall. Not tried: a movie with loop 0 that ends by itself (stale
"load" line?).

Built 2026-11-19/20, tested only by readback, host tests or briefly:
- [ ] Cached slots (dzmem): the test plan is now `sw/SLOTMEM.md` section 5
  (T0-T6, fresh boot + serial console + bench mode, a correctness test
  must fail on a known-bad setup first). The old part 2 retest is
  CANCELLED: the WT + WB design is wrong on the A9 (WT = non-cacheable in
  L1). DONE Nov 21: T0-T5 passed (SLOTMEM.md section 7); cached path is
  the default on .236 and .137 (user). Open: T5 x2 per mode (movie fps
  -1?), T6 2 h soak, improvement 2, dzmem in the image.
- [ ] Crops outside the slot (task 27): only VDMA addresses were checked.
  Look at a monitor: crop y -360 (the slot before bleeds in), Wall tab
  "Centre" with a 640x480 movie, an LFO on /disp/0/crop/y (film strip), a
  cue with a negative crop.
- [ ] Lua `audio` with the HDMI_2 input (only movie audio tested):
  audio-scope wave / xy / spec with laptop stereo, audio-react beat on music.
- [ ] Lua MIDI with a real source (only VirMIDI loopback; no USB on the
  board: network MIDI or the UART add-on).
- [ ] Lua osc-control (undo), layer mode over a playing movie, grab-mosaic,
  the web lint / help / reference on a real script session.
- [ ] Slit modes beyond row / col: waterfall (scroll 1, next slot), scan,
  scanv, tiles, the capture as source, a slit inside a cue (speed fix
  2026-11-20: col 250 = 1.2 ms a frame).
- [ ] Sprites: grab from the capture, ttf + key, a sprite on an LFO target,
  the new Media Sprites card / Paint preview with own images; sprite-bounce.
- [ ] Services + resume (Nov 19): a debazd restart resumed (seen 2026-11-20);
  a cold boot that resumes a show: not tried. Hardware watchdog: prepared,
  NOT enabled (only with the user present).

Software never exercised by the user:
- [ ] Auto-follow + playlists (Nov 4, host-tested only): /cue/follow ...
  secs | end, /scene/loop, Media tab "Playlist -> scene".
- [ ] Cues / scenes / shows end to end (section 15): record, go / next /
  back, fades, dips, looks, show save / load / reload, a show at boot; show
  bundle download / upload, the cue media gate (Nov 19).
- [ ] Image sequences (section 16): Media player card, /anim/save from
  Paint, timing sheet, onion skin, folder upload.
- [ ] ASCII braille / half (pixel-pair sampling, 160+ columns), /ascii
  through a cue fade.
- [ ] Wall D0/D1 sliders following an LFO or a cue on the crop.
- [ ] /movie/<s>/stats + the Movie effects "load" line; the header /stats
  chip warn colour (tick > 25 ms).
- [ ] `sw/tools/dzstate.py load` with a movie / anim / audio player in the
  state; an unattended asciibench.py run.
- [ ] Datamosh and live ffmpeg options on the image's ffmpeg (worked on the
  bench board Nov 1).
- [ ] New video modes: 1280x1024, 1280x720 at 45 and 25 Hz.
- [ ] Fleet page (www/fleet.html) with several units.

Images and boot (next: the image revision):
- [ ] The newest image (Nov 19 "data") and the Nov 18 "modes" image have
  never booted from a card.
- [ ] Fresh card: second boot (firstboot does not repeat, MAC and media
  stay), capture PICTURE, media from scratch (web upload, mkmedia).
- [ ] Fallback bitstreams from /lib/firmware with plreload (`_sdly`,
  `_osc_epo`) and BITSTREAM= in the dzstart.conf.
- [ ] Boot without a network: the clock starts in 2021 (no RTC); show
  folders, logs and mtime guards then carry wrong dates.
- [ ] Not in any image yet: dzlua + LuaJIT scripts, shared slots, the
  /dev/shm audio feed, the slit / sprite / crop fixes of 2026-11-20.

Gateware in `_dsp`, simulated only or never confirmed on hardware
(DEFERRED by the user 2026-11-20):
- [ ] pl_io function select on PL_KEY0-5: I2C / SPI / UART on EMIO, the I2S
  master (needs the PetaLinux nodes: i2c0, spidev, ttyPS1).
- [ ] Events block `/ev/...` (0x43C6_1000) and its IRQ; PL_KEY4/5 (K17,
  E19) gave no events on 2026-10-28: OPEN.
- [ ] Fan ports J3/J5: inputs, opto outputs, vsync out, hardware PWM on J3
  (`/fan/3/pwm`), servo.

Known open defects (not tests): HDMI_1 wants a sync delay of ~8 (3-bit field,
task 21); HDMI_1 drop-outs without crop activity (cause open); the capture
wedge (avoid: CLAUDE.md).

## Order of work and dependencies

| # | Task | Depends on | Status |
| --- | --- | --- | --- |
| 3 | Capture robustness BD changes (resets, HPD, status bits) | 1, 2 | PAUSED (user, 2026-11-02): the capture AXI side still resets with the OUTPUT dynclk LOCKED; the fix (own reset, branch capture-reset) did not place reliably. The wedge is avoided in use (CLAUDE.md "Capture wedge: how to avoid it"). HPD and status bits: done earlier (/capture/replug, RX_SIZE, footprints) |
| 4 | XSA export + one PetaLinux rebuild with overlay support | 3 | DOING: the image HAS overlay support (OF_OVERLAY, OF_CONFIGFS, fpga-full region, fpgautil, uio_pdrv_genirq): `hw/dt/ebaz4205_2out1in.dtso` without `firmware-name`, applied via configfs on debaz-67b806 (2026-11-03) = 6 UIO nodes with their interrupts (after the fix `interrupt-parent = <&intc>`), debazd "vsync by interrupt". Open: apply it at boot / after plreload (one .dtbo per variant, in the image) |
| 6 | Hardware daemon (mixer, DDS, video out, capture) | 5; capture part needs 3 | DOING: debazd runs on the board (fields, routing, capture, events, drawing, LFOs, cues, audio reactivity, image sequences); frame-rate measurement fixed 2026-11-02 |
| 8 | Variants "3out/0in" and "1out/2in" (section 8) | 2, 4, 22 | TODO: needs room in the PL (slices 100 %) |
| 9 | Web control app (`sw/dzweb`: HTTP + WebSocket to OSC bridge, browser UI) | 6 | DOING: on the board, started by dzstart.sh (and by debaz.service in the next image); tabs for every daemon area; signed-mixer controls 2026-11-02 |
| 10 | Display views: crop, pan, zoom, split of live input or a movie (section 9) | 2 (gateware) | DOING: crops in software (`/disp/<d>/crop`, fixed 7680-byte pitch), frame-synced display VDMAs (build fs); video wall from a 1600x1200@30 input with 800x600 quarters WORKS 2026-10-28; open: the rest of section 9 |
| 11 | SD card image: partitions, packages, sw deploy, read-only root (section 10) | 4 | DOING: Oct 28 image on the bench card; recipe debaz-sw (software in the image, debaz.service) built 2026-11-01 in the sandbox (~/dz-sandbox on the build machine), NOT on a card and older than the Nov 2 software; open: a new image with the Nov 2 software and bitstreams, partitions, read-only root, fonts in the image |
| 12 | Audio, PL_KEY I2C/SPI/UART, fan-port I/O, PL resources, 1080p (section 11, User I/O) | 2 | DOING: HDMI audio, ALSA, pl_io, fan I/O, PWM, events done; open: PL_KEY4/5 give no events (fitted? mapping?), the S2 button vs the PS7 pull-up, DDR read priority (HPR) for 1080p60, MIDI/DMX/RS485 on an add-on board |
| 21 | HDMI_1: align its own video and the feedback copy of HDMI_0 (~6 px apart since mixer rev 26; one sync delay cannot align both) (section 17) | 22 | TODO: the fix (pix_delay before colorGainFeedback1/Din0 + a 4-bit sync delay, branch capture-reset 17062880) does not place yet |
| 22 | Room in the PL: a real saving before new logic (slices 100 %) (section 14) | — | TODO: candidates in section 14 (dz_osc2 / hdmi_audio_regs control sets, ...). NOT the mixer word-only write patch (failed 4 times, user 2026-11-02) |
| 23 | Fleet: 2-12+ units on a LAN, network control, time sync (Fleet, FLEET.md) | 6, 11 | TODO: design only |
| 24 | Slit scan and sample-and-hold effects (section 18) | 6 | DOING: analysis + measurements 2026-11-19; the cheap set (debazd slit.c: row / column slit, waterfall, scanner bands, tile hold) built; open: banded time displacement, capture-DMA tests with a live input |
| 25 | LuaJIT scripts into a slot: between the C effects and the OSC API (sw/dzlua, debazd lua.c, web Console tab Lua) | 6 | DONE on .236 2026-11-20: turtle / lines / circles / text / raw FB, live params, cue state, claim by other writers, log + errors in the web; + osc()/osc_get() from scripts, MIDI by FFI raw MIDI, `audio` (features, spectrum, samples: debazd shared memory /dev/shm/dzreact), 12 templates incl. an oscilloscope, web editor with highlighting + luaparse lint + API reference (sw/README.md); fluidsynth + TimGM6mb soundfont in the image recipe (2026-11-20, pushed to .236 with tools/pkgpush.sh, dzsynth.sh, template midi-arp; synth audio tap = react source synth via asound.conf debaz_tap<n>); open: not in an image yet, a vsync-locked frame clock (now a timer: may tear), a faster fade (DDR bound) |
| 26 | Shared slots: paint, scripts, movies and the capture write one slot together (section 19) | 25 | DOING: steps 1-2 DONE on .236 2026-11-20 (splat on live slots, dzlua layer mode + grab, measured); step 5 cached slots: module dzmem BUILT + MEASURED 2026-11-20 (WB fade 5.4x, reads 2x, WT writes need no clean; section 19); INTEGRATED in libdz 2026-11-20 (dz_slot WT, dz_slot_rd WB, fbfeed via dzmem; A/B: grab -18 %, splat rect 3x, others equal; visual clean); part 2 (paint buffer = the slot) built + benched, then the BOARD HUNG in a live-slot test: rule changed, retest with the user (section 19); step 4 only as a cheap toggle |
| 27 | Crops outside the slot: negative / large `/disp/<d>/crop` x, y (2026-11-20) | - | DONE on .236 2026-11-20 (disp.c at(): reserved-memory clamp at every switch; Wall tab "outside the slot" + Centre; sw/README.md "Video mode and video wall"). Design notes: The VDMA start = slot base + y x 7680 + x x 4 and the 12 slots are one strip of 1080-row slots: y < 0 shows the bottom of slot n-1, y past the bottom the top of slot n+1 (real neighbour bleed; an LFO on crop/y scrolls the stack like a film strip). x < 0 is NOT the left neighbour: each line starts with the end of the row above in the same slot (x past 1920 - w wraps the same way), so a small movie at the top left can be centred (crop x = -(w_mode - w_movie)/2) when the slot's right margin is black. Rules: the VDMA only reads (no corruption), but clamp the start address and the last line to the reserved memory (else Linux RAM is shown); x stays even; VSIZE recommit + fsync as now (frame exact). Work: disp.c clamp, the capture slot size rule, Wall tab ranges, check state / cues / LFO targets with negative ints, docs (x vs y differ). Side-by-side neighbours would need another slot layout (wider pitch): not part of it |
| | **Done** | | |
| 0 | **URGENT: reserved memory** (`PetaLinux/dtb/README.md`): 16 MB was too small; 128 MB is rejected by the kernel; 96 MB DTB installed | reboot | DONE, verified 2026-10-24: iomem hole, /dev/fb0, 6 usable slots, capture in slot 4, movie into slot 3 without corruption |
| 1 | HDMI input hot-plug: find the cause (section 1) | hardware | DONE (2026-10-19) |
| 2 | Export the Vivado project to Tcl, rebuild it, compare | — | DONE (2026-10-25): Tcl build tested on hardware (outputs, capture, 117/117 register fields, GPIO, ethernet); legacy `Vivado/`, `Vitis/` and SDR folders removed (branch `legacy-vivado-project`) |
| 5 | C code: no Vitis, plain Makefiles in `sw/` | — | DONE (2026-10-19, `sw/README.md`) |
| 7 | Test the OSC drawing layer against the daemon | 6 | DONE: painter, sprites, text, transforms, LFOs, 60 fps flipbook/strobe (2026-10-24, `sw/README.md`) |
| 13 | Mixer video functions: colour matrix (hue, map) and RGB colour key (section 12) | 2 | DONE: matrix on the board 2026-10-26, key WORKS 2026-10-28; signed matrix -> task 19 |
| 14 | HDMI audio out (HDMI_0, HDMI_1) + in (HDMI_2), 48 kHz 16 bit (section 11) | 2 | DONE: out, in, loop on hardware 2026-10-26; HDMI_0 audio out by ear 2026-11-02 (build _gpclk); HDMI_2 hot-plug control works (2026-10-28); 1080p60 not planned (OSERDES limit, DDR bandwidth) |
| 15 | Linux ALSA card DEBAZ (driver debaz-audio, section 13) | 14 | DONE (WORKS 2026-10-28): in the image, binds at boot; open: dmix/softvol asound.conf, an HDMI-mode control |
| 16 | DDS pattern engine `dz_osc2` (section 14) | 2 | DONE: on the board 2026-10-29 (build osc); GPIO consolidation dz_regs (build regs3); audio scope, FFT source, skew (2026-11-01/02) |
| 17 | Cues, scenes, shows (section 15) | 16 | DONE: steps 1-5 on the board (2026-10-30 .. 11-01: trans.c, state.c, cue.c, show folders, web Cues tab); later (step 6): audio volume, saved surfaces, generated cues, several units |
| 18 | Image sequences: a folder of frames out of a display, variable fps, stop-motion controls (section 16) | 6, 11 | WORKS on the board 2026-11-01: anim.c player (both displays at once), frame save from the web (Paint tab), Media tab player card, mkmedia -A, onion skin, 1000-frame test, web folder upload |
| 19 | Signed mixer gains: mode 1 with signed operands (A - B, centre, signed DDS), mode 5 signed constant, exact hue / saturation (section 17) | 12 | DONE: on the board 2026-11-02 (_smix, then _dsp): mode 5 + /fx/signed, mode 1 DIFF by eye, web UI |
| 20 | Global pixel clock + mode 1 and colour matrix in DSP48 registers (section 17) | 19 | DONE: on the board 2026-11-02 as _dsp (branch dsp-pipe): ALL TIMING MET at 108 MHz, all 9 output modes, capture, HDMI_0 audio; open -> tasks 21, 22 |

Reason for this order: a PetaLinux rebuild is expensive. All BD changes
that change the XSA (task 3) must be complete before task 4. Task 2 comes
before any BD edit, so that every edit starts from a known Tcl source.

## User I/O: buttons and the P1 GPIO header

Facts (PCB v2 `pcb/3xHDMI`, 2026-09-22, and the XDC):

- 6 buttons SW1-SW6 = `PL_KEY0`-`PL_KEY5`, active low (pull-up to 3V3
  on each line). The same 6 lines go to header **P1** (pins 1-6, pin 7 =
  3V3, pin 8 = GND). P1 is the external hardware I/O connector.
- `PL_KEY0`-`PL_KEY3`: J7 (DATA3) -> FPGA U19, V20, T19, U20 = BD port
  `PL_KEY[3:0]`.
- `PL_KEY4` (J9 pin 19) and `PL_KEY5` (J9 pin 17): J9 = DATA1. These
  are two GPIO lines, FPGA K17 and E19 (the only non-HDMI0 pins in that
  XDC group). An old PCB label called them audio L/R; the v2 layout makes
  them GPIO. The BD/XDC ports still have the old names `AUDIO_L`/`AUDIO_R`.
  From the netlists (2026-10-26): PL_KEY4 = K17 = SW6, PL_KEY5 = E19 =
  SW5. Still confirm on a v2 board (press SW5/SW6, read 0x4120_0000).
- Readback today: GPIO 0x4120_0000 ch1. `PL_KEY[3:0]` = bits [3:0].
  K17/E19 = bits [7:6] in the live bitstream, bits [5:4] in the
  Tcl-built bitstream.

Rules:

- Keep all 6 lines live and readable in EVERY variant (with the ethernet
  PHY clock, this is part of the shared base of all bitstreams).
- Make all 6 lines one GPIO port: BD/XDC port `PL_GPIO[5:0]` (bits 3:0 =
  today's `PL_KEY[3:0]`, bits 5:4 = K17/E19). Buttons are one use of these
  GPIO lines; P1 is the other. Do it with the task 3 BD changes, then
  freeze the bit positions.
- Make the 6 lines bidirectional, so P1 can also drive external
  hardware. Same address: change GPIO 0x4120_0000 ch1 from all-input to
  tri-state with `C_TRI_DEFAULT = 0xFFFFFFFF` (all inputs at reset).
  Bits [5:0] get `gpio_io_o`/`gpio_io_t` to IOBUFs on the six pins; the
  status bits [14:8] keep only their input path. Data register +0x00,
  tri-state register +0x04. Ch2 (+0x08) does not change.
- Register layout of ch1 after the change: [5:0] `PL_GPIO`, [7:6] spare,
  [9:8] HPD, [14:10] capture status, [31:15] spare (decoder status, task 3).
  No address-map change.
- Bandwidth: the GPIO interrupt is already wired to IRQ_F2P. Use it
  through UIO for events (latency approx. tens of us). Polling by mmap
  costs approx. 0.3-1 us per read. If a sampled stream (kHz-MHz) is
  necessary later: a small PL sampler that writes to DDR. Do not use
  HP1/HP3 for it (third-port rule); use the ACP or GP port.

### PS buttons and reset (from the traced EBAZ4205 schematic, 2026-10-26)

- S2 = **MIO 20**, S3 (not fitted) = **MIO 32**: PS GPIO, NOT PL pins (no
  XDC lines). Active HIGH: the button connects VCC; 10 kOhm to GND
  (R9999 / R2648) + 1 uF debounce (C73 / C2410).
- TODO: the PS7 setup enables the internal PULL-UP on MIO 20/32
  (`PCW_MIO_20_PULLUP {enabled}`), which fights the external pull-down.
  Turn it off in the BD (changes the FSBL: XSA re-import), or at run time:
  clear bit 12 of SLCR `MIO_PIN_20` / `MIO_PIN_32` (0xF8000750 / 0xF8000780).
- TODO: on the new image, `/sys/class/gpio/export` of a zynq-gpio line
  (base 906: MIO 20 = 926) fails with EIO and the GPIO clock (APER_CLK_CTRL
  bit 22) stays off. Find out why (runtime PM / clock in the DT) before
  software reads S2.
- Reset: U65 SGM706 supervisor drives PS_POR_B (C7) AND the IP101GA PHY
  RESET_N. Its manual-reset input ~MR (pin 1) has only a 10 kOhm pull-up
  (R2336): a button from U65 pin 1 to GND = full board reset (debounced by
  the supervisor). PS_SRST_B (B10): 100 kOhm pull-up only. WDI (watchdog)
  unconnected.
- Fan connectors J3/J5 (optocouplers, but NOT isolated: see section 11):
  U12 -> J3 pin 4 (PWM out, PC817
  U69), V13 <- J3 pin 3 (tach in, EL817 U67), V12 -> J5 pin 4 (U70),
  V15 <- J5 pin 3 (U68). Bank 34, LVCMOS33.

## Fleet (2-12+ units on a LAN; 50 boards + 20 expanders bought 2026-10)

Network control comes first; local GPIO/buttons come second. Six buttons
are enough for menu + mode on one unit, but not to manage 12 units.

- One image for all units. Unit identity from the ethernet MAC (hostname,
  OSC address). Per-unit config in a small file, not in the image.
- **MAC problem:** the bench board uses `00:0A:35:00:1E:53`, the Xilinx
  default MAC. All boards from the same image will have the same MAC and
  cannot share a LAN. Give each board its own MAC: U-Boot `ethaddr` from
  the Zynq DNA or the SD card serial (locally administered, `02:xx:...`),
  or a per-card `uEnv.txt` (boot.scr already imports it).
  **DONE 2026-10-28:** `sw/tools/debaz-mac.sh` (commissioning, as root):
  MAC = md5("debaz:" SD CID), locally administered unicast, written as
  `dz_ethaddr=` + `uenvcmd=setenv -f ethaddr ${dz_ethaddr}` (a plain
  `ethaddr=` is refused: write-once env flag); hostname debaz-<last 3
  bytes>. U-Boot's fdt fixup gives it to the kernel. Tested: 00:0a:35:00:1e:53
  -> 66:af:a3:4d:9c:fa after one reboot. The Ebang NAND MAC
  (`eth0_mac.conf`) is 8C:C7:D0:0F:4F:C1 on two different boards: NOT
  unique, not used. Automatic: recipe `meta-user/recipes-apps/debaz-firstboot`
  (debaz-mac.sh from sw/tools + debaz-firstboot.service, enabled, before
  the network): a card without a MAC in uEnv.txt commissions itself and
  reboots once. In the config, NOT built yet (2026-10-28); unit dry-tested
  by hand on the board (MAC present -> no action).
- Discovery: mDNS (avahi) or an OSC broadcast "hello".
- OSC namespace per unit plus group addresses (all units, groups).
- Multi-unit UI (selection, spreads, hub), shared show clock, timed
  OSC bundles, movie transport: design in `FLEET.md` (2026-10-24), tasks
  F1-F8. No genlock between boards: best case is about one frame.
- Bitstream variant per unit through the fpga_manager overlays (task 4).
- Incoming hardware test (50 boards): one script that does a boot check,
  a PL load, ethernet, DDR, both outputs, capture with `capstat.sh`,
  all 6 buttons, and the P1 lines. Record the MAC and the result.

## 4. PetaLinux rebuild (one time)

- New BOOT.BIN from the new XSA. This removes the FCLK3 SLCR poke.
- Enable fpga_manager overlays: one `.bit.bin` + one `.dtbo` per variant.
  Each overlay has `generic-uio` nodes for the IP in its variant. The
  daemons find the hardware through `/sys/class/uio`.
- Rules for all variants:
  - The same PS configuration (one FSBL for all).
  - The 25 MHz ethernet PHY clock (`DivideBy4_25MHz`, pin U18) must be in
    every bitstream.
  - Set the FCLKs in the overlay (clocking node with
    `assigned-clock-rates`), not only in the FSBL. Verify this on the
    target.
- A bitstream swap stops the PHY clock for a short time. An ssh session
  can drop during a swap. Use a local script or the serial console for
  swaps.
- DONE 2026-10-25: one dtsi only
  (`PetaLinux/project-spec/meta-user/recipes-bsp/device-tree/files/system-user.dtsi`;
  root copy removed): 96 MB reservation, one simplefb, fpga-full region, no PL
  nodes (`CONFIG_SUBSYSTEM_REMOVE_PL_DTB=y`: generated PL nodes had bound
  xilinx-vdma/xilinx-vtc and stale SDR-era nodes).
- DECIDED 2026-10-25: BOOT.BIN carries the default variant (now
  `ebaz4205_2out1in_20261025`, hardware-tested), so ethernet always comes
  up; FPGA_MANAGER option stays OFF (it would drop the bitstream from
  BOOT.BIN). XSA imported 2026-10-25: the new FSBL sets FCLK3 = 200 MHz.

## 6. Hardware daemon

Update 2026-10-24: vsync thread (frame-exact show/blank/sequences, 12 slots,
black slot 11), 16 LFOs with field and message-template targets, sprites,
pixel + TrueType text, full-frame transforms, NEON YUV movies. Open: mirror
on the fast transform path, sprite filtering (now nearest), buttons → LFO
triggers / sequences, a systemd unit, unit identity (MAC) for the fleet.

Status 2026-10-19: `debazd` runs on the board. Done: 138 named fields
(traced from the BD), display routing (`/disp/<d>/show|home|capture`),
capture status, `/subscribe` events (`/event/io`, `/event/hpd`,
`/event/capture`, with a snapshot on subscribe), drawing and movies, memory
safety (only blocks in hw_map.h, only slots in reserved memory). Open:
capture recovery actions (needs the task 3 reset bits), input mode
measurement, GPIO interrupt via UIO (now polled every 100 ms), unit
identity for the fleet, a systemd unit (not installed: boot still runs
debazarosit.sh). Original plan below.

- One root daemon is the only owner of the hardware. It has modules for
  the mixer, the DDS, the video output and the capture input. External
  programs connect through OSC (`sw/oscreg`) or a unix socket. One owner
  prevents the shadow-register conflict with the devmem loop in
  `debazarosit.sh`.
- Capture module state machine: NO_SIGNAL -> LOCKED -> MEASURE -> ARM ->
  RUN. On loss of signal: safe stop (soft reset while the stream is
  healthy, never `RS=0` during a frame). Wake on the GPIO interrupt
  (already wired to IRQ_F2P) through UIO, with polling as a fallback.
- Input modes 800x600@60, 720p60 and 1080p30:
  - The design has no input mode measurement now. Options: a small
    frame/line counter module on a GPIO, or a VTC in detector mode.
  - The EDID ROM needs an 800x600 entry.
  - A mode change needs an HPD pulse (see task 3).

## 8. Variants (analysis 2026-10-25)

Swapped rarely, with jumpers on the adapter: not hot-swap, but modular
fleet setups (feedback over HDMI cables between units, video walls from
splitter arrays).

| Variant | HDMI_0 | HDMI_1 | HDMI_2 |
| --- | --- | --- | --- |
| `ebaz4205_2out1in` (now, default) | out | out | in |
| `ebaz4205_3out0in` | out | out | out |
| `ebaz4205_1out2in` | **in** | out (timed by HDMI_0) | in |

### Pins and clock regions (the real limit)

HDMI_0 (pins A-F) and HDMI_1 (G-L) are both in bank 35: one clock region,
served by the one BUFIO/BUFR pair of axi_dynclk. HDMI_2 is split: clock and
data 0 (N20/P20, N17/P18) in bank 34, data 1-2 (M17-M20) in bank 35.

- **3out0in.** rgb2dvi needs serial + pixel clock on a skew-matched pair in
  BOTH banks of HDMI_2. (a) BUFG + BUFG, as in the dvi2rgb input fork: fine
  at 720p (serial 371 MHz); at 1080p the serial clock (742.5 MHz) is above
  the BUFG limit of a -1 part (about 628 MHz). (b) BUFMR -> BUFIO/BUFR in
  both regions (the `kAddBUFMR` stub in `IP_axi_dynclk`): one pixel clock
  for all three outputs; at 1080p outside the BUFIO data sheet limit, as
  the two current outputs already are (they work at 1080p60). Plan: 720p
  with (a) first, then try (b) for 1080p.
- **1out2in.** The XC7Z010 has 2 MMCM + 2 PLL. Now: dynclk = 1 MMCM,
  dvi2rgb = 1 MMCM. A second dvi2rgb needs a third MMCM. Solution: HDMI_1's
  rgb2dvi and the shared VTC run from the recovered pixel clock of the
  HDMI_0 input, and dynclk is removed in this variant (HDMI_1 goes dark
  when HDMI_0 has no source: accepted). HDMI_0 input uses the BUFG+BUFG
  dvi2rgb fork. Alternative: port one dvi2rgb to PLLE2.
- Each variant: its own VDMA set (MM2S x3, or S2MM x2 + MM2S x1), VTC role
  (generator / follower of an input), `hw_map.h`, and debazd/hdmi2 code
  paths. Shared blocks keep their addresses; new blocks are additions.
- **Add to every variant: a constant variant/build ID word** at a fixed
  address (spare bits of the 0x4120_0000 ch1 input are enough), so the
  software reads what is really loaded.

### PetaLinux and the XSA with several variants

PetaLinux takes three things from an XSA: the PS7 setup (FSBL `ps7_init`:
FCLK0-3, DDR, MIO, which GP/HP ports and interrupts are on), the PL device
tree, and the default bitstream for BOOT.BIN. Only the PS7 setup is fixed
at boot.

- **Rule (PS contract): all variants have the same PS7 configuration.**
  Then ONE XSA (the default variant) is enough for PetaLinux, and a variant
  is only `<variant>.bit.bin` (+ optional `.dtbo`) loaded by fpga_manager.
  Contract now: FCLK0 100, FCLK1 64, FCLK2 142 (145.45), FCLK3 200 MHz;
  M_AXI_GP0; S_AXI_HP0/1/2 (64 bit); IRQ_F2P; ENET0 on EMIO. (3 VDMAs fit
  every variant; enable HP3 only if a variant needs a 4th port, and then
  rebuild BOOT.BIN for all.) TODO: build.tcl compares the PS7 config of
  each variant with this contract and stops on a difference.
- If a variant ever needs another FCLK: set it at run time (SLCR, or
  `assigned-clock-rates` in the variant overlay: the zynq clock driver
  exposes fclk0-3), not with a new FSBL.
- Base device tree: no PL nodes (`CONFIG_SUBSYSTEM_REMOVE_PL_DTB`) or the
  default variant's nodes; each variant's UIO nodes in a small overlay made
  from its `hw_map.h`: `fpgautil -b x.bit.bin -o x.dtbo`. The kernel on the
  board has CONFIG_OF_OVERLAY, CONFIG_OF_CONFIGFS, an `fpga-full` region and
  `fpgautil`. Overlays are optional: debazd falls back to /dev/mem.
- PetaLinux `CONFIG_SUBSYSTEM_FPGA_MANAGER` stays OFF: it removes the
  bitstream from BOOT.BIN, and the ethernet PHY clock comes from the PL
  (decision 2026-10-25: a stable default bitstream always brings up
  ethernet).

### 1080p30 input on 1080p60 outputs

No gateware for the frame rate: the frame buffers decouple it (each
captured frame is shown twice). Open points: (1) tearing - capture circular
over its 3 frame stores and debazd parks the display on the last complete
frame at each vsync (software; VDMA genlock wiring is the gateware
alternative); (2) DDR bandwidth - 2 x 1080p60 out (about 1.0 GB/s) + 1080p30
in (0.25 GB/s) on 16-bit DDR3 (about 2.1 GB/s peak): measure; (3) effects at
148.5 MHz (6.7 ns): the effects chain needs a register after every
multiplier/adder - the planned pipelining fix (CLAUDE.md) targets 720p60
(13.5 ns) only; (4) hdmi2 CAPTURE_W/H 1920x1080 (EDID already has 1080p30).

Order: variant ID word -> 3out0in at 720p (BUFG+BUFG) -> 1080p / BUFMR ->
1out2in (HDMI_1 on the HDMI_0 input clock).

## 9. Display views: crop, pan, zoom, split (design, 2026-10-24)

Goal: each display shows a window of any slot (live input 4, a movie, a
painting), for example display 0 = top-left quarter of the input at 2x and
display 1 = top-right quarter at 2x. Input and output resolution are the
same (1280x720). This generalizes to crop, pan and zoom.

### Measured facts (bench board, 2026-10-24)

- CPU path today (`/surface/6/grab 4` then `/draw/6/transform` x2): grab
  48 ms (uncached read of 3.7 MB, about 77 MB/s), zoom 24 ms. About 72 ms
  for each live frame = 14 fps for ONE display, 7 fps for two. A grab of
  only the quarter that is needed (0.9 MB) would give about 25 fps for one
  display. Not enough for live 60 fps.
- The display VDMAs (MM2S) can already read a window: start address =
  slot + y0 * 5120 + x0 * 4, HSIZE, VSIZE, STRIDE = 5120. No DRE and a
  64-bit memory bus: x0 must be even. A window costs no CPU and no extra
  DDR bandwidth (a smaller window reads less).
- But a VDMA cannot scale. v_axi4s_vid_out needs exactly 1280x720 at its
  input, so a 640x360 window needs a 2x scale between the VDMA and vid_out.

### Design: VDMA window + nearest-neighbour upscaler in the PL

```
VDMA MM2S (window: start, HSIZE, VSIZE, STRIDE) -> subset converter
  -> NEW "view" scaler (AXIS, FCLK2) -> v_axi4s_vid_out -> effects -> rgb2dvi
```

- The scaler repeats pixels and lines (nearest neighbour). It uses a DDA
  step per axis in 16.16 fixed point, so any zoom >= 1 costs the same as
  2x: smooth zoom, not only integer steps. X and Y steps are separate.
- Horizontal: hold TREADY low while a source pixel repeats. Vertical: keep
  one source line in a line buffer and send it again while the VDMA waits
  (its 4096-deep line buffer absorbs the stall).
- Line buffer: one line of up to 1280 px x 24 bit = 30.7 kbit = 1 BRAM36
  per display, or about 480 LUTs as distributed RAM. BRAM is about 96%
  used (two BRAM36 free), LUTs about 65%: LUTRAM is the safe choice.
- It runs in the AXIS clock (FCLK2), NOT in the crowded pixel clock region
  X1Y1. Logic: two accumulators, counters, SOF/EOL generation: small.
- Registers (zoom steps, enable) double-buffered and latched at SOF. debazd
  writes the VDMA window and the scaler at vsync (VSIZE write last = the
  VDMA commit), so window and zoom change on the same frame.
- Zoom < 1 (shrink): vertical by STRIDE = n x 5120 (skip lines, integer
  only, free); horizontal by dropping pixels (the VDMA reads the full line).
- Cheap extra: read the line buffer backwards = horizontal mirror.
- One AXI-Lite block with registers for 3 channels (third-port rule: keep
  room for a third display). Use a spare `M**_AXI` port of ps7_axi_periph
  (an addition: no address moves).
- Effects apply AFTER the view (the feedback paths see the zoomed image).

### Software

- `/disp/<d>/view x0 y0 zoom [zoomy]` and `/disp/<d>/view/reset`. Window
  size = 1280/zoom x 720/zoom. debazd clamps the window inside the slot
  (a VDMA read past the slot shows the next slot's memory).
- Pan and zoom from LFOs (`/disp/1/view $0 $1 2`), at 60 fps, no CPU load.
- Quarter split of the input: `/disp/0/view 0 0 2`, `/disp/1/view 640 0 2`.
  Zero copy: both displays read capture slot 4.
- With one decoded movie and two views, both displays show the same movie
  with different crops at the cost of ONE decode (see FLEET.md section 4).
- Fleet: a video wall from one HDMI source (split it with an HDMI
  splitter), each unit shows its own tile; an "offset" spread on x0/y0.

### Interim without gateware

- CPU path (above): about 14 fps for one display, about 25 fps after a
  quarter-only grab. For slow or frozen effects only.
- VDMA window at 1:1 only (no scaler): pan a 1280x720 window over a slot
  that holds a bigger picture (slots are 1920x1080 in size). Useful for a
  large painted canvas, or a 1080p30 input. With same-size sources there
  is nothing to pan over.

### Open points

- Measure the free resources in the Tcl build before the BD change.
- Build the scaler as RTL (module reference, as `div16_8_recip`) or HLS.
- Branch: `view` (gateware + debazd), after the Tcl flow hardware test
  (task 2).

## 10. SD card image and software deploy (plan, 2026-10-25)

Open points found 2026-10-29, ADDRESSED 2026-11-01 by recipe `debaz-sw`
(PetaLinux/README.md; built in a sandbox, not yet on a card): (a) fonts:
liberation-fonts + ttf-dejavu sans/mono/serif as its dependencies (the CJK
fallback DroidSansFallbackFull is not in it: recipe ttf-droid clones the
Android frameworks repository); (b) start at boot: `debaz.service` runs
`dzstart.sh` (BITSTREAM empty = BOOT.BIN's, then `dzsetup.sh`), and the
image's BOOT.BIN carries the current bitstream (`_sdly` XSA, same PS7 as
`_pwm`), so no PL load at boot.

Goal: one image for every card (16 GB or larger). Flash it, and the unit
works; per-unit identity lives in small files, not in the image.

### Partitions

| # | Type | Size | Mount | Content |
| --- | --- | --- | --- | --- |
| 1 | FAT32 `BOOT` | 256 MB | `/boot` | BOOT.BIN (FSBL + default bitstream + U-Boot), boot.scr, uImage, system.dtb, `uEnv.txt` (MAC, see Fleet) |
| 2 | ext4 `rootfs` | 3-4 GB | `/` (read-only later) | system + our software |
| 3 | ext4 `data` | 256 MB | `/data` | per-unit state that must survive: ssh host keys, machine-id, unit settings, presets, logs |
| 4 | FAT32 `DEBAZMEDIA` | rest of the card | `/media/debaz` | `img/`, `movies/`, `fonts/`: load media with any card reader |

- **DONE 2026-10-28 (in the image config, built, not yet on a card):**
  `sw/tools/debaz-firstboot.sh` (debaz-firstboot.service, every boot,
  idempotent): with >= 2 GiB free after p2 it appends p3 `DEBAZDATA` (ext4,
  256 MiB, `/data`) and p4 `DEBAZMEDIA` (**exFAT**, the rest,
  `/media/debaz`, uid/gid ebaz, fmask 0133 / dmask 0022) with sfdisk
  --append + partx -a (no reboot), writes the fstab lines (by label,
  nofail), makes `/media/debaz/{img,movies,audio}`, moves files from
  `/home/ebaz/{img,movies,audio}` there and leaves symlinks, then runs
  debaz-mac.sh --firstboot. Without free space `/media/debaz` stays a
  folder on the root (the second board: root grown by hand). All software
  uses `/media/debaz` (DZ_MEDIA_DIR, dzweb -m default, avplay/avswitch,
  mkmedia -m). Tested on a loop-device copy of the layout on the board
  (partitions, labels, idempotent second run, exFAT writable by ebaz) and
  for real in the no-space case on the second board; the fstab mount step
  runs first on a fresh card. The WIC image has p1 2 GiB + p2 4 GiB, so a
  16 GB card gets ~9 GiB of media.
- The image file holds partitions 1-3 only (small, quick to flash).
  A first-boot service makes partition 4 in the free space (`parted` +
  `mkfs.vfat -n DEBAZMEDIA`) and creates the media folders. A 16 GB card
  and a 64 GB card both get all the remaining space.
- FAT32: every computer reads it; the limit is 4 GB per file (the same as
  the dzweb upload limit). exFAT (kernel 5.15 has a native driver) is the
  option if one movie must be larger than 4 GB.
- debazd and dzweb use the media partition: `DZ_IMG_DIR` /
  `DZ_MOVIE_DIR` -> `/media/debaz/{img,movies}`, `dzweb -m /media/debaz`.
  The file name rule (A-Z a-z 0-9 . _ -) is safe on FAT.
- Tool: a custom `.wks` file for `petalinux-package --wic` (or a script
  with `sfdisk` + `mkfs` + copies, which is easier to read and change).

### Packages (rootfs_config / user-rootfsconfig)

- REMOVE the SDR-era load: Qt5 + PyQt5, matplotlib, fftw, audio groups,
  `packagegroup-core-buildessential` (+dbg), python modules -dbg/-dev,
  `myjtdx`, `fftw`, `chown-ebaz-uio-sdr-app`, `colorbars` recipes.
- ADD: `ffmpeg` (+ libav* for the future dzplay; needs
  `LICENSE_FLAGS_ACCEPTED` for some codecs), `parted`, `dosfstools`,
  `e2fsprogs`, `rsync`, `curl`, `iproute2`, `ethtool`, `htop`, `python3`
  (small: for tools/demos), `gdbserver`. Keep dropbear + sftp.
- Fonts: our default `LiberationSans-Regular.ttf` (dz_text) + OFL notice.
- Media libraries (no GPU and no hardware video codec on the Zynq-7010:
  every decode runs on the A9 cores with NEON):
  - ffmpeg / libav*: the base. NEON decoders (H.264, MPEG-4, MJPEG),
    network input (UDP/RTP/SRT/HTTP); the future dzplay links libav.
  - stb_image (single header, same project as stb_truetype): PNG/JPEG
    decode inside debazd for `/img` and sprites, instead of one ffmpeg
    process per image. TODO.
  - libjpeg-turbo 2.1 (+ cjpeg/djpeg): in the image (2026-10-25). NEON
    JPEG for image loads and a possible MJPEG scrub/reverse format.
  - pixman: in the image (2026-10-25). NEON compositing/scaling, if our
    own blend and transform code becomes a bottleneck.
  - GStreamer: not now. Same libav decode on this chip, more RAM/CPU, needs
    a custom appsink for our frame slots. Its network clock
    (GstNetClientClock) is a good model for the FLEET.md show clock.
  - OpenGL: no (software Mesa only: a few fps at 720p). Effects belong in
    the PL, generative drawing in the NEON painter.
  - Media preparation (encode, resize, GOP) on the laptop, not the board.
- Languages (2026-10-25): Python 3.9 in the image for users who want
  Python (the DEBAZAROS software does not depend on it); LuaJIT 2.1 in the image (see "Local scripts"); no Perl, Ruby,
  Node.js (none was installed anyway). Rust: built outside PetaLinux with
  rustup (static `armv7-unknown-linux-musleabihf` binaries), only to
  replace C code later; PetaLinux's own Rust 1.54 is too old. PetaLinux
  2022.2 also ships, if ever needed: Node.js 14, Lua 5.3, Go 1.16, Ruby 3.0,
  Perl 5.34, Tcl 8.6, PHP 7.4, meta-jupyter.

### Local scripts (scenes without a controller)

- First form: a text file of time-coded OSC messages on the media card,
  for example `0.000 /disp/1/show 5`, `2.500 /lfo/0/on 1`, and a runner.
  The runner can be debazd itself (`/scene/play <file>`: lines applied
  from the vsync thread at their time, frame-exact, looped or once) or a
  shell script (`dzctl` + `sleep`, or UDP from bash) for quick tests.
  The same file format can come from the hub (record a performance,
  play it back on a unit) and later carry show-clock times (FLEET.md).
- Second form, when a scene needs logic (random choices, reactions to
  buttons or input lock): LuaJIT embedded in debazd, with the OSC
  addresses as Lua functions.

### Our software in the image

Three ways, in this order of work:

1. Development: `make -C sw install` over the network, unchanged. It
   installs to `/home/ebaz/{bin,www}`, which WINS over the image's files
   (`sw/lib/dz_path.h`: debazd, dzweb and the scripts look there first).
2. Image: DONE 2026-11-01 (sandbox build): recipe `debaz-sw` builds `sw/`
   with the Yocto cross compiler (`make image-install DESTDIR=`; the source
   comes through `FILESEXTRAPATHS` from the checked-out repo, as
   debaz-firstboot) and installs `/usr/bin`, `/usr/share/debaz/www`,
   `/etc/debaz/dzstart.conf`, `debaz.service` and the bitstreams of
   `DEBAZ_BITSTREAMS` in `/lib/firmware`. Decision for the recipe (and
   against install-after-image for the fleet): one flashed card = one
   working unit, and the software, the bitstream in BOOT.BIN and
   `hw_map.h` come from one commit.
3. (not needed) prebuilt binaries from `sw/out/arm/`.

### Start-up (replaces debazarosit.sh)

Now (2026-11-01): `debaz-firstboot` -> `debaz` (one oneshot unit that runs
`dzstart.sh`: optional PL load, hdmi2, debazd, `dzsetup.sh`, dzweb; log
`journalctl -u debaz`). Later, if needed: separate units per daemon with
restart on failure, and a start scene (a show / cue from `/data/shows`,
see section 15) instead of only the mixer boot setup.

### Read-only root (after the above works)

DONE 2026-11-30 (image `debazaros-20261130-ro`, NOT yet booted from a card):
debaz-firstboot step 4 = fstab `ro` on `/` from the second boot (with /data
mounted; machine-id + ssh host keys made first), `sw/tools/dzroot.sh`
(status / rw / ro / boot-rw / boot-ro, flag /data/debaz/root-rw), make
install / pkgpush / pushfonts remount rw first. The image keeps the
volatile-binds units (/var/lib etc. become tmpfs copies when / is
read-only). The Yocto `read-only-rootfs` feature was NOT used: it makes
the machine-id and the ssh host keys new at every boot (new DHCP address,
ssh key warnings) and leaves no writable first boot for partitions, fstab
and the MAC. sw/README.md "Read-only root".

The plan before:

Yocto `read-only-rootfs` image feature: `/` mounted read-only, `/var`
volatile (tmpfs), writable things bind-mounted from `/data` (ssh host
keys, machine-id, `/etc/hostname`, network). Gain: a power cut cannot
damage the system; a unit is "power off = safe". Media stay on their own
FAT partition (writable). Software updates then need a remount
(`mount -o remount,rw /`) or a new image.

Done for it (2026-11-19, `sw/lib/dz_path.h`): changing files of our own go
to `/data` (DEBAZDATA): `/data/shows`, `/data/debaz/dzstart.conf` (the old
`/home/ebaz/dzstart.conf` is still read and copied there once); run-time
state in `/run/debaz` (autosave, video mode), logs in the volatile journal.
Still written to `/` today (inventory for the switch): dev installs
`/home/ebaz/{bin,www}` (`make install`: remount rw, or move to `/data/opt`),
`/usr/share/fonts/debaz` (in the image since the 2026-11-21 recipe
debaz-fonts), units copied by hand to `/etc/systemd/system` (the image has them), ssh host keys
(`/etc/ssh`), `/etc/machine-id`, the hostname (debaz-firstboot), ALSA mixer
state (`alsactl store`), `/boot/uEnv.txt` (first boot only, FAT).

### Decisions (user, 2026-10-25)

- Media partition: **exFAT** (macOS, Windows and Linux read and write it;
  files may be larger than 4 GB). Kernel exFAT + exfat-utils are in the
  image since build 3. Change the FAT32 entries above accordingly.
- **No package manager** (changed the same day): the only use would be
  externally built tools, and Debian/Arch repositories cannot be used on a
  Yocto rootfs (other glibc and library versions; grabbing foreign ARM
  binaries is bad practice). Tools go into the image (recipe, or built
  with our toolchain), or into `/data/opt` once the root is read-only.
  `imagefeature-package-management` removed (about 9 MB rpm database).
- **One image for all variants**; the variant is a setting on `/data`.
- `uEnv.txt` (MAC) is per-card setup: `debaz-firstboot` writes it when it
  is missing (MAC from the SD card CID, locally administered), then
  reboots once.

### Build tools: stay on PetaLinux 2022.2 (decision 2026-10-25)

- No upgrade: the units are offline (no security updates needed), the
  Zynq-7000 support in kernel 5.15 / U-Boot 2022.01 is complete for us,
  and Vivado 2022.2 + its XSA + write_bd_tcl + PetaLinux 2022.2 are locked
  together; an upgrade means weeks of re-validation. PetaLinux ends after
  2024.2 anyway.
- If ever: go to plain Yocto + meta-xilinx WITHOUT a Vivado upgrade. Since
  the device tree has no PL nodes, only the FSBL (from ps7_init) and the
  bitstream need the XSA; make both with Vitis/Vivado 2022.2 (xsct +
  bootgen) and let Yocto build only U-Boot, kernel, a hand-written PS dts
  and the rootfs.
- The real risk is "bit rot" of the build: upstream download addresses die
  (seen 2026-10-25: luajit.org tarball gone, LuaJIT tags deleted, and the
  2022.2 LuaJIT recipe was broken by the override conversion). The project
  also uses AMD's petalinux.xilinx.com pre-mirror and sstate feed.
  Measures: (1) backup of build/downloads + sstate-cache, with git sources
  also as mirror tarballs; (2) a tested "local only" build (no network);
  (3) a container (Ubuntu 22.04 + PetaLinux 2022.2, built from the AMD
  installer, which cannot go to a public registry) so any computer can
  build.

### Status (2026-10-25)

PetaLinux builds pass with the Tcl XSA (FCLK3 = 200 MHz in the FSBL), the
new dtsi (no PL nodes, NAND enabled) and the trimmed rootfs (200 MB).

TEST CARD (2026-10-26, `petalinux-package --wic`, default 2 partitions:
2 GB FAT32 + 4 GB ext4; image `debazaros-20261026-build8.wic.xz`, 51 MB):
PASS - boots; 96 MB hole in /proc/iomem; /dev/fb0 1280x2160; FCLK3 =
0x00200400 from the FSBL (no SLCR poke); Tcl bitstream from BOOT.BIN
(GPIO K17/E19 at [5:4]); no PL drivers bound; ethernet + DHCP; NAND as mtd0
(Winbond W29N01HV, 128 MiB SLC); ffmpeg, Python 3.9, libjpeg-turbo, pixman,
exFAT; our sw via `make install`: debazd + hdmi2 + dzweb up, vsync 60.03 Hz,
capture locked, 117/117 register fields, movie playback (clip encoded on
the board by ffmpeg in 19 s). Bring-up on this image = debazd, mixer setup,
hdmi2, dzweb (no bitstream load, no FCLK poke).
Found and fixed in the repo (next build): nfs-utils removed (3 NFS server
units failed: no nfsd in the kernel); LuaJIT installs only
`luajit-2.1.0-beta3` -> `luajit` link added.
Notes: the userland is BusyBox (no GNU dd/od/head options); `ebaz` PATH has
no /sbin; debazd reports a display as slot -1 until it sets it itself.
The NAND holds the original Ebang "Ebit" miner firmware, dumped and split
2026-10-26: `original_flash/README.md`. It stores each board's FACTORY MAC
(`eth0_mac.conf`, this board 8C:C7:D0:0F:4F:C1): debaz-firstboot can read it
from /dev/mtd0 for uEnv.txt instead of a CID-derived MAC.

## 11. Audio, extra I/O, PL resources, 1080p (analysis, 2026-10-26)

### Where the PL is now (Tcl build 20261025, routed)

LUT 10237/17600 (58%), FF 17411/35200 (49%), Slice 4302/4400 (98%),
BRAM36 57.5/60 (96%), DSP 73/80. 824 control sets, 1453 unused register
places in used slices.

- The slice figure overstates the fullness: LUTs need >= 2560 slices, FFs
  >= 2177; Vivado spreads the logic when it has room and packs tighter when
  it must. The real limits are BRAM (96%), DSP (91%) and the **pixel clock
  region**: the regional BUFR pixel clock keeps all pixel-domain logic in
  clock region X1Y1 (about 1/4 of the die). New pixel-domain logic (an
  HDMI audio encoder, the view scaler) competes there. The dual-BUFG
  axi_dynclk change (CLAUDE.md "Regional pixel-clock architecture") removes
  that limit and is also needed for 3out0in; do it first.
- Biggest blocks: HDMI_0 mixerMatrix 1901 LUT / 2679 FF / 54 DSP; v_tc
  951 LUT / **2597 FF**; VDMAs 907 / 905 / 1375 LUT (1355-2083 FF each);
  three AXI interconnects (VDMA -> HP, packet FIFO + regslices) 252-364 LUT,
  627-767 FF each; ps7_axi_periph 776 LUT (crossbar already "minimize
  area"); 5 AXI GPIOs 63-160 LUT, 222-453 FF each.
- BRAM36: dds_compiler 7 + 7 (+1 B18 each: 16-bit output at full 16-bit
  accuracy), mixer delay line 11, VDMAs 5 x 3, v_vid_in FIFO 7 (8192 deep),
  vid_out FIFOs 3 + 3 (4096 deep), interconnect FIFOs 1 x 3.

### Resource recovery, cheapest first (ONE build tests a whole group)

A full build of this design takes about 15 min on the laptop (not an
hour). The build machine (8 cores, 62 GB) can run 3-4 implementation
strategies in parallel from one synthesis: `launch_runs impl_1 impl_2
impl_3 ...` with Area_Explore / Area_ExploreSequential / default, then
compare. Group the changes so one build checks many.

1. BD parameters only (no RTL, no software change):
   - DDS: keep Output_Width 16 but lower the accuracy (Spurious Free
     Dynamic Range ~60-66 dB) -> about 6 BRAM36 free per DDS (~12 total).
     A video oscillator does not need 96 dB.
   - v_vid_in FIFO 8192 -> 4096 (still > 2 lines of 1080p): ~3 BRAM36.
   - VTC: switch off the generator features we do not use (chroma, field
     id, interlace, unused polarity/ blank options): fewer of its 2597 FFs.
2. RTL, small: mixer register file has a duplicate output-register stage on
   the same clock (CLAUDE.md): ~1-2k FF.
3. Bigger: replace v_tc with a small AXI-Lite timing generator (~100 LUT,
   ~200 FF instead of 951 / 2597); needs hdmi2 + debazd vsync changes.
   GPIO consolidation (5 AXI GPIO -> 1-2) after the address-map freeze.
4. Placement/packing: opt_design -control_set_merge, synth
   AreaOptimized_high in a parallel run; only if 1-3 are not enough.

### HDMI audio out (8 ch LPCM possible; start with 2 ch on one output)

**Block written and simulated (2026-10-26): `hw/rtl/hdmi_tx/`** (Verilog-2001,
BD module reference), a replacement for rgb2dvi with the same ports plus
`ctrl`, `fs_inc`, `aud_l/aud_r/aud_valid`. Ported from hdl-util/hdmi (MIT,
https://github.com/hdl-util/hdmi): data islands, ACR, Audio Sample (2 ch, 24
bit L-PCM), AVI / Audio / SPD InfoFrames, BCH ECC. Changes: the island
position comes from the incoming VTC timing (line length measured between
HSYNC edges, active width from DE, a 10-pixel look-ahead delay for the video
preamble), so every mode hdmi2 sets works; VIC and sample rate are run-time
inputs; Digilent's 3-stage TMDS encoder pipeline; a 1 kHz test tone on an
internal sample-clock NCO.
- `ctrl = 0` = DVI: the TMDS words are the same as rgb2dvi's on every clock
  (simulated against a copy of TMDS_Encoder.vhd); latency +10 clocks for
  sync and data together.
- `sh hw/sim/run_hdmi_tx_tb.sh`: 4 modes (DVI, HDMI, HDMI + audio, test
  tone), a receiver-side decoder checks pixels, syncs, preambles, guard
  bands, TERC4, ECC of every packet, audio samples in order, parity, B flags,
  channel status, ACR N/CTS; AVI and Audio InfoFrame == the upstream modules.
  Two RTL bugs found and fixed by it (sample-buffer flag cleared one clock
  late; line length measured across the vertical blanking).
- ONE audio format (decision 2026-10-26: all media is pre-rendered):
  48 kHz, 2 ch, 16 bit. One sample per Audio Sample packet, 4-deep LUTRAM
  FIFO, one BCH engine; AVI (VIC select 4/34/16/none) and Audio InfoFrame
  are a generated constant ROM (`gen_rom.py` -> `hdmi_tx_rom.v`, ECC
  included, like the EDID ROM); SPD dropped. ctrl: [0] HDMI, [1] audio,
  [2] tone, [9:8] AVI VIC select.
- Out-of-context synthesis: 630 LUT, 441 FF, no BRAM/DSP (first version
  927 / 1005; rgb2dvi about 100 LUT/FF); 720p60 +3.4 ns, 1080p60 -3.4 ns.
- Audio IN (built 2026-10-26, branch hdmi-audio): EDID with only L-PCM
  2 ch 48 kHz 16 bit + HDMI VSDB (`hw/edid_audio.py`); dvi2rgb fork exports
  `pRawSym`; `hw/rtl/hdmi_tx/hdmi_rx.v` between dvi2rgb and v_vid_in fixes
  DE/syncs for HDMI sources (dvi2rgb alone would capture islands as video)
  and extracts the audio; loop into hdmi_tx on HDMI_1 by `/audio/rx/loop`.
  Output with audio on HDMI_1 (HDMI_0 keeps the VTC and may become an input
  in a 1out2in variant).
- HARDWARE RESULT 2026-10-26: output tone on a scope behind an HDMI audio
  extractor; laptop -> HDMI_2: ELD "DGL 720P CEA" LPCM 2 ch 48 kHz 16 bit,
  islands + audio flags, N 6144, CTS 74250 (exact), a left-only 4096 sine
  read back as peak L 4096 / R 0 at 100 % laptop volume; capture DMA error
  bits stay clear with an HDMI source (DE/sync fix works); /audio/rx/loop 1
  plays the laptop audio on HDMI_1 (heard). Gotchas: (1) every PL reload
  bounces HPD_2; the laptop's i915 then switched that port to polling ("HPD
  interrupt storm") and did not redo the mode set: unplug the cable >= 15 s
  so it switches to HDMI audio. Software HPD control would avoid it. (2) the
  laptop's HDMI 1 sink was at 153 % volume (+11 dB): peaks read 3.55x high.
- Test plan (board): load the build with plreload.sh; `/audio/tx/hdmi 1`,
  `/audio/tx/enable 1`, `/audio/tx/fs_inc 2776544`, `/audio/tx/tone 1` ->
  the HDMI audio extractor on HDMI_1 plays 1 kHz. Laptop -> HDMI_2: the
  laptop must now offer "HDMI audio" for that output (EDID); play a tone,
  read `/audio/rx/{islands,active,n,cts,samples,peak/l}` (N 6144, CTS 74250
  at 720p60), check the capture picture is still clean (DE fix), then
  `/audio/rx/loop 1` with tone off -> laptop audio on HDMI_1.


Background (still valid): data-island periods in the blanking (TERC4,
guard bands, preambles), packets (ACR N/CTS, AVI, Audio InfoFrame, Audio
Sample; BCH ECC). 8 ch = "layout 1" sample packets; at 720p60 and 1080p the
blanking has room for 8 ch at 48 kHz (the block does 2 ch).
- Linux side: the kernel ALREADY has ALSA + SND_SOC_XILINX_AUDIO_FORMATTER +
  SND_SOC_XILINX_PL_SND_CARD (built in, 2026-10-26 image; /dev/snd only has
  "timer" now). Path: Xilinx Audio Formatter (MM2S, DMA from DDR) -> AXIS
  audio -> async FIFO (LUTRAM) -> HDMI packetizer. The PL sound-card driver
  expects a codec-side IP; with the Xilinx I2S Transmitter (enable
  SND_SOC_XILINX_I2S in the kernel) the same stream ALSO goes out as real
  I2S on PL_KEY pins (external DAC). Sample clock: an NCO from the pixel
  clock is enough for HDMI (the N/CTS packets carry the ratio); two PLLE2
  are free if an exact 12.288 / 11.2896 MHz is wanted.
- One output with audio is enough (as wanted); doing both later is a copy.

### HDMI audio in (2 ch) on HDMI_2

- dvi2rgb decodes only video/control periods. Needed: TERC4 decode of the
  data islands (dvi2rgb fork: export the 10-bit symbols), packet assembly +
  BCH check, Audio Sample + ACR parsing -> AXIS -> Audio Formatter S2MM ->
  ALSA capture. Estimate 500-800 LUT.
- EDID must change, or no source sends audio: add an HDMI Vendor-Specific
  Data Block + Audio Data Block (2-ch LPCM 32/44.1/48 kHz); do NOT
  advertise YCbCr (keep RGB, so the video path is unchanged).
- For audio-reactive use, exact sample-rate recovery is not needed (analyse
  at the nominal rate).

### PL_KEY0-5 as I2C / SPI / UART / I2S (no new pins, little logic)

**Built 2026-10-27 (branch hdmi-audio), simulated, NOT yet on hardware:**
`hw/rtl/pl_io/` = per-line function select (4 bits per line: in, out, I2C0
SCL/SDA, SPI0 SCLK/COSI/CISO/CS0/CS1, UART0 TXD/RXD, I2S BCLK/LRCLK/DOUT/DIN)
+ an I2S master (dz_i2s.v) + two async FIFOs (dz_async_fifo.v). PS I2C0/SPI0/
UART0 on EMIO (standard Linux drivers). Registers 0x43C6_0040: IO_FUNC,
IO_OUT, IO_IN, I2S_CTRL, I2S_INC, I2S_STATUS. Test
(`sh hw/sim/run_pl_io_tb.sh`): reset = all inputs, every function on the pins
with 10k pull-ups, I2S pin format decoded independently, HDMI_2 audio -> DOUT
-> wire -> DIN -> HDMI_1 sample for sample with the source 200 ppm fast (FIFO
pre-fill + level steering: no underrun, no lost sample). Linux side in
PetaLinux/ (dtsi nodes, kernel fragment, i2c-tools); needs a PetaLinux build
with the new XSA. Hardware test plan: `/io/pin 0 scl; /io/pin 1 sda;
i2cdetect -y 0` with a sensor; `/io/pin 2 txd; /io/pin 3 rxd` + a loop wire,
`cat /dev/ttyPS1`; I2S: a PCM5102 board on bclk/lrclk/dout.


- Pins (3xHDMI v2, verified against the EBAZ netlist, header numbering is
  mirrored between the two KiCad projects): PL_KEY0 U19 (SW1), PL_KEY1
  V20 (SW2), PL_KEY2 T19 (SW3), PL_KEY3 U20 (SW4) - bank 34; PL_KEY4 **K17**
  (SW6, clock-capable MRCC: external word/bit clock input possible), PL_KEY5
  **E19** (SW5) - bank 35. Each line: 10 kOhm pull-up to 3V3 + button to
  GND, NO capacitor -> fit for MHz signals.
- Best route: the PS's own controllers through EMIO, with an IOBUF per pin
  in the PL: I2C0/1 (cdns-i2c), SPI0/1 (spi-cadence; add spidev), UART0
  (xuartps; UART1 is the console), CAN0/1. Standard Linux drivers, almost
  no PL logic. A small per-pin "function select" register (like the MIO
  mux) lets ONE bitstream offer GPIO / I2C / SPI / UART / I2S per pin.
- EMIO for these controllers is a PS7 change -> part of the PS contract
  (section 8): enable them ONCE for all variants (FSBL rebuild once).
- I2C: the 10 kOhm pull-ups are already there (fine for 100 kHz).
- I2S out: from the audio path above (BCLK, LRCLK, SDATA, optional MCLK).
- MIDI: UART0 at 31250 baud + a standard MIDI opto circuit (6N138 /
  H11L1) on a small add-on board. DMX512 / RS485: UART0 at 250 kbaud 8N2
  + a MAX485 module (driver enable on a GPIO). Not through the fan optos.
- Caution: a button pressed while its line is a driven-high output shorts
  the output; use series resistors on add-on boards or do not press.

### Fan connectors J3/J5 as I/O (measured from the netlist, 2026-10-26)

- NOT galvanically isolated: fan ground GND3 is tied to logic GND by L36
  (0.33 uH, a filter). The optos are 12 V <-> 3.3 V level shifters.
- Pin 4 output: FPGA low -> PC817 on -> pin 4 pulled to ground; 10 kOhm
  pull-up to 12 V (VCC8). Inverted, open collector, 12 V level. Another
  output level: replace the pull-up (R2350 / R2556) and pull up externally.
- Pin 3 input: external device pulls pin 3 low -> ~1 mA through the EL817
  LED (10 kOhm from 12 V) -> FPGA reads low. Active low; contacts or open
  collector outputs.
- Speed: PC817/EL817 with 10 kOhm loads and 1-3 mA LED current -> edges of
  tens of microseconds -> reliable up to a few kHz (measure).
- Good uses: low-frequency PWM for motor controllers, LED drivers, RC servos
  (50 Hz, 1-2 ms), 12 V relay/SSR/camera/strobe triggers; contact closures,
  PIR, limit switches, tach/encoders at low rates; and a **frame-sync pulse
  between units** (vsync out on one unit's pin 4 -> other units' pin 3:
  hardware sync within tens of microseconds, well inside one frame -
  better than network sync for FLEET.md level A).
- Not suitable: MIDI (31.25 kbaud needs fast optos), DMX512 / RS485 (250
  kbaud, differential), I2C, SPI. Slow UART (<= ~2400 baud) is possible.

### 1080p: memory and buffers

- DDR: OK. Slot pitch is already 1920x1080x4 (8,294,400 B); 12 slots =
  94.9 MiB, inside the 96 MiB reservation.
- PL buffers: OK for 1080p (VDMA line buffers 4096 px, v_vid_in 8192 px,
  vid_out 4096 px; mixer delay 16384 px = 8.5 lines).
- Software: NOT yet. dz_hw.h fixes DZ_WIDTH/HEIGHT 1280x720 and stride =
  width x 4; hdmi2 CAPTURE_W/H 1280x720; fb0 (simplefb) is 1280x2160, so it
  spans slot 0 and part of slot 1. Plan: ONE fixed stride of 1920 px (7680
  B) in every slot and every mode; width/height at run time from the video
  mode; fb0 = 1920x1080 = exactly slot 0. Then any mode up to 1080p uses
  the same buffers, and a 720p mode shows the top-left 1280x720.
- RAM: a dz_draw shadow buffer at 1080p is 8.3 MB; Linux has ~150 MB, so
  only a few surfaces can be active at once (transforms double that).
- Video timing at 1080p60 (148.5 MHz) is a separate gateware item: the
  effects chain needs a register after each multiplier/adder (section 8).

# Finished work

## 1. HDMI input hot-plug

### Symptom

The first capture after JTAG flash + init works. After unplug and replug,
the capture shows one frame and then freezes. On 2026-10-19 the capture
recovered without any action 45-60 s after the replug.

### Measurements (2026-10-19, `sw/tools/capstat.sh -w 250`)

- Healthy capture: `pL=1 aL=1`, frames arrive, DMASR = `0x0001D910`
  (IntErr EOLEarly SOFLate EOLLate ErrIrq, all latched), `Halted=0`.
- Unplugged: `pL=0 aL=0`, no frames, SOFEarly also latched. VDMA does
  not halt.
- After recovery: frames arrive again with the same latched errors.

Conclusions:

- The capture VDMA has `c_flush_on_fsync=1`. Its latched errors are NOT
  fatal, and the VDMA resyncs on the next SOF. The comment in
  `CaptureInitialize` that calls IntErr fatal is wrong for this
  configuration. Its `errMask` also labels bit 11 as SOFEarly; bit 11 is
  SOFLate (SOFEarly is bit 7).
- The VDMA is not the cause.

Second run (2026-10-19, source = ELMO presenter, DVI, hardware switch
720p/SXGA, set to 720p):

- Unplug 01:11:37, replug 01:11:42: `pL=1 aL=1` at once.
- Frames start again at 01:11:59: 17 s with lock but no frames.
- 17 s = one full alignment sweep (10 bitslips x 32 taps x 50 ms).
  CAUSE FOUND: dvi2rgb `kBlankTimeoutMs = 50` in
  `IP_dvi2rgb/src/DVI_Constants.vhd`. Fix: 50 -> 2 (sweep 16 s -> 0.64 s).
  No BD/address/PS change, so no PetaLinux rebuild. Rebuild with
  `hw/repackage_ip.tcl IP_dvi2rgb`, then `hw/build.tcl <variant> build`.
- After a W1C clear of DMASR, EOLEarly, SOFLate and EOLLate latch again
  in each frame: the ELMO frame is not exactly 1280x720 (line lengths
  vary, more than 720 lines). The VDMA flushes and resyncs in each frame,
  so the picture is correct. The daemon must measure the real frame.
- FIX VERIFIED (2026-10-19, bitstream `debaz4205_wrapper_20261019_dvi2ms.bit` + `.bit.bin`, now in `artifacts/`):
  10 replugs with the ELMO, including fast replugs and contact bounces.
  In all of them, frames start in the same 250 ms sample as `pL=1`.
  The BD changes below are no longer necessary for hot-plug. They are
  still useful for robustness (no capture reset from the output clock,
  HPD control for EDID re-read, alignment status bits).
- SXGA (1280x1024 at 108 MHz) is a possible capture mode: same width,
  MMCM VCO 1080 MHz (in range with kClkRange=2), fits in one slot.

### Findings in the RTL and the netlist

- `v_vid_in_axi4s_0.vid_io_in_reset` is tied to `1'b0`. The video side of
  the input FIFO never gets a reset.
- All capture resets come from `axi_dynclk_0/LOCKED_O` (the OUTPUT pixel
  clock lock): dvi2rgb `aRst_n` and `pRst_n`, vid_in `aresetn`, capture
  VDMA `axi_resetn`, `axi_interconnect_1`, `axis_subset_converter_0`.
  Thus an output mode change resets the capture VDMA, possibly during a
  write (AFI-wedge risk, see CLAUDE.md). An input loss resets nothing in
  this group.
- `pLocked` is only the dvi2rgb MMCM lock. It does not show if the three
  data channels are aligned. `pL=1` with no frames is possible.
- dvi2rgb alignment (`TMDS_Decoder.vhd` + `PhaseAlign.vhd`): when a
  channel cannot align, it does a bitslip and starts again. Each failed
  blank search waits up to `kBlankTimeoutMs = 50` ms. One full sweep =
  32 taps x 10 bitslips x 50 ms = approx. 16 s. Thus 45-60 s = approx.
  3 failed sweeps. This occurs if the source sends unstable data, or data
  with no blank of 128 control tokens, after the replug.
- HPD_2 is a PL output (pin R18), driven by an `xlconstant`. Software
  control of HPD needs only a gateware change. PCB v2 does not change.
- hdmi2.elf has no recovery code. It calls `CaptureInitialize` one time.

### Next measurements

1. Run `capstat.sh -w 250` without a stop, from before the unplug to
   after the recovery. Record when `pL`/`aL` come back and when
   `frm`/`pix` start again.
   - `pL`/`aL` come back late: the source starts late, or the MMCM
     relocks late.
   - `pL=1` early, but frames start late: dvi2rgb alignment sweeps
     (most probable).
2. Record which source is used, and if its output is DVI or HDMI mode.
   HDMI mode puts data islands into the blanking, so control-token runs
   are shorter.
3. Optional and risky: change the output mode with hdmi2. This pulses
   dynclk LOCKED, which resets all of dvi2rgb and the capture path. If
   the capture comes back at once, a reset fixes the problem. Risk: this
   also resets the capture VDMA. Do it only while the capture is idle
   (frozen). The worst result is a reboot.

### Robustness BD changes (task 3, not urgent)

- Add one AXI GPIO for capture control, at a NEW address (an addition
  only; the address contract stays). Output bits: dvi2rgb `pRst`
  (restart alignment), capture-path reset, HPD_2.
- Connect `vid_io_in_reset` to NOT `pLocked`.
- Disconnect the capture-path resets from the dynclk lock. Use a
  `proc_sys_reset` and the new GPIO bit.
- Send the decoder status to the spare GPIO ch1 bits [31:15] at
  0x4120_0000 (bits [5:0] are the user GPIO, see "User I/O"):
  `pRdy[2:0]`, `pVld[2:0]`, alignment error. This needs new
  ports in the local `IP_dvi2rgb` fork.
- Later, in the daemon: when `pL=1` and there are no frames for more than
  200 ms, pulse `pRst`. If that does not help, pulse HPD, so that the
  source reads the EDID again and restarts its output.

## 2. Vivado project as Tcl

Status 2026-10-19: scripts done (`hw/export_bd.tcl`, `hw/build.tcl`,
`hw/README.md`). The BD netlist from the Tcl is identical to the live one,
except the K17/E19 GPIO lines moved from bits [7:6] to [5:4]. Full build:
same utilization and same timing character as the live impl_2. Export
round trip is clean. Open: hardware test of
`build/ebaz4205_2out1in/ebaz4205_2out1in_20261019.bit`. Notes below are the original plan.

- Use `write_bd_tcl` for the BD. Write `build.tcl` to create the project,
  set the IP repo paths, add the module-ref RTL (`div16_8_recip`,
  `dds_axi_interface`) and the XDC, source the BD Tcl, run synth/impl,
  and write the `.bit`, `.bit.bin` and `.xsa`.
- IP sources to include: `ip_repo/mixer_1_0`, `IP_rgb2dvi`,
  `IP_axi_dynclk`, `IP_dvi2rgb`, and the external Digilent
  vivado-library dependency (commit `d70ab01c`; see
  `vivado-library-dvi2rgb.patch`).
- Rebuild in a NEW directory. Do not touch `Vivado/`. Compare the
  generated `ebaz4205.v`, the utilization and the timing with the current
  build.
- One BD Tcl per variant, with a shared XDC and per-variant XDC parts.
- Run Vivado with `vivado -mode batch` (the GUI Tcl console can wedge).
- In the same build, generate `hw_map.h` from `get_bd_addr_segs`. This
  makes the address map one source of truth for C code and scripts.

## 5. C code without Vitis

DONE 2026-10-19 (see `sw/README.md`): `sw/Makefile` builds debazd, dzctl,
libdz, fbfeed and hdmi2 with the Vitis gcc (no project, no BSP). hdmi2 has
the same symbols as the Vitis build. Host self test: `make -C sw test`.
VS Code remote gdb: `sw/tools/vscode/`. Open: replace `xparameters.h` in
hdmi2 with `hw_map.h`; split hdmi2 bring-up into a library for debazd.
Original plan below.

- Build all Linux applications with plain Makefiles in `sw/`, as
  `sw/oscreg` does. Compiler:
  `/home/aescape/Xilinx/Vitis/2022.2/gnu/aarch32/lin/gcc-arm-linux-gnueabi/bin/arm-linux-gnueabihf-gcc`.
- Move hdmi2 from `Vitis/hdmi2` (and jerkspace) to `sw/hdmi2`. Split the
  setup code (dynclk MMCM tables, VTC, VDMA start order) into a library
  that the daemon can use.
- Replace `xparameters.h` and the hand-copied addresses with the
  generated `hw_map.h`.
- Live debugging without Eclipse: `gdbserver` and `gdb` are on the
  target, and the toolchain has `arm-linux-gnueabihf-gdb`. On the target:
  `sudo gdbserver :2345 ./hdmi2.elf`. On the laptop: a VS Code
  `launch.json` (cppdbg, `miDebuggerPath` = the toolchain gdb,
  `miDebuggerServerAddress` = the target link-local address + `:2345`).
  Build with `-g -O0` for debugging.
- Put the target-side scripts in the repo: `nudebaz.sh`, `onlySetup.sh`,
  `dumpPhase.sh`, `updownPhase.sh`, `wigglePhase.sh`, `wompPhase.sh`,
  `wumpPhase.sh`, `wMem.sh` (now only in `/home/ebaz`).
- Vitis is necessary only if we want a baremetal application. PetaLinux
  builds the FSBL.

## 12. Mixer video functions (2026-10-26)

What the hardware gives (CLAUDE.md "Colour matrix math"): HDMI_0's video goes
through a 3x3 matrix of UNSIGNED gains (1.0 = 0x10000, no saturation); the
9 mixer channels make the gains, per pixel, from HDMI_1's pixel. HDMI_1's
pixel itself never reached HDMI_0's output before the key.

### Colour matrix: hue shift and colour map (software, done)

`sw/debazd/fx.c`, works on every bitstream (mode 4 = constant K on all 9
channels; it replaces the boot setup's band-clip channels until the next
mixer setup):

- `/fx/hue deg [gain]` - rotation about the grey axis. Without negative
  gains, the negative terms are clipped and each row is scaled to 1.0:
  exact at 0/120/240 deg (permutations), darker and less saturated between
  (60 deg: pure red -> half-bright yellow).
- `/fx/map 0xRRGGBB 0xRRGGBB 0xRRGGBB` - where input red, green and blue
  go (the matrix columns). `/fx/matrix` 9 values, `/fx/identity`.
- `/fx/wrap 1` - allow row sums > 1.0 (bright colours wrap: an effect).
- Next: an LFO target (`/fx/hue $0`) for a hue cycle; a UI card in dzweb.
  For full-saturation hue rotation, the gateware needs signed gains
  (xbip_multadd c_a/c_b type signed + a clamp after the sum, ~30 LUT/lane).

### RGB colour key (gateware, simulated 2026-10-26, test on hardware next)

In the mixer IP (coreRevision 22), in spare control bits, no new register:
per channel CTRL_1 [1] KEY (the channel's lo..hi band joins the mask, AND)
and [2] SRC (compare HDMI_0's video instead of HDMI_1); channel 0 CTRL_0 [8]
invert and [9] fill from stream B. A 24-bit colour box = ch0 R, ch3 B, ch6 G.
In the box (XOR invert), HDMI_1's pixel replaces HDMI_0's matrix result,
before colorGainMain; a registered 2:1 pixel mux, no DSP. Default test =
HDMI_1's pixel; `/key/invert 1` = classic green screen (HDMI_1's green parts
show HDMI_0); `/fx/key/source 1` = test HDMI_0 ("HDMI_0's blue sky becomes
HDMI_1"). The same rework removed the mixer's duplicate output-register stage
(measured: FF 17411 -> 17100, slices 4302 -> 4209; Vivado had already merged most of the copies); an equivalence simulation against the old mixer passes
(`hw/sim/run_mixer_tb.sh`).

Deployed 2026-10-26 with fpga_manager (`sw/tools/plreload.sh`, capture
soft-reset first; the network stayed up): both display VDMAs run, vsync 60.03
Hz, capture re-armed, all key fields read back. Picture NOT yet checked (the
user was away). `sw/tools/keytest.sh` sets up the test below; after a reboot,
first `cp /home/ebaz/ebaz4205_2out1in_20261026_key.bit.bin /tmp/` + plreload.

Test plan on the board (`artifacts/ebaz4205_2out1in_20261026_key.bit`; stop
capture first):
1. Key off: the picture is unchanged (only 1 px later). Run the boot mixer
   setup and the usual effects: same look as before.
2. Solid colours: `/draw/0/solid 0 255 0` on display 0's slot, a movie on
   display 1; `/fx/key/source 1` + `/fx/key/color 0x00ff00 30` -> display 0
   shows HDMI_1. Then `/fx/key/source 0`: key on HDMI_1's own colours.
3. Movie on both; key a colour range of the movie; check `/key/invert`.

Timing (routed, 2026-10-26, PXL_CLK constrained at 10 ns): pixel WNS -7.14
ns (20261025 build: -7.59), TNS -1262 (was -1519); worst path is still the
dormant mode-1 MAC (stream-B BRAM -> dout_r). Into the new mux register:
13.8 ns (the 3-DSP matrix chain; passes at 720p30, 0.3 ns over at 720p60);
after it: +3.6 ns slack into colorGainMain. HDMI_1 encoder paths meet (+3.5).

Next steps for the key:
- Soft edge: a per-pixel alpha from the distance to the box (one 8x8
  multiply per lane = 3 DSP, or 2-bit steps in LUTs).
- Key in YCbCr/hue space (chroma key independent of brightness): an RGB ->
  hue/chroma stage in LUTs before the comparators.
- Key mask as a matrix gain source (a mixer mode "K if keyed"), so the
  matrix effects apply only inside or outside the key.

## 13. Linux audio: an ALSA card for the HDMI and I2S audio (design, 2026-10-27)

Why: with a real ALSA card, standard software works without our own daemon:
aplay/arecord, amixer + alsactl (installation setup saved and restored at
boot), ffmpeg `-f alsa`, synthesis software, network players (snapclient,
shairport-sync, GStreamer, PipeWire). Today the audio paths are PL-only (HDMI_2
loop, I2S in, test tone); Linux cannot play into them or record from them.

### What the card looks like (proposal)

Card `DEBAZ` (`/proc/asound/cards`), one PCM device per stream, so every
application can name its output (`hw:DEBAZ,0` etc.):

| PCM | Direction | Stream |
| --- | --- | --- |
| 0 "HDMI 0" | playback | HDMI_0 audio |
| 1 "HDMI 1" | playback | HDMI_1 audio |
| 2 "HDMI 2 In" | capture | audio from the HDMI_2 source |
| 3 "I2S" | playback + capture | the user I/O lines (DAC / ADC) |

All S16_LE, 2 channels, 48000 Hz only (the one format of the design; ALSA's
plug layer converts other formats in software). One PCM per stream rather
than subdevices of one PCM: clearer names for applications and amixer.

amixer controls (all map onto registers that already exist, so installation
routing is `amixer`/`alsactl` instead of debazd fields):
- `HDMI 0 Source`, `HDMI 1 Source`: enum {Linux, HDMI 2 loop, I2S in, Test tone, Off}
- `HDMI 0 Mode`, `HDMI 1 Mode`: enum {DVI, HDMI} (TX_CTRL/TX0_CTRL bit 0)
- `I2S Out Source`: enum {Linux, HDMI 2 in, Off}; `I2S Clock Follow` switch (steering)
- `HDMI 2 Hotplug` switch (RX_CTRL[2]), read-only `HDMI 2 Locked`, `HDMI 2 Peak L/R`
- Volume: softvol in `/etc/asound.conf` per device (no multipliers in the PL:
  DSP 91 % used); dmix per output so several programs can play at once.

### Hardware (gateware) needed

Small, all in `pl_io` / `hdmi_audio_regs` (no DMA, no new AXI port):
1. A 48 kHz pacer on FCLK0 (fixed NCO from the 100 MHz crystal clock). It
   takes the place of the pixel-clock NCO for everything that Linux feeds, so
   the rate no longer depends on the video mode (`fs_inc` then only serves
   the test tone).
2. Per playback stream a FIFO (64 x 32 bit, LUTRAM) written through one
   AXI-Lite data register; the pacer pops one word per sample and feeds the
   existing source selectors (`Linux` = this FIFO).
3. A capture FIFO from `hdmi_rx` samples (rx clock -> FCLK0).
4. Level registers + one interrupt (FIFO half empty / half full) on a spare
   IRQ_F2P input (HDMI_0's concat has spare inputs).
Estimate: 150-250 LUT. Slices are at 96.6 % (2026-10-27): it should fit; if
not, do the resource savings of section 11 first.

**DONE in RTL + simulation (2026-10-27, build `pcm`):** as above, but the
FIFOs are block RAM, 512 x 32 each (4 of the 5 free BRAM18;
`hw/rtl/pl_io/dz_bram_fifo.v`): 10.7 ms of audio per stream, so the driver
can use periods of up to ~240 frames. Capture comes from the HDMI_2 receiver
(`hdmi_rx`), I2S capture is not in it yet (the I2S input still goes only to
the HDMI outputs). Interrupt = HDMI_0/In4 = IRQ_F2P[7] = GIC SPI 36 (DT
`interrupts = <0 36 4>`, level high). Routing: I2S_CTRL [6] HDMI_0 = PCM 0,
[5] HDMI_1 = PCM 1, [7] I2S DOUT = PCM 2 (these win over the other source
bits). A running stream with an empty FIFO sends silence and latches an
underrun. Registers (hdmi_audio_regs 0x43C6_0000):

| Offset | Name | Content |
| --- | --- | --- |
| 0x60 | PCM_CTRL | [3:0] run (0 HDMI_0, 1 HDMI_1, 2 I2S, 3 capture), [11:8] write 1 = flush |
| 0x64 / 0x68 / 0x70 | PCM0/1/2_DATA | write one frame {R[31:16], L[15:0]} |
| 0x6C | CAP_DATA | read = oldest captured frame, and removes it |
| 0x74 / 0x78 | LEVEL01 / LEVEL2C | FIFO levels {PCM1, PCM0} / {CAP, PCM2}, 10 bits at [25:16] / [9:0] |
| 0x7C | IRQ_STATUS | [3:0] live level condition (playback level <= threshold, capture level >= threshold), [7:4] xrun latch, write 1 to clear |
| 0x80 | IRQ_EN | mask for IRQ_STATUS [7:0] |
| 0x84 | PCM_FRAMES | 48 kHz pacer count |
| 0x88 / 0x8C | THRESH01 / THRESH2C | thresholds, 9 bits at [24:16] / [8:0] |

Driver sequence per playback stream: flush, pre-fill up to 512 frames, set
the threshold (e.g. 512 - period), set run, enable the level IRQ; in the
IRQ, write frames until the level is above the threshold (or disable the
bit when the ALSA buffer has no more data). Test: `sh
hw/sim/run_pl_io_tb.sh` (`pcm_tb`: all four streams in order at 48 kHz,
level IRQ, underrun IRQ + silence + clear, flush).

### Kernel driver (`debaz-audio`, out-of-tree module, PetaLinux recipe)

**WRITTEN + TESTED on the board (2026-10-28, test overlay + insmod; bitstream
edid2):** `meta-user/recipes-modules/debaz-audio/`, DT node in
`system-user.dtsi` (test: `hw/dt/debaz-audio.dtso`). Card DEBAZ, PCM 0 HDMI 0,
1 HDMI 1, 2 HDMI 2 In (capture), 3 I2S; controls `HDMI 0 Route`, `HDMI 1
Route`, `I2S Route` = Auto (Linux while the PCM runs) / Linux / Other.
Results: 60 s file (ffmpeg -f alsa, full buffer) 0 ALSA + 0 FIFO underruns,
~5 % CPU, ~1400 IRQ/s; capture 5.00 s exact, real levels; live loop
capture -> playback 5-6 ALSA underruns per 30-60 s (ffmpeg keeps only ~6 ms
in the playback buffer in a live loop: an application setting); drain ends
on time; plreload unbinds/binds the driver around a PL load. Lessons: the
playback pointer must be the PLAYED position (moved - FIFO level), moves
are limited to appl_ptr, the playback underrun latch must NOT be an
interrupt (it sets again every 48 kHz tick while empty = interrupt storm),
starving = threshold 0 so the empty FIFO reports the end of a drain.
Buffer max 16384 frames (341 ms).

**IN THE IMAGE + TESTED with alsa-utils (2026-10-28 evening, image of
commit e6fde117 on the second board, bitstream edid2):** the card binds at
boot (4 s), no overlay or insmod. All heard on the HDMI0 audio extractor.
| Test | Result |
| --- | --- |
| `aplay -l`, `amixer -c DEBAZ` | 3 playback devices; controls shown as `HDMI 0`, `HDMI 1`, `I2S` (the simple mixer drops "Route"), items Auto/Linux/Other |
| `speaker-test -c 2 -t sine` on hw:DEBAZ,0 (440 Hz) and hw:DEBAZ,1 (1800 Hz) at once | both complete, L then R; it takes 4 x 4096 frames (the maximum buffer) |
| Route during playback (`amixer sset "HDMI 0" ...`) | idle Auto 0, playing Auto 1, Other 0 (silence), Linux 1, stopped Linux 1, stopped Auto 0 |
| `aplay` WAV (440 Hz left, 1800 Hz right) | plays; `plughw` resamples 44.1 kHz |
| `arecord -D hw:DEBAZ,2 -d 5` | 5.00 s, mean -18.4 dB from the laptop |
| `arecord \| aplay` HDMI2 -> HDMI0, 30 s, `-B 100000` both | 0 underruns / overruns (the earlier ffmpeg loop underruns came from its ~6 ms buffer) |
| I2S PCM hw:DEBAZ,3 (`/i2s/on 1`, no DAC) | drains at 48 kHz (5 s in 5.08 s), route bit 7 follows Auto |
| `alsactl store` / `restore` | route saved and restored; `alsa-restore.service` restores at boot and stores at shutdown (/var/lib/alsa/asound.state) |
**OSC + web control (2026-10-28, tested on the board):** debazd `sound.c`
(`/audio/out/<n>/source`, `/audio/play|stop|rec|rec/stop|status`, files in
/home/ebaz/audio), `/movie/<s>/play name fps audio-mask` (the movie's own
audio track to 1 HDMI 0 / 2 HDMI 1 / 3 both / 4 I2S), dzweb Media "Audio"
folder + the Audio tab (sources, play, record, input meters). Tested: auto
route bit 1 while a file plays / 0 after; 5 s recording exact; loop + stop
(immediate); movie mask 1 -> PCM 0 runs, mask 3 -> PCM 0 + 1; sources read
back after a debazd restart; web list / upload / delete. Details: sw/README.md.
**HDMI_2 audio after a hot-plug (2026-10-28, second board):** after a
physical replug the input delivered 38959 samples/s instead of 48000 with
CLEAN samples and clean video (1600x1200, 0 short lines): hdmi_rx drops a
subpacket with a BCH error (a packet with a header error), so the link had
bit errors on the data lanes - a marginal dvi2rgb alignment. An HPD replug
fixed it (3 of 3: ~48000/s). debazd now watches the rate (audio.c,
`/audio/rx/rate`, `/audio/rx/auto`): off by > 2 % for 3 s -> replug, at most
every 30 s. TODO gateware: count header / subpacket ECC errors (RX_STATUS)
for an exact link-quality value (errors that cost no samples too), and
check the alignment margin of dvi2rgb (kBlankTimeoutMs 2 ms) on this board.
(The full-scale peaks seen at the same time were the laptop volume.)
Notes: `alsactl` is in /usr/sbin (not in sudo's PATH: use the full path);
the UCM warning of alsactl ("failed to import hw:0 use case configuration")
is harmless (no UCM file for this card). A driver bind starts the controls
at Auto: plreload.sh runs `alsactl restore DEBAZ` after its re-bind
(commit c5953a19). Open: dmix/softvol `/etc/asound.conf` (one program per
PCM today), an ALSA control for the HDMI mode of an output (still
`/audio/tx*` in debazd), debazd leaving I2S_CTRL routing to the driver. debazd's
`/pcm/to_hdmi*` fields write the same I2S_CTRL bits: use one or the other.

- Platform driver, `compatible = "debaz,hdmi-audio-1.0"`, node in
  `system-user.dtsi` (REMOVE_PL_DTB: written by hand): reg 0x43c60000
  0x10000, the interrupt above. Registers an ALSA card (no ASoC needed: a
  plain `snd_card` + `snd_pcm` with vmalloc buffers).
- Data transfer by CPU (PIO): the IRQ handler copies one period (e.g. 32
  frames) between the PCM buffer and the FIFO data register and calls
  `snd_pcm_period_elapsed`. Cost: one AXI-Lite access per stereo frame,
  48k/s per stream, a few % CPU per stream. If that is too much later: an
  AXI master that reads a DDR ring buffer (S_AXI_GP / ACP; HP3 stays free for
  the third channel).
- kcontrols for the routing above, written to the same registers.
- Ownership: the driver owns 0x43C6_0000; debazd keeps reading the status
  fields but leaves the routing to ALSA when `/proc/asound/DEBAZ` exists.

### PetaLinux / rootfs

- DONE 2026-10-28: recipe `meta-user/recipes-modules/debaz-audio`
  (module.bbclass, `KERNEL_MODULE_AUTOLOAD`), the DT node in
  system-user.dtsi, rootfs alsa-utils (aplay/arecord, amixer, alsamixer,
  alsactl, speaker-test, alsaloop); `alsa-restore.service` is active.
- `/etc/asound.conf` (in the debaz-audio recipe, 2026-10-28, not built
  yet; installed by hand on the second board): default PCM = plughw:DEBAZ,0
  playback / plughw:DEBAZ,2 capture, default ctl = DEBAZ. Needed because
  alsa-plugins brings `99-pulseaudio-default.conf` (default = PulseAudio,
  no server in the image: `amixer` / `aplay` without -c/-D failed with
  "Connection refused"). TODO there: dmix + softvol per HDMI output.
- Kernel: CONFIG_SND and CONFIG_SND_PCM (already in the Xilinx defconfig);
  the 2023 Xilinx I2S / Audio Formatter / ADAU1761 fragment was removed
  2026-10-27 (no such hardware).
- Later, by need: ffmpeg with ALSA output (PACKAGECONFIG alsa), shairport-sync
  or snapclient (meta-multimedia), PipeWire.
- **Decision (user, 2026-10-28): no PulseAudio / PipeWire on the unit.** The
  complex sound design runs elsewhere (Max / Pd / Ableton / TouchDesigner);
  the unit plays, captures and routes, and later gets network audio, not
  much more. Estimate for PulseAudio here: 6-10 MB RAM, 1-3 % CPU per
  stream, 5-10 % per resampled stream, more latency, and its rewinds do not
  fit the FIFO driver - while a 720p movie already takes ~96 % CPU. Mixing
  and volume, when needed: dmix + softvol in /etc/asound.conf (no daemon).
  Network audio: one dedicated receiver (e.g. snapclient for synchronised
  multi-unit audio, or RTP / shairport-sync) that plays into hw:DEBAZ, chosen
  when the fleet work needs it. The alsa-plugins PulseAudio default is
  overridden by /etc/asound.conf; the plugin can leave the image (done:
  `meta-user/recipes-multimedia/alsa/alsa-plugins_%.bbappend`, not built yet).
- **MIDI (decision 2026-10-28):** live MIDI comes over the network. Kernel
  fragment `user_2026-10-28-midi.cfg` (not built yet): ALSA sequencer,
  seq-dummy, hrtimer, rawmidi, virmidi, plus snd-aloop for routing tools,
  all built in. Side effect: VirMIDI and Loopback are extra cards at boot,
  so DEBAZ may not be card 0 - always name it (`hw:DEBAZ,N`, `-c DEBAZ`;
  asound.conf does). Next, when needed: OSC -> synth (debazd passes
  /midi/... to e.g. fluidsynth's command interface; no MIDI stack needed),
  or rtpmidid (RTP-MIDI/AppleMIDI, needs the sequencer; no recipe yet).
  The synth itself: TBD.
- **Streaming audio to the fleet instead (estimate):** 48 kHz 16 bit
  stereo = 1.54 Mbit/s raw (about 1.6 with RTP/UDP headers). Unicast to 12
  units = ~19 Mbit/s from the sender, multicast = ~1.6 Mbit/s in total;
  the units have 100 Mbit/s ethernet. So streaming PCM is cheap; a synth on
  each unit only matters for independent, generative audio per unit.

### Order and test

Gateware 1-4 + simulation (a testbench with a model of the driver's FIFO
writes) -> build -> driver + recipe -> `aplay -D hw:DEBAZ,0 tone.wav` on the
HDMI audio extractor, `arecord -D hw:DEBAZ,2` from the laptop, `amixer -c
DEBAZ` for the routing, `alsactl store`.

## 14. DDS pattern engine `dz_osc` (design 2026-10-29)

Why: the plan of record was to make complex DDS patterns ("FM" patterns,
checkerboards) from the CPU, by writing the DDS increment many times per
frame. That does not work: an 8x8 checkerboard at 720p60 needs row edges
every 90 lines with about one line (22 us) of accuracy, and the wake-up
jitter of a 5.15 PREEMPT userspace thread is about 50-200 us (milliseconds
under movie / upload load); exact timing would need busy-waiting through
every frame (a whole A9 core). Edges inside a line (13 ns per pixel) are
impossible from the CPU. The CPU stays right for PER-FRAME control
(debazd's vsync thread, lfo.c: 60 writes/s); everything per line or per
pixel goes into the PL.

Facts (BD, 2026-10-29): both DDS compilers run on FCLK0 (100 MHz; CLAUDE.md
said HDMI_1's ran on PixelClk - not in this BD). The pixel clock comes from
FCLK0 (dynclk MMCM reference), so the DDS and the raster are frequency-locked
(rational ratio), not phase-locked: patterns roll unless reset by the raster.
Measured in the routed `fs` design: each DDS compiler uses **7 RAMB36 + 1
RAMB18** for its sine (32-bit phase, 16-bit output: 15 of the 58 BRAM tiles
for two sines), 67-75 LUT, 167-199 FF; each dds_axi_interface 28-30 LUT,
140 FF (a useless 2-FF synchronizer: both sides on FCLK0).

Decisions (user, 2026-10-29): 100 MHz (FCLK0) is the base clock; the DDS
gets the streaming control scheme (the phase every clock); the remaining
BRAM goes to a waveshaper / AWG; nothing is removed yet; one AXI port for
both DDS. The mixer MAC matrix + per-pixel feedback path is the core of the
device: never a candidate for removal (optimise it instead).

### Files (2026-10-29)

`hw/rtl/dz_osc/`: `dz_osc2.v` (top: one AXI-Lite port of 32 KB, channel 0
at +0x0000, channel 1 at +0x4000; shared raster synchronizers; the chain
inputs of each channel are the other channel's step / wrap pulses),
`dz_osc_ch.v` (one channel; register map in its header), `dz_sine_rom.v`
(GENERATED by `gen_sine.py`: quarter-wave 1024 x 16, registered case ROM,
no .mem file). Outputs per channel: wave (old sine leg), phase[31:16] (old
phase leg), the full phase without delay (event block); 3 clocks from the
phase. The DDS compiler is no longer needed (sine inside).

### Function (per channel)

- Owns the phase accumulator: phase = acc + POFF + line offset + frame
  offset + step phase; streams it every clock.
- **Segment sequencer**, 16 steps {START, DELTA (signed, per tick), LEN |
  KEEP | RST, PHASE}: square / pulse width / ramp / triangle are special
  cases; KEEP continues from the current increment; RST restarts the
  phase; one shot; restart at vsync.
- **Tick sources**: 24-bit prescaler on FCLK0 (the second divided
  frequency), hsync, vsync, line start (DE), the other channel's step or
  wrap (divider chains, cross-modulation), an external trigger.
- **Raster sync**: phase reset at hsync / vsync / line start (standing
  patterns), LINESTEP (per line: slants, diagonals), FRAMESTEP (per frame:
  scrolling), commit at vsync for PINC / POFF / CTRL (tear-free changes).
  Syncs come into FCLK0 through 2 FF: an edge moves by at most 10 ns
  (~0.75 px at 74 MHz).
- **Shapes**: sine, saw up / down, triangle, square, pulse (phase < PWIDTH),
  **AWG** (2048 x 16 table, indexed by phase[31:21]); output MSB flip
  (two's complement <-> offset binary); all aligned with the sine latency.
- Registers +0 PINC (bit 31 valid; a write without it is IGNORED, as
  before; reset 0x8000_0001) and +4 STATUS bit 0 stay compatible: all
  existing software keeps working. Full map in the file header. Step and
  AWG tables are write-only (one RAM port each; the software keeps a copy).
- Example, 8x8 checkerboard with no CPU: PINC = 8 cycles per line, phase
  reset at hsync, tick = hsync, steps {P,0,rows} {P,0,rows | PHASE 180 deg}.

Test: `sh hw/sim/run_dz_osc_tb.sh` (Verilator; ALL PASS 2026-10-29, both
channels): IDs and reset values of both channels, the old PINC rule,
square / ramp+triangle (KEEP) / one shot tick by tick, phase reset at
hsync, line and frame steps, commit at vsync, all shapes (own sine against
the gen_sine.py formula with the quadrant logic) and the phase outputs
clock-exact, AWG through AXI, channel 1 stepping on channel 0's step
pulses, external trigger, step RST.

Resources, one channel out of context (XC7Z010, placed + routed, 10 ns):
first version 877 LUT / 964 FF / 319 slices / 2 BRAM tiles (the AWG had 3
ports and was duplicated); after write-only tables, one table read address
(DELTA latched), 16-bit phase leg, commit shadows only for PINC/POFF/CTRL,
fewer pipeline registers: **677 LUT (84 LUTRAM, 19 SRL) / 784 FF / ~236
slices / 1 BRAM tile / 0 DSP, WNS +0.90 ns**.
**Both channels (`dz_osc2`, own sine): 1361 LUT (184 LUTRAM) / 1508 FF /
~469 slices / 2.5 BRAM tiles (2 AWG RAMB36 + ONE RAMB18: Vivado merged the
two identical sine ROMs into one dual-port RAMB18) / 0 DSP, WNS +0.71 ns.**
Against the parts it replaces (routed `fs`): 2 DDS compilers 142 LUT /
366 FF / 15 BRAM tiles, 2 dds_axi_interface 58 LUT / 280 FF, one crossbar
port ~30 LUT: **net ~+1130 LUT, ~+860 FF, -12.5 BRAM tiles, 0 DSP.**

### Plan

1. DONE in RTL: **dual-channel top, one AXI port** (`dz_osc2`): one 32 KB subordinate at
   0x43D0_0000, channel 0 at +0x0000 (the old HDMI_0 address), channel 1 at
   **+0x4000** (0x44D0_0000 disappears: the two windows are 16 MB apart, an
   AXI window must be aligned to its size). One AXI handshake, one set of
   raster synchronizers, internal chaining; one ps7_axi_periph port less
   (the crossbar costs ~30 LUT per port; a free M port suits the third-port
   rule). Software: libdz / dz_fields take bases from hw_map.h (generated);
   dz_fields gets channel 1's new offset; the old debazarosit.sh (not used)
   still writes 0x44D0_0000.
2. DONE in RTL: **own sine table**: a quarter-wave table, 1024 x 16 in one RAMB18 per
   channel (4096 points, spurs ~ -72 dBc: invisible), then the DDS
   compilers go entirely. Net with both channels: BRAM ~15 tiles -> 3
   (2 sines + 2 AWG = 3 tiles), **~12 tiles free**; minus the compilers and
   the old interfaces (~200 LUT, ~650 FF). Estimated net cost of the whole
   engine: ~+1150 LUT, ~+900 FF, -12 BRAM tiles, 0 DSP.
3. DONE 2026-10-29 (build `osc`, ON THE BOARD, details below the plan).
   **BD**: replace dds_axi_interface_0/1 + both dds_compiler_0 with the
   module reference (dz_osc2: top level, FCLK0; build.tcl reads the three
   files); wire wave_out to the old sine leg (div16_8_recip_0
   num), phase_out to the old phase leg (div16_8_recip_1 via the slice), the
   full phase to hdmi_audio_regs dds_phase (event block), VTC vsync / hsync
   / active_video in (shared VTC, discrete nets - see the IPI interface
   gotcha). Build, timing (FCLK0 has +0.5 ns; FCLK2 is the tight clock),
   hardware test.
4. **Software**: debazd fields + OSC presets that compute PINC from the
   measured pixel clock: /dds/<n>/square, /ramp, /triangle, /pulse,
   /checker cols rows, /seq/<i>, /sync, /linestep, /framestep, /shape,
   /awg (load a table from a file or a formula); a web card.
5. Later, by need: phase accumulator in the pixel clock domain (exactly
   raster-locked edges; costs logic in the congested region X1Y1) - only
   if the ~0.75 px shimmer is visible; the PWM as a channel of the engine
   (LED fades as ramp steps); HDMI_2 input vsync as a sync source.

### Step 3 result: dz_osc2 in the BD (2026-10-29, build `osc`)

`hw/bd_edits/2026-10-29_dz_osc2.tcl` (on the regs3 BD): the compilers, the
two AXI interfaces and both 32-bit phase slices (xlslice_4) out; new pins
HDMI_<n>/osc_wave, osc_phase; dividers' ce = xlconstant 1; dz_osc2_0 at the
top level on M07, ps7_axi_periph 10 -> 9 ports (audio M09 -> M08); address
0x43D0_0000, 32 KB. Software: sw/include/hw_map.h of build osc;
sw/lib/dz_hw.h maps HW_DDS_AXI_INTERFACE_0/1_BASE onto HW_DZ_OSC2_0_BASE +
0 / + 0x4000, so all old fields work (NEW software needs an osc bitstream:
on older ones channel 1 at 0x43D0_4000 is a bus error).

Build `osc` (default directives): LUT 12648 -> 13758 (+1110, as estimated),
FF 19673 -> 20530, BRAM tiles 45.5 of 60, DSP 73, **slices 100.0 %**;
FCLK0 +0.054, **FCLK2 -0.017 (1 endpoint, the capture S2MM datamover - the
known weak path, not dz_osc2)**, FCLK3 +0.067, pixel -3.389 (31). Timing
closure runs with other directives: build.tcl takes DZ_PLACE_DIRECTIVE /
DZ_ROUTE_DIRECTIVE from the environment. Four runs (routing AggressiveExplore
in all), FCLK0 / FCLK2 / FCLK3:
ExtraTimingOpt +0.079 / -0.333 / +0.389; Explore +0.431 / +0.006 / +0.485;
AltSpreadLogic_high +0.011 / -0.426 / +0.090; **ExtraPostPlacementOpt
+0.191 / +0.268 / +0.619** (pixel -3.485, 30) = artifacts/..._osc_epo, ON
THE BOARD. At 100 % slices the result depends on the run: every further
addition needs resource savings first (or a smaller dz_osc2: 8 steps).
Now the build.tcl defaults (place ExtraPostPlacementOpt, route
AggressiveExplore). Synthesis comparison on the same design (build machine;
LUT / FF / slices / FCLK0 / FCLK2 / pixel): default 13760 / 20530 / 4400 /
+0.191 / +0.268 / -3.485; AreaOptimized_high (all 73 per-IP runs) 12824 /
20404 / 4390 / +0.028 / +0.008 / -3.587; global synthesis 13656 / 20376 /
4392 / +0.344 / -0.073 / -3.365; global + AreaOptimized_high 12687 / 20237 /
4386 / +0.001 / +0.008 / -3.833. So area synthesis frees ~950 LUT (7 %) but
almost no slices - the slice count is packing / spreading, LUTs were at 78 %
before - and the timing margins become thin: not the default, an option
(DZ_SYNTH_DIRECTIVE) for a design that runs out of LUTs. Global synthesis
(DZ_SYNTH_MODE=global) needs a rename first: dvi2rgb and axi_dynclk both
define an entity SyncAsync with different content, and in one library
dvi2rgb becomes a black box (tested with axi_dynclk's renamed to
SyncAsyncDynclk on the build machine only; not in the repo).

Control sets (2026-10-29, routed osc_epo, `report_control_sets -verbose`):
**1012 control sets** for 4400 slices (Xilinx rule of thumb for 7-series:
~7.5 % of the slices = ~330), 639 of them with <= 9 registers. Registers
share a slice only with the same clock / enable / set-reset, so small sets
leave slices half used - this is why the slices are at 100 % with LUTs at
78 % and FFs at 58 %. Per block (sets / sets with <= 9 regs / slices with
registers / registers / registers per slice; 8 = full):
mixer_0 265 / 263 / 532 / 2154 / 4.0; dz_osc2_0 75 / 51 / 291 / 1422 / 4.9;
hdmi_audio_regs_0 59 / 43 / 222 / 909 / 4.1; HDMI_2 VDMA datamover 52 / 21 /
249 / 1153 / 4.6; v_tc_0 45 / 5 / 202 / 1332 / 6.6; ps7_axi_periph S00 35 /
10 / 189 / 823 / 4.4; axi_dynclk 32 / 30 / 47 / 281 / 6.0; dz_regs_0 31 /
29 / 69 / 281 / 4.1.
**The mixer register file is the largest single item:** 63 registers with a
write enable PER BYTE (WSTRB) = ~252 control sets of 8 registers. Proposal
(not done): word-only writes (accept WSTRB = 0xF only; the software writes
the mixer only with 32-bit accesses: dz_fields read-modify-write, devmem
32) -> 63 sets of 32 registers, ~270 slices instead of 532: **~260 slices
(6 % of the chip) free**, no software change. Check with run_mixer_tb.sh
(its AXI writes are full words?). Smaller: the same in hdmi_audio_regs
(~40 small sets) and dz_osc2 (shadow registers with own enables); dz_regs
keeps its byte writes (a feature, 29 small sets). Next to try after that:
opt_design control-set merging (`-control_set_merge`,
`report_qor_suggestions`).

**Tried 2026-10-29 (mixer coreRevision 24, word-only writes) - REVERTED.**
The change works (run_mixer_tb ALL PASS + a byte / halfword store is
ignored) and after opt_design the design is smaller: control sets 1012 ->
823, LUT 14645 -> 14451. But placement became unreliable: 5 of 6 runs
failed with "Placer could not place all instances" / "failed to commit all
instances" (directives ExtraPostPlacementOpt, Explore, EarlyBlockPlacement,
Default, AltSpreadLogic_medium); only ExtraTimingOpt placed, with FCLK2
-0.022 ns, slices still 100 % (the placer spreads over the whole chip: all
four clock regions 1100 / 1100 slices used in both designs). place_design on
the opt checkpoint lists no unplaced cell (only the logical VCC): the
legalization at the end fails, not one cell without room. The same
design before the change (osc) placed in 5 of 5 runs. Conclusion: at this
fill level a small change of the netlist decides between fits / does not
fit; the saving is kept as `hw/patches/mixer_word_writes_rev24.patch`
(git apply, then hw/repackage_ip.tcl ip_repo/mixer_1_0) for the day it
comes together with a real saving (pixel clock on BUFG, time-multiplexed
mixer MACs, an 8-step dz_osc2).

Board test (debaz-7130d5, 2026-10-29): both IDs "DOSC", PINC reset
0x8000_0001, the phase runs at PINC x 100 MHz; /dds/0/hz, /dds/1/pinc and
the event block phase work unchanged; on HDMI_1 (osc layer, gains 1):
square 0.5 Hz, vertical bars (square, 4 or 8 cycles per line, phase reset
at hsync) and an 8-row checkerboard (sequencer, tick hsync, 2 steps of 90
lines, step 1 PHASE 0x8000_0000, restart at vsync) - also cleanly on black
with the HDMI_1 video and feedback gains at 0. The "green on / off" of the
square over video = the packed-lane adders (intentional). Lesson: CTRL[19]
(MSB invert) only for the sine; on the unsigned shapes it leaves a step of
1 (0x8000 / 0x7FFF).

### Audit: how the old DDS outputs are used (2026-10-29, BD + generated netlist)

- HDMI_0 (DDS + dividers on FCLK0, adder + mixer on the pixel clock): sine
  (16 bit, two's complement) -> div16_8_recip_0 (UNSIGNED 16/8, den
  0x4121_0000 ch1[31:24]) -> c_addsub_0 (signed 16+16 -> 16, wraps; offset
  0x4121_0000 ch2[15:0]) -> mixer din3; phase[31:16] -> div16_8_recip_1
  (den 0x4120_0008[31:24]) -> mixer din4; phase[31:0] -> event block.
- HDMI_1 (DDS on FCLK0; dividers, adders, gains on the PIXEL clock): sine ->
  div0 (den 0x4123_0000 ch1[31:24]) -> c_addsub_0 (+ 0x4123_0000 ch2[15:0])
  -> colorGainOscSin; phase[31:16] -> div1 (den 0x4126_0000 ch1[31:24]) ->
  c_addsub_3 (+ 0x4123_0000 ch2[31:16]) -> colorGainOscPhase; per lane
  osc16 (signed) x gain8 (unsigned) -> lane = product[15:8] = (osc g / 256)
  mod 256; c_addsub_4 = OscSin + OscPhase; c_addsub_2 = feedback sum +
  c_addsub_4 -> hdmi_tx. (colorGainMain / colorGainFeedback1: 8x8, lane =
  product[15:8] = pixel g / 256.)
- **INTENTIONAL (user, 2026-10-29): the overflow / clipping / wrapping math
  is a feature** - it lets users make more complex waveforms from the
  inputs. These stages stay as playable "sliders" after the generators,
  even where the AWG / sequencer of dz_osc2 overlaps them: never "fix" them.
- Effects that come from the widths, not from "gain" / "divider":
  (1) the divider is unsigned on a signed sine: for den > 1 the negative
  half folds (only den = 1 passes the sine unchanged); (2) the oscillator
  gain wraps (g = 2 = bits [14:7] with a fold: a brightness fold /
  multiplier); (3) the offset adders wrap; (4) the 24-bit adders add three
  packed 8-bit lanes as one number: carries cross from G into B and from B
  into R (colour bleed); (5) clock crossings with no synchronizer: HDMI_1's
  16-bit DDS buses (FCLK0) into pixel-clock dividers, HDMI_0's divider
  outputs (FCLK0) into the pixel-clock adder: a torn sample = single-pixel
  noise (invisible on fast oscillators, rare sparkle on slow patterns).
- dz_osc2 fits bit for bit: wave = two's complement sine like the
  compiler's, phase_out = phase[31:16] like xlslice_4, so (1)-(4) and all
  current settings look the same. New: CTRL[19] gives an offset-binary sine
  (the divider then scales it without the fold); the other shapes are
  unsigned. (5) stays while the oscillator runs on FCLK0 (plan step 5).

### GPIO consolidation: `dz_regs` (2026-10-29)

The four AXI GPIOs that serve as register banks cost (routed `fs`) 63 / 63
/ 63 / 160 LUT and 222 / 222 / 222 / 453 FF (~1119 FF for ~260 FF of real
registers: the rest is AXI glue), plus four crossbar ports. `hw/rtl/dz_regs/
dz_regs.v` is one subordinate over 0x4120_0000-0x4127_FFFF (512 KB) with
the old GPIO addresses and register offsets inside (bank = addr[18:16]: 0,
1, 3, 6; reset values as the IPs; bank 0 ch1 = the input with 2-FF sync
and the change interrupt, GIER / toggle-on-write ISR / IER, to GIC 66; free
banks read 0 instead of a bus error), so software and the address contract
stay. New: byte / halfword writes (WSTRB) - nearly every field is byte- or
halfword-aligned, so one 8/16-bit store changes one field. Test: `sh
hw/sim/run_dz_regs_tb.sh` (ALL PASS). BD: `hw/bd_edits/2026-10-29_dz_regs.tcl`
(records every slice the GPIOs drove, replaces the GPIOs, new hierarchy
pins regs_main_ch1/2 (HDMI_0), regs_osc_ch1/2 and regs_fb_ch1/2 (HDMI_1),
ps7_axi_periph 13 -> 10 master ports; addresses unchanged). Software:
sw/lib/dz_hw.h maps the old HW_*_AXI_GPIO_* names onto HW_DZ_REGS_0_BASE
+ bank x 64K. Built and tested ON ITS OWN, before dz_osc2 goes into the BD.

Result (2026-10-29, build `regs3` = artifacts/..._20261029_regs3, ON THE
BOARD): three builds were necessary to get the timing back to the level of
`edid2`:

- `regs` (first): FCLK0 -1.6 ns, PS7 MAXIGP0 WDATA -> registers with no
  logic level: `S00_HAS_REGSLICE {4}` on ps7_axi_periph fixed it (+0.008).
  This build also decoded address bits [1:0], so CPU byte stores to +1..+3
  were ignored (found on the board): now the word address is decoded and
  WSTRB selects the bytes (testbench covers unaligned stores).
- `regs2`: FCLK0 -0.29 ns (71 endpoints) in the mixer AXI register file
  (axi_awaddr -> 63 x 32 clock enables, 9 ns of routing): mixer coreRevision
  23 registers the write (enable, word index, data, strobes; max_fanout 16)
  one clock after the handshake. Then dz_regs' read mux on ARADDR failed
  (-0.27 ns): the read address is now latched at accept, data one clock later.
- The bank 0 input crossings (HDMI_2 status, fid on FCLK2) need a false path
  to `dz_regs_0/inst/in_s1_reg[*]` (XDC; the AXI GPIO did not show them).

`regs3`: FCLK0 +0.396, FCLK2 +0.123, FCLK3 +0.228, no failing crossings;
pixel -3.388 (52 endpoints, the HDMI_0 matrix cone as in edid2); LUT 12648,
FF 19673, slices 98.75 %. Board tests (two boards): reset values, word /
byte / halfword writes at +0..+3, free banks read 0, the status inputs
follow hot-plug and lock, ISR set by a change; HDMI_0 goes black with
0x4121_0000 = 0 and loses only red with a byte store of 0 to 0x4121_0002
(seen on the monitor). Capture 1600x1200@30 and 1080p30 work (user, video
wall via dzweb).

Fit: slices are at 99.6 % with LUTs at 72.6 % (partly filled slices), so
Vivado can usually pack ~1000 more LUT, but placement and timing get
harder; FCLK0 logic is not region-locked (unlike the pixel clock in X1Y1).
If it does not fit: 8 steps instead of 16, or the per-channel options
(line/frame step) as build parameters.

## 15. Cues, scenes and shows (plan 2026-10-30)

Goal (user): debazd stores the state as a **cue** (snapshot of the
registers and the higher-level state), recalls it, and moves between cues
with a transition. A **scene** is a group of cues and a **show** a group of
scenes - organisation only, no transitions between scenes. Media (A/V) is
part of a cue. Driven by any OSC client; the web app is only a client.
No easing zoo: cut, linear fade, one smooth curve, dip to black.

### Data model (revised 2026-11-01: keyframes + deltas)

**State = a flat list of targets.** A target is one OSC address of debazd
with one value: a register field by name (`/mixer/3/k`, `/hdmi/1/gain/rgb`),
or a higher-level setting that has a single-value address (`/fx/hue/deg`,
`/disp/1/show`, `/disp/0/crop/x`, `/movie/0/file`, `/movie/0/vf`,
`/movie/0/vf/hue/h`, `/movie/0/trails`, `/ascii/2/cols`, `/dds/1/count`,
`/lfo/4/rate`, ...). The single-value setters of 2026-11-01 exist for this.
debazd gets ONE internal `state_dump()`: every subsystem lists its targets
as (address, typed value), in a fixed order (media before effects, so a
recall starts a movie before it sets that movie's filters). A recall =
those messages, dispatched inside debazd (the same code as from the
network). A diff = the targets whose value differs.

**Cue kinds** (decisions of the user, 2026-11-01):
- **keyframe**: ALL targets (registers, displays, media, movie effects,
  ASCII, DDS, LFOs) = a complete reset point. The first cue of every scene
  MUST be a keyframe: any scene starts on its own and in any order.
- **delta**: only the targets that differ from the resolved state of the
  cue before it. **Tracking**: a change stays until a later cue changes it
  again; editing an early delta changes the result of the later deltas up
  to the next keyframe (as on a lighting console).

**Resolve**: state(cue N) = the last keyframe at or before N in the scene
+ every delta after it up to N, applied in order (as I and P frames).
- `/cue/go <scene> <cue>` (any cue, any order): resolve, then apply the
  WHOLE resolved state (a fade moves only what differs from now).
- `/cue/next`: in order, apply only that cue's delta (a keyframe: all).
- `/cue/record <scene> <cue> keyframe|delta [name]`: keyframe = the dump;
  delta = dump minus resolve(previous cue), only the differences.
- `/cue/update`: re-record in the same kind; `/cue/resolve <scene> <cue>`
  -> the resolved targets (one reply each, debugging and the web app).

One JSON file per show, `/data/shows/<show>.json` (ext4 /data: small files
written often; the exFAT media partition is for media), parser cJSON (MIT,
one file, beside third_party/stb):

    { "show": "name", "bitstream": "...osc_epo", "scenes": [
      { "name": "intro", "cues": [
        { "name": "dark", "kind": "keyframe", "fade": 2.0, "curve": "linear",
          "targets": { "/mixer/0/k": 32768, "/disp/0/show": 0,
                       "/movie/0/file": "Moving_Left.mkv", "/fx/hue/deg": 30.0 } },
        { "name": "hue up", "kind": "delta", "fade": 4.0,
          "targets": { "/fx/hue/deg": 120.0 } } ] } ] }

Targets by group (what state_dump() lists; the sources exist except where
noted):

| Group | Targets | Source |
|---|---|---|
| fields | register fields by NAME, one canonical field per bit range, no action fields (issues 1, 2) | dz_fields read-back |
| displays | /disp/<d>/show, blank, seq, seq/rate, crop/x, crop/y | disp.c |
| media | /movie/<s>/file (+ fps, audio), /img/<s>/load (last image), /audio/play per output | dz_draw / sound.c (file-name state: new) |
| movie fx | /movie/<s>/vf, af (chains), trails, ghost, mosh, bloom (hold states), corrupt | dz_draw (as last sent) |
| ascii | /ascii/<d>/run (src or off), cols, mode, chars, font, color, fg, bg, level, invert, every | ascii.c |
| fx | /fx/hue/deg, gain; /fx/key/color, tol, source; /fx/wrap (matrix and key bits are fields) | fx.c |
| dds | /dds/<n>/pattern (count, rows, shift, shape), steps, AWG points | dds.c (tables: issue 8) |
| lfo | /lfo/<n>/shape, rate, frames, min, max, width, phase, curve, steps, mode, every, target, on | lfo.c (getter needed: issue 4) |

The show records the bitstream name: recall warns when it differs; targets
the running build lacks are skipped with a warning.

### OSC (debazd)

    /show/load s  /show/save [s]  /show/new s  /show/list
    /scene/add s  /scene/rename  /scene/delete  /scene/list
    /cue/record <scene> <cue> keyframe|delta [name]
    /cue/update <scene> <cue>   /cue/delete   /cue/move
    /cue/go <scene> <cue> [fade s] [cut|fade|dip] [smooth]
    /cue/next  /cue/back  /cue/stop  /cue/status
    /cue/list <scene>  /cue/get <scene> <cue>  /cue/resolve <scene> <cue>
                                -> one reply per item, then .../end
    /state                      -> one /state/target per target, /state/end

Replies item by item (as /fields): debazd's OSC packets are at most 8 KB,
a full cue is larger.

### Transitions

cut (all at the next vsync), fade N s (numeric fields linear, one step per
frame tick; "smooth" = S curve), dip (output gains to black, switch media
and displays, back). Per field KIND (a new attribute of the field table):
continuous (gains, offsets, linestep, PINC: interpolate; packed RGB per
lane), phase-like (poff: the short way round), discrete (modes, shapes,
tick, slot numbers, enables: switch at the start, or in the middle for
dip), action / never (see issue 1). Media in a fade: cut at the start
except with dip. /fx/xfade = the one real video cross-fade (HDMI_1 only).

### Issues found (to solve on the way)

1. No "action" flag in the field table: /hdmi/2/hpd_low (unplugs the
   source), /audio/rx/clear and the like must never be stored or written by
   a cue -> DZ_F_NOCUE.
2. Aliases (/hdmi/<n>/gain/rgb vs /r /g /b; /dds/<n>/hz vs /pinc vs
   /enable): a snapshot takes ONE canonical field per bit range, or a
   recall writes the same bits twice with different rounding.
3. LFOs and transitions - DECIDED 2026-11-01 (user): LFOs are free
   running. A cue sets them up, switches them on or off (their settings +
   on/off are targets), and an LFO left on may compete with a cue's fade
   (the LFO runs after the ramps each frame, so it wins). No special rule.
4. LFO settings cannot be read back (/lfo/<n> = value + on): lfo.c needs a
   getter for shape, rate, range, target, ...
5. No movie position / seek: a recall starts a movie at 0. Decision
   2026-10-30: no seek / ff / scrub on the board (render it into the
   media, or play from an HDMI source); play + pause only (pause via
   dzmosh, MPEG-4 Part 2 files).
6. No audio volume (sound.c): audio is cut-only until a software volume
   (pcmplay) or ALSA softvol (section 13).
7. Painted surfaces are pixels in debazd's buffer: optional per cue, saved
   as PNG (/surface/s/save, ~1 s, 1-3 MB per slot), recall = image load.
8. The write-only DDS tables are known only if debazd wrote them since it
   started: snapshot stores "unknown" then, recall leaves them alone.
9. Bitstream dependence (fields that an older build lacks): skip + warn.
10. Tearing: a cut writes everything right after vsync (dz_osc2 has its own
    commit-at-vsync; the rest via the vsync thread / frame tick).
11. The intentional wrap math makes some fades pass through flashes: an
    effect, documented, never "fixed".
12. Several units (later): a time-aligned go (FLEET.md); now a go is per
    unit.

### Steps

1. DONE 2026-10-30: `sw/debazd/trans.c` - ramps of fields in the frame tick
   (before the LFOs), linear / smooth, per lane for DZ_RGB, a new ramp on a
   field replaces the old; `/fx/xfade t [s] [smooth]` (HDMI_1: own gain =
   G - fb, fb = round(t G) per lane, ONE paired ramp so the sum is exactly G
   at every frame - two separate ramps could both round up to 256 = wrap),
   `/trans/field path value s [smooth]`, `/trans/stop`, `/trans/status`.
   Host tests: 26 consistent samples of a 1 s fade, 0 lane sums != 255;
   selftest.sh checks xfade-own/fb/query, trans-now/value/bad. On the
   board 2026-11-01: a fade ends with own + feedback = 255 per lane; the
   Effects tab has a "Cross-fade (HDMI_1)" card.
2. DONE 2026-11-01: `sw/debazd/state.c` - `state_dump()` over the groups
   media (movie settings, then `/movie/<s>/file`: new, plays or stops, the
   same movie playing = no change), displays (key /disp/<d>/source: show,
   capture or seq), ascii (`/ascii/<d>/run -1` = stop: new), dds tables
   (only if debazd wrote them), lfo (read-back in lfo.c), fields (no
   read-only, no /ev/ /pcm/, no action or measured fields, no Hz aliases;
   per register the widest field wins: computed, no flags in the table;
   RGB fields as 3 bytes). /fx/hue and /fx/key are not targets (they only
   compute mixer fields). OSC `/state`, `/state/snap|recall|diff [name]`
   (diff also reports `/state/gone`). Host: 471 targets, diff = exactly the
   changes, recall -> diff 0 (selftest state-diff/recall). Board: 467
   targets, 5 changes found, recall -> diff 0, another movie -> recall
   restarts the snapshot's movie; a recall takes < 60 ms (without a movie
   restart).
3. DONE 2026-11-01: `sw/debazd/cue.c` - record keyframe / delta (delta =
   dump minus resolve of cue n-1), resolve (last keyframe + deltas, a
   changed target keeps its place), go (only what differs from now), next
   (the cue's own targets; a keyframe = go; past a scene's end = the next
   scene), back, list / get / resolve / delete / name / fade, scenes, shows
   in DZ_SHOW_DIR (/data/shows; sim /tmp/dzshows) as JSON with targets as
   ordered ["key", "/address", args...] (own reader / writer, no cJSON: an
   outside download was blocked). A refusal changes nothing (a delta as cue
   1 made the scene first: fixed). /movie/<s>/vf|af: the same chain = no
   restart; only live options changed = sent live (table live_opt in
   dz_draw.c), no restart. Host: tracking, ripple, go in any order, save ->
   load = the same resolve (selftest cue-*). Board: 467-target keyframe,
   2-target deltas, a go 78-92 ms incl. dzctl, hue 0 <-> 120 between cues
   with the decoder PID unchanged, negate = restart, /data/shows/bench.json.
4. DONE 2026-11-01 (cue.c): each cue has fade secs, curve linear|smooth
   and transition cut|fade|dip (JSON "transition"); `/cue/go <scene> <n>
   [secs] [cut|fade|dip] [smooth|linear]`, `/cue/next|back [same]`,
   `/cue/fade <scene> <n> secs [curve] [mode]`, `/cue/stop`. fade: fields
   ramp in trans.c (RGB per lane) unless on/off, < 6 bits or a choice
   (/mode /shape /tick /reset /last /func /stream /vic /src /key); single
   floats and crop x / y ramp as messages each frame (cue_tick); strings,
   choices and the rest switch at the start. dip: the 5 output gain fields
   (HDMI_0 gain, HDMI_1 gain / feedback / osc sin / osc phase) to 0 in the
   first half, everything switches at the bottom, the gains rise to the
   cue's values; /cue/stop in the first half puts the gains back. A new go
   replaces a running one. Host: selftest cue-fading/faded/dip-down/done.
   Board: smooth 4 s fade (gain 236 -> 100, trails 0 -> 0.9, movie 15-16
   fps), 2 s dip (display switch at the bottom), show /data/shows/fades.
   LFOs on faded targets: by design (issue 3).
   Review 2026-11-01 - state no command could read back, now TRACKED as
   targets: movie pause; the audio file players (key /audio/out/<n>/file:
   /audio/play out file loop, or /audio/stop out; /audio/play of the file
   already playing = no restart) and each output's source (when known); the
   fan PWM incl. the software one (/fan/<n>/pwm hz duty invert, or 0;
   /fan/<n>/pwm got the optional invert argument that /servo uses); /fx/wrap;
   /capture/auto, /audio/fs/auto, /audio/rx/auto. Not targets: pixels
   (painting, images, sprites, issue 7) and actions (trigger, record,
   replug, recall). The dump: ~477 targets.
   Measured on the board (movie playing): debazd 4.4 % CPU idle, 6.6 %
   during a 10 s fade. First version: a dump 14 ms, dump + diff 26 ms, a
   cue go 30-58 ms - the target lists searched keys linearly (n^2/2 string
   compares per dump, diff and resolve). With a hash index (state.c): a
   dump 4.7 ms (register reads 1.2 ms of it), a cue go 4.8-6.2 ms.
   `/state/bench [n]` -> i:targets f:dump_ms f:diff_ms f:fields_ms; the go
   log line has its time. Replies: all replies to one received packet now
   go out as OSC bundles <= 8 KB (debazd.c out_msg) - a /state dump as 477
   single datagrams lost ~15 % at the receiver; now 477 of 477, also over
   the network (/fields 275 of 275). sw/Makefile: debazd/*.h were added to
   HDRS after the compile rule, so a header change did not rebuild debazd
   (a struct change gave a double free): fixed.
5. DONE 2026-11-01: storage redesign + web tab Cues. Decisions (user):
   a show FOLDER with looks by reference; record into the cue only; decimal
   cue numbers. Model (cue.c): keyframe = baseline + looks + its own set,
   delta = the cue before + looks + its set (tracking); a look = a named
   part-state used by reference (the same look in cue 1, 100, 150), its
   transition belongs to the cue. Files: /data/shows/<show>/show.json
   (scenes, cues: n, name, kind, looks, fade, curve, transition, set),
   baseline.json (taken at the first keyframe, /show/baseline),
   looks/<name>.json; targets as {"/address": value | [values]} (1 int, 1.0
   float, floats written as the shortest form that reads back the same).
   Engine changes for hand editing: key = address everywhere (new
   /disp/<d>/source, /dds/<n>/step/<i>, /audio/out/<n>/file; LFO rate +
   frames and ASCII chars + mode both always), a FIXED APPLY ORDER by kind
   (state.c rank_of: a file's order does not matter), /show/check (unknown
   address, argument types, missing movie / audio / look files, a scene
   starting with a delta), the mtime guard (a save refuses over a file that
   changed on disk since: /show/reload or "force"), every file .part +
   rename, show.json last, a save deletes only the looks deleted here.
   Interface pitfalls found and handled: adding a look drops the cue's own
   targets that equal it (else they hide later look updates); a delta
   recorded while not on the cue before it gets a /warning (it holds
   everything since that cue). The old single-file format is NOT read
   (/data/shows/bench.json, fades.json: test shows). Web: tab Cues (show,
   playback GO / Back / Stop + override, looks, cue table with transitions,
   inspector = OSC lines). Host: selftest cue-decimal/order, look-*,
   show-check; hand-edit test (refused save, reload, check found 3 planted
   errors, frames-before-rate applied right). Board: show demo (4 cues incl.
   1.5, look glow in 2 cues), check 0 issues.
6. Later: audio volume, saved surfaces, generated cues, several units.

## 16. Image sequences: a large folder of frames out of a display (plan 2026-11-01)

Goal: play a folder of drawn or stop-motion frames (hundreds to thousands
of images, far more than the 8 free frame slots) out of one display at a
variable frame rate, frame-exact, with stop-motion controls (hold, step,
ping-pong, timing sheet). Movies stay the tool for long footage; this is
for frames that are made one at a time.

### Measurements (2026-11-01, board debaz-7130d5, 720p output)

Test program: TurboJPEG (libturbojpeg.so.0, NEON, libjpeg-turbo 2.1) via
dlopen, decode to BGRX directly into a hidden slot (stride 7680). Test
files: `/media/debaz/bench/` (frames of a 720p clip, a 720p pan over a
photo with light and heavy grain, 1080p, a 4000x3000 photo, PNGs).

| Source | Bytes/frame | Decode | fps, 1 core | fps, 2 cores (idle) |
| --- | --- | --- | --- | --- |
| 720p JPEG, soft (movie stills) | 46 KB | 31 ms (25 with FASTDCT) | 32 | 62 (79 FASTDCT) |
| 720p JPEG, detail + light grain | 250 KB | 63 ms | 15.4 | 30.1 |
| 720p JPEG, heavy grain | 550 KB | 110 ms | 6 (SD card bound) | - |
| 1080p JPEG, soft | 65 KB | 85 ms | 11 | - |
| 4000x3000 photo, scaled 1/4 on decode | 2.3 MB | 530 ms | 1.7 | - |
| ffmpeg image2 sequence -> bgra (JPEG 250 KB) | | | 2.8 | |
| ffmpeg PNG sequence -> bgra | 0.45-2.6 MB | | 3-7 | |
| today's `/draw/<s>/img` (one ffmpeg per image) | | 0.8-1.7 s per image | | |

- Decode time follows the COMPRESSED size (Huffman decode), not the
  pixel count: a 1/4 scaled decode of a big photo is still slow.
- Decoding directly into the slot costs the same as into cached RAM; the
  copy from RAM to the slot would add 12 ms. Decode into the slot.
- With a movie playing on the other display (decoder + fbfeed ~1.5
  cores), one core is left: 24 fps (46 KB) / 9-15 fps (250 KB).
- SD card read: 10-11 MB/s. Limit = 10 MB/s / bytes per frame (250 KB:
  40 fps, 550 KB: 18 fps). Cold reads were serial with the decode in the
  test (+26 ms at 250 KB): read-ahead must hide them.
- RAM: 146 MB, ~87 MB available: a folder up to ~50 MB stays in the page
  cache after the first loop; decoded frames do NOT fit in RAM
  (3.7 MB each). The reserved memory has 8 free slots (12 minus 0, 2,
  capture 4, black 11).
- ffmpeg is the wrong tool here (no NEON in its MJPEG decoder and
  bgra conversion, a process per image). PNG decode is 5-10x slower than
  JPEG at the same picture: convert on the host.

### Design

**Files.** One folder per sequence in `/media/debaz/anim/<name>/`. Frames
= `*.jpg` (main) and `*.png` (slow, allowed), natural sort order
(f2 < f10). Optional `timing.txt` = a timing sheet: lines `<file> [frames]`
(frames at the sequence rate, "on twos" = 2; a file may come back) and `# fps 12`; without it every
file is one frame at the set fps. mkmedia gets `-A` (sequence mode): any
image format ffmpeg reads -> baseline JPEG, display size, 4:2:0, q 85,
numbered in the source order; `-A` also reports bytes per frame and the
expected fps from the table above.

**Player (debazd `anim.c`, one per display).**
- A ring of 3 slots per player (2 players = 6 of the 8 free slots): one
  shown, up to 2 decoded ahead. Decode worker threads (normal priority,
  one per player; a single player may use 2 workers on 2 frames at once).
- Decoder = new `lib/dz_img.c`: TurboJPEG and libpng (simplified
  `png_image` API) by dlopen (no headers in the Vitis toolchain; a missing
  library = that format off, with an error). Output fit to the display
  size: TurboJPEG scale factors 1/1 .. 1/8 (the largest that fits), then
  centred with black bars; no fine resize (mkmedia makes the right size).
- Read-ahead: `posix_fadvise(WILLNEED)` on the next 4-8 files.
- Clock: the vsync thread (frame-exact, as `/disp/<d>/seq`) adds fps / output
  rate per vsync and flips when the sum passes 1 (any fps 0.1-60, "on
  twos" without a timing sheet). The flip uses the existing front-slot
  change of disp.c, so crops, blank and the effects work as for any slot.
- Late frame (not decoded at its vsync): `late hold` (default: wait, never
  lose a drawn frame; the time stretches) or `late skip` (keep time, drop
  frames: for sequences with sound). Status counts late frames.
- Short loops: if a sequence has <= ring frames, decode once and run from
  the slots (CPU 0, like `/disp/<d>/seq` today).
- Modes: loop, once (end = hold | black | home), pingpong, random;
  range in..out; reverse. Random access is free (a file per frame): frame
  n, step +-1 while paused = scrub.

**OSC (`/anim/<d>/...`; `/disp/<d>/seq` keeps its slot flipbook).**
`play "name" [fps]`, `stop`, `pause [1|0]`, `fps f`, `mode loop|once|
pingpong|random`, `end hold|black|home`, `range in out`, `reverse 0|1`,
`frame n`, `step n`, `late hold|skip`, `ahead n` (read-ahead), and the query
`/anim/<d>` -> name, frames, position, fps set, fps real, late count,
decode ms mean / max, state. `/files anim` = folders with frame counts.
Tracked in `/state` (name, fps, mode, end, range, late, playing; position
only when paused) so cues start and stop sequences. Optional sound: the
existing audio player started with the sequence (`late skip` to stay in
sync).

**Web.** Media tab card "Image sequence": folder list (frames, MB, expected
fps), transport, fps slider, mode, late policy, scrub slider, live status.
Upload of a folder = dzweb `/media` PUT per file into `anim/<name>/`.

**Boot run mode.** An installation that only plays a sequence: a cue that
starts it (task 17) + "start a show / cue at boot" in dzstart.conf (open
item, also for other shows).

### Budget and rules for artists

- 720p JPEG <= ~150 KB per frame (q 85, little grain): 20+ fps with a
  movie on the other display, 30+ on an idle board.
- 2 sequences at once (one per display) share the 2 cores: 250 KB
  frames ~15 fps each.
- 1080p: 3x the cost per pixel at the same quality; plan 10 fps per core.
- Grain/noise is the most costly content (2x the bytes, half the fps).

### Steps

1. DONE 2026-11-01: `lib/dz_img.c` (TurboJPEG + libpng by dlopen, fit,
   decode into a slot; JPEG encoder); `/draw/<s>/img` uses it for JPEG/PNG
   (ffmpeg stays the fallback for other formats).
2. DONE 2026-11-01: `debazd/anim.c` (ring of 4 slots per display, 2 decode
   threads, read-ahead, vsync clock in disp.c, modes, late hold|skip,
   resident short loops, timing sheet, OSC, status, state + cues, `/files
   anim`); selftest anim-* (22 checks: pixels, borders, PNG, sheet, recall,
   save / undo).
3. DONE 2026-11-01 on the board (sdly bitstream, 720p60): one display
   clip46 (46 KB) 30 fps = 30.01 real, 0 late; 60 fps -> 45 (decode-bound,
   late hold stretches); pan250 (250 KB) 15 / 24 fps exact, 0 late;
   grain550 (550 KB) 12 fps exact (23 % I/O wait). Two displays at once:
   clip46 30 + 30 = 29.8 + 30.0; pan250 15 + 15 exact; pan250 12 +
   grain550 8 exact; pan250 24 + clip46 24 -> 18 + 23.5 (over budget).
   1000-frame folders DONE 2026-11-01 (cold page cache): grain1000 (129 KB,
   127 MB > the 87 MB free RAM) 24 fps = 24.27, 0 late, decode 43 ms;
   long1000 (41 KB) 30 fps exact; next to a 12 fps 720p movie on display 0:
   grain1000 15 fps exact, 24 fps -> 24.3 with 4 late (hold) / 23.8 (skip);
   the movie kept its 12 fps, 0 video events.
4. Frame capture DONE 2026-11-01 (the request: build a folder from the web
   for stop motion or drawn animation): `/anim/save <folder> [slot|capture|
   disp0|disp1] [quality]` adds the next fNNNNN.jpg (720p 78 ms: copy out of
   the slot 24 ms + encode/write 51; 1080p input 205 ms), `/anim/undo`; a
   display that plays the folder reloads. The reply ends with the file size;
   web: quality slider + size + expected fps per save. DONE later the same
   day: mkmedia `-A NAME [-j Q] [-r fps] [-u]` (folders / images / movie
   frames -> one numbered sequence, cjpeg at the exact quality, parallel;
   1002 frames in 3-17 s); web upload of a folder or files (Media tab "Add a
   sequence": drop / pick, natural order, rename, fit + JPEG in the browser,
   24 files/s measured); `/anim/delete`; onion skin `/anim/<d>/onion folder
   [opacity] [frames] [src]` (the capture or a slot under the last 1-3
   frames; NEON blend; 1080p input on 720p: 19.5 fps with 1 frame, 12.5 with
   3; a save reloads it; web Save frame card "onion" row). Lesson: a 64-bit
   division per pixel (nearest resample) is a libgcc call on the A9: 330 ms
   per frame; a column table per frame: 70 ms; C blend 32 ms per layer,
   NEON 14.
5b. DONE 2026-11-01 (user requests): timing sheet = a hold on each save
   (`/anim/save ... hold`) + editor (Paint "Timing sheet…": thumbnails via
   dzweb `/media/anim/<folder>/<file>`, hold, move, repeat, remove, raw text;
   `/anim/sheet`, `/anim/sheet/put` in parts: OSC packets are 8 KB). Paint
   tab: full colour picker (colorpick.js), Live / Batch (local undo / redo,
   Send replays in order; tested: an undone stroke never reaches the board),
   Brush card (sample, presets, big size / hardness / opacity / tolerance),
   paint bucket `/draw/<s>/flood` (dz_shape_flood: scanline mask, the slot's
   solid / linear / radial fill), eyedropper, brush outline cursor, keys.
5. DONE 2026-11-01: web Media tab "Image sequences" card (both displays:
   folder, play / pause / step / stop, fps, mode, late, scrub, live status),
   Paint tab "Save frame (animation)" card (folder, source, quality, Save
   = Ctrl+Enter, Undo, preview loop).
6. Image (recipe debaz-sw): `libturbojpeg` + `libpng` in RDEPENDS (DONE
   2026-11-01; both are in the 2026-11-01 sandbox image; the Oct 28 card
   has libturbojpeg but NO libpng: PNG off there).

Lessons: `dz_slot()` checks the reservation (/proc/iomem) on EVERY call:
cache the pointer (a per-row call made a 720p copy 157 ms instead of 24).
A plain memcpy reads an uncached slot at ~156 MB/s (NEON vldm 64 B: 15 ms
vs 24, not worth it). The ring slots are 5-8 (display 0) and 9 10 1 3
(display 1), `/anim/<d>/slots` changes them: anything drawn there is
overwritten while a sequence plays.

## 17. Signed mixer gains (2026-11-02, branch signed-mixer)

**Finding: the arithmetic is already signed modulo 2^24.** Mode 1 (Σ gain ×
din) and the colour matrix (9 xbip_multadd, P = A × B + C, out [23:0], the
lane = [23:16]) keep only the low 24 bits of their sums. In modulo 2^24
arithmetic, signed and unsigned numbers give the same bits. So a gain word
read as a 24-bit two's complement number is a signed gain, and the matrix
needs no change. The rule "clamp where the gateware clamps, wrap where it
wraps" (user, 2026-11-02) then means: wrap everywhere, because no stage of
the chain clamps (the matrix, the HDMI_1 packed-lane adders and the osc
layers all wrap; colorGainMain cannot overflow).

**Gateware (mixer coreRevision 25, the version on the board):**
- Mode 1: shared input registers (stream A, stream B, A − B, din3, din4) ->
  one combinational group of 5 DSP48 per channel (`mixer_mac5`,
  keep_hierarchy: no register goes into a DSP48) -> a fabric register ->
  dout. Latency 3 pixel clocks (the other modes 1: a mode 1 gain plane is 2
  px later than the others). Routed ~17 ns: NOT timed (XDC false path, as
  before), not even for 720p60; no setting uses mode 1.
- CTRL_1 [3] DIFF (R/B/G inputs = A − B), [4] CENTRE (input − 128), [5]
  DSIGN (din3/din4 two's complement). All 0 = the old mode 1, bit for bit.
- Mode 5: dout = GAIN_chan_0 [23:0] (Q8.16 signed constant). Mode 4 K stays
  unsigned (the boot setup's 0x8000 / 0xFFFF keep their meaning).
- GAIN [31:24] is not stored any more and reads 0 (only [23:0] ever
  counted): −360 FF, the slices that made it fit. The CTRL registers keep
  all 32 bits (reserved for later use, user 2026-11-02).
- Sim `sh hw/sim/run_mixer_tb.sh`: ALL PASS (12,000 random pixel clocks x
  9 channels bit-exact vs 4e2d1820, mode 1 compared 2 px later; negative
  gains, DIFF, CENTRE, DSIGN, latency, mode 5, GAIN / CTRL readback).

**Build experiments (2026-11-02; the IP cache made a try ~5 min):**

| Build | Mixer | Result |
|---|---|---|
| smix (1st) | systolic, DSP48 MREG/PREG | Place 30-657: 62 clocked DSP48 for the BUFR region X1Y1 (20 sites, 17 used) |
| smix (2nd) | 2 comb groups (3+2 taps) + regs + adder | 37 slices short |
| smixw / _eto | the same + word-write patch | "failed to commit" / 19 slices short |
| smix2 (remote) | 1 group of 5 + patch | placed; pixel −7.6 ns, FCLK2 −0.22 |
| smix3 | 1 group of 5, no patch | 2 slices short |
| smix4 | smix3 + GAIN trim | default directive failed; **ExtraTimingOpt and AltSpreadLogic_high placed** |

smix4_ExtraTimingOpt (on the board): FCLK0 +0.163, FCLK2 −0.111 (1
endpoint, the capture datamover), pixel clock −8.07 ns at 108 MHz: the
mode 1 sums (then not false-pathed: the set_max_delay matched nothing,
brackets in -filter are a character class) and 236 endpoints colour
matrix -> keyed pixel (pix_r, −5.5 ns: ~13.3 ns in sdly too, 720p60 ok).
Lessons: a DSP48 with any internal register is a load of the regional pixel
clock; at 100 % slices the directive decides (run 2-3 at once); the
word-write patch is not needed (smix4 fits without it).

**Board test (debaz-7130d5, 720p60):** the boot setup looks as before;
`/fx/signed 1` + `/fx/hue 60 1` writes mode 5 with 0.667 / −0.333 / 0.667
per row (the unsigned version: 0.5 / 0 / 0.5) and "generally seems to work"
(user; a gradient on display 0 is hard to judge exactly). GAIN [31:24]
reads 0, CTRL keeps 32 bits.

**Software:** `DZ_Q16S` field unit; `/mixer/<c>/g/<n>` (signed alias of
gain/<n> [23:0]: an int is the raw two's complement value, a float 1.0 =
0x10000; the state dump keeps gain/<n>), `/mixer/<c>/diff`, `centre`,
`dsign`; `/fx/signed 1` (matrix as mode 5: exact hue at every angle,
`/fx/hue/sat`, negative entries; rows scaled only when their sum is over
1.0); `/fx/hue` replies deg gain sat; `/fields` reports the unit `q16s`.
Web Effects: "signed gains" switch, saturation slider, mode 5, the gains
as signed ints (0 default; the useful RGB values are below ~255: ints, not
floats, user 2026-11-02), A−B / −128 / ±dds columns. Host self-test: all
checks pass.

**Frame rate measurement (debazd disp.c, fixed 2026-11-02, old bug):** the
period filter took only intervals within 0.5..1.5 x the period, so after
60 -> 30 Hz it read 60 for ever (and /video/mode named the wrong mode;
audio.c sets the HDMI audio rate from this value). And debazd polls (no
VTC UIO node in this image): it slept for the MEASURED period, so after 30
-> 60 Hz it saw every 2nd vsync and measured 30 Hz for ever. Now: the
median of the last 16 intervals, and the poll never sleeps longer than the
period from the clock registers (100 MHz x FB / DIV / CLKOUT1, or CLKOUT0 /
5 on older bitstreams, / GHSIZE x GVSIZE). On the board all 9 modes read
right 5 s after the switch.

**Task 20, global pixel clock (branch `global-pclk`, worktree
`../DEBAZAROS-gpclk`, from main = without the signed mixer):**
- axi_dynclk revision 3: MMCM CLKOUT1 (divide 5 x CLKOUT0's) -> BUFG =
  PXL_CLK_O, the pixel clock of all fabric logic. CLKOUT1 in the DRP table
  (13 -> 15 entries, ClkReg1/2 0x0A/0x0B, XAPP888 masks), register CLK_O1
  at +0x24 (+0x20 is the read-only reference frequency). BUFIO x5 + BUFR /
  5 drive only the 8 OSERDES (new port PXL_CLK_DIV_O). Generic
  kSerialBufg (default false): true = the 5x on a BUFG too (BUFG + BUFG,
  no FIFO), but BUFG max = 464 MHz in the −1 grade (min period 2.155 ns,
  from a routed report) = 92.8 MHz pixel: the 108 MHz timing would be out
  of spec (user: keep 108).
- The BUFR divider starts at one of 5 serial clocks after its CLR, so its
  1x has an unknown phase against the BUFG 1x: hdmi_tx_cdc.v (8 words,
  LUTRAM, gray pointers, resets from aRst_n in both domains; empty -> wait
  for 4 words, full -> jump back to 4) between the encoders and the OSERDES
  (hdmi_tx parameter CDC_FIFO = 1, new port SerdesDivClk). Sim
  `run_hdmi_tx_tb.sh`: 15 x ALL PASS (the FIFO at the 5 phases, a stopped
  read clock, a relock).
- hdmi2 dynclk.c writes CLKOUT1 = 5 x clkdiv (integer dividers only, so
  always exact); older bitstreams ignore +0x24. ⚠️ With an hdmi2 that does
  not write it, CLKOUT1 keeps its last value: every mode with another serial
  divider breaks (seen: 720p30 ran the fabric at 74.25 MHz). The change is
  in both branches now.
- XDC: create_generated_clock dynclk_pxl on CLKOUT1 (x27/25 = 108 MHz), in
  the asynchronous group with FCLK0; dynclk_pxl <-> BUFR clock
  datapath-only 9 ns.
- BD Tcl: 5 lines (pin SerdesDivClk on HDMI_0 / HDMI_1, net from
  axi_dynclk_0/PXL_CLK_DIV_O).
- Builds: without more room it did not place either (34 slices short, all
  3 directives): the FIFOs cost a few dozen slices and a global clock makes
  no logic smaller. With the GAIN trim (mixer revision 24 on this branch)
  ExtraTimingOpt and AltSpreadLogic_high placed. gpclkt_ExtraTimingOpt:
  FCLK0 +0.101, FCLK2 −0.080 (1), pixel −2.758 ns (29 endpoints: 24 =
  colour matrix -> pix_r, 11.8 ns, 4 levels; 5 mixer dout_r −0.04..−0.37),
  FIFO crossing +5.9 ns, serial +0.185. (smix4 on the regional clock:
  −8.07 ns, 452 endpoints.)
- Board (2026-11-02): all 9 output modes 640x480 .. 1080p60 switch and run
  (CLK_O1 = 5 x CLK_O each time, 2-3 video events per switch, none after),
  displays good (user), capture re-arms after a switch, HDMI_2 audio in
  (N 6144 / CTS 74250), ALSA capture hw:DEBAZ,2, HDMI_0 audio out by ear
  (user), HDMI_1 audio packets without video events.
- Open: the capture resets still hang off the output dynclk LOCKED: after
  output mode switches the laptop sometimes sends a clock with no picture
  (RX_SIZE 0; /capture/replug fixed it once) or stops driving (pLocked 0).

**Merged 2026-11-02** (signed-mixer d6e7d04e = signed mixer + global pixel
clock; conflicts in docs, XDC, mixer component.xml only).

**DSP48 registers (branch `dsp-pipe`, b91905fa, mixer coreRevision 26):**
- Mode 1: systolic, one DSP48 per tap with B and P registers and PCIN
  cascade; tap k takes its operand k clocks later (shared delays); latency
  8 (other modes 1). The mode-1 false path is out of the XDC: timed.
- MATRIX_INT = 1 (default): the colour matrix inside the mixer, bit for bit
  the BD colorGainMatrix (per lane the sum of 3 products, pixel 8 bit x
  gain dout 24 bit, mod 2^24, lane = [23:16]), systolic, 3 DSP48 per lane;
  key mask and fill delayed by 4 to match. pix_out is 4 clocks later than
  before: HDMI_0's picture moves 4 px right against DE (set
  `/hdmi/0/sync_delay` by eye). No BD edit: the BD colorGainMatrix has no
  load and synthesis removes it (DSP count unchanged, 73).
- Sim: equivalence, internal matrix = BD matrix model on 21,214 random pixel
  clocks (pairing: the douts before the edge, as the old combinational
  path), key fill aligned, mode 1 latency 8: ALL PASS.
- Builds dsp_ExtraTimingOpt / dsp_AltSpreadLogic_high: **all timing met**
  for the first time ("All user specified timing constraints are met"):
  ASL_high pixel +0.399 ns at 108 MHz, FCLK2 +0.145, FCLK0 +0.368, FIFO
  crossing +2.69, serial +0.185, hold +0.023; ETO pixel +0.494, FCLK2
  +0.038. LUT 14115, FF 20512, DSP 73, slices 100 %.
- **ON THE BOARD 2026-11-02** (artifacts/..._dsp, = dsp_AltSpreadLogic_high):
  all 9 output modes switch and run (rates right 5 s after the switch, 2-3
  video events per switch), the capture kept running through all switches,
  mode 1 DIFF (edges of HDMI_1 on HDMI_0's red) and the signed hue "look
  good" (user). HDMI_0 sync delay 2-4 looks right (4 = the computed +4 px,
  now the boot value; the 4:3 DVI monitor + HDMI-to-NTSC adapter make it
  hard to judge). HDMI_1 wants ~8 (the 3-bit field ends at 7): its own
  video and the feedback copy of HDMI_0 (now 4 px later, ~6 px in all) are
  apart, so one sync delay cannot align both. The fix (pix_delay before
  colorGainFeedback1/Din0 + a 4-bit sync delay, branch capture-reset
  17062880) did not place with any of 3 directives, with or without
  word-only writes.

**Decisions (user, 2026-11-02):**
- The mixer word-only write patch is NOT to be tried again: it failed to
  help 4 times (Oct 29: 5 of 6 placements failed; smixw / smixw_eto; ww_*
  x3 with pix_delay). hw/patches/mixer_word_writes_rev24.patch stays as a
  record only.
- Main line = branch dsp-pipe. Room for new logic needs a real saving first
  (candidates in section 14; slices 100 %).

**Capture wedge (2026-11-02, twice) and branch `capture-reset`:** the
capture VDMA, its interconnect and the subset converter were reset by
HDMI_2/aRst_n = axi_dynclk LOCKED_O, so every OUTPUT mode switch (MMCM
relock) reset the capture's AXI write side mid-burst; an AW accepted by
HP1 without all its W beats wedges the AFI (only a PS reset clears it).
S2MM store-and-forward is on (c_include_s2mm_sf default 1, checked in
Vivado), so a stopping input alone does not issue half bursts.
- fbca953e: HDMI_2/axiRst_n = PS/peripheral_aresetn1 (FCLK2 reset, as the
  display VDMAs) for the VDMA, interconnect, converter; v_vid_in_axi4s
  stays on aRst_n. + a 512-deep packet FIFO: 42 slices short.
- be15b5a6: packet FIFO out again, the own reset kept: "failed to commit
  all instances" with ExtraTimingOpt and AltSpreadLogic_high although the
  logic equals dsp-pipe (the reset nets change the control sets).
  ExtraPostPlacementOpt placed: FCLK0 −0.010 (1), FCLK2 −0.111 (1), pixel
  +0.004 (build capr_ExtraPostPlacementOpt, the candidate for the capture
  test); Explore: FCLK0 −0.032, FCLK2 −0.405; EarlyBlockPlacement: no place.
- **PAUSED (user, 2026-11-02):** the wedge is intermittent and easy to
  avoid (CLAUDE.md "capture wedge: how to avoid it"); branch capture-reset
  keeps the work (own reset, packet FIFO try, HDMI_1 pix_delay, 4-bit sync
  delay, word-only writes), not merged.
- A recovery for an already stuck burst would be an own AXI shim before
  HP1 that completes outstanding W beats with WSTRB = 0 (AXI Firewall
  guards against a hanging slave, not an aborting master).
- Laptop as the source: GNOME blanks its displays when idle (Mutter
  PowerSaveMode 3) and the HDMI output goes off: wake it with gdbus
  (org.gnome.Mutter.DisplayConfig PowerSaveMode <0>), hold it with
  `gnome-session-inhibit --inhibit idle sleep N` (xrandr cannot change
  outputs on this Wayland session).

## 18. Slit scan and sample-and-hold (analysis 2026-11-19)

Goal: slit-scan and sub-frame sample-and-hold effects on the live capture
(HDMI_2) and on the playback slots. Question: is it easier to steer the
capture DMA (S2MM) than to rework the memory the outputs read?

### Measured (debazd load: a movie + two slot sequences, both cores busy)

720p unless noted, frame slots via the uncached /dev/mem mapping:

| Building block | Cost |
|---|---|
| 1 row slot -> slot (1280 px) | 0.08 ms (read 0.05, write 0.012) |
| 1 column (720 px): read / write | 0.17 / 0.06 ms |
| full frame slot -> slot | 53 ms (1080p 94 ms) |
| full frame in cached RAM (memcpy) | 35 ms |
| CPU read of a slot | ~105 MB/s |

Under load the cached copy is barely faster than the uncached one: the
shared DDR and the busy cores are the limit, not the missing cache (a
cached kernel buffer with cache maintenance would gain little).

### Limits

- A live input cannot be paused line by line: the only buffer in front of
  S2MM (v_vid_in_axi4s FIFO) holds ~6 lines (~0.13 ms). Every time shift is
  storage, and storage is frames in DDR.
- Time displacement (each output row from another past moment): with one
  frame per row the live data is H/2 frames at best, but every layout that
  a DMA can read or write linearly needs H frames (720p: 720 x 3.7 MB =
  2.6 GB). Bands (one past frame per band of h rows) cannot be built by a
  DMA at all: one start address and one stride per frame make it linear in
  the row; the algebra works only for h = 1 (worked through for both the
  S2MM write side and the MM2S read side).
- The fabric is full (slices 100 %), and the PL has no memory for frames.
- The reserved memory (96 MB, 12 slots of 8.3 MB) holds ~6 history frames
  at 720p in the free slots (8.3 MB pitch), ~13 packed at 3.7 MB.

### Plan

1. Cheap set, CPU in debazd (BUILT and tested on the board 2026-11-19,
   `sw/debazd/slit.c`, `/slit/<dst>/...`, web Media tab card, sw/README.md
   "Slit scan"; measured per frame: row 0.13-0.23 ms, column 1.2 ms, scan
   0.33 ms, tiles 0.77 ms; waterfall start address checked frame by frame),
   any source slot (the capture, a movie, a paint slot), < 1 ms per frame:
   row slit (a source row per frame into the next row of the target),
   column slit, waterfall (the row slit scrolls: each row written twice
   into a double-height buffer, the display start address moves one row
   per frame: no copy), scanner band (h rows or columns move over the
   picture, the rest holds), random tile hold.
2. Free with the DMAs (register writes only, NOT yet tried): frame hold /
   stutter (the capture writes a store no display shows), shear / slant
   (display line stride + 4 bytes = 1 px per row), per-frame start-address
   scroll.
3. Banded time displacement (rolling-shutter look): a history ring of N
   capture frames (re-point the 3 S2MM frame stores each frame, frame
   synced) + CPU composition of the bands: 35-53 ms per 720p frame =
   15-25 fps on one core; offer a smaller region and a capture of every
   k-th frame (more time span per band).
4. Gateware only if needed (fabric full): an AXIS shim that moves the S2MM
   start-of-frame to line ys would let the capture DMA write the slit or
   the scanner band itself (no CPU); the CPU versions cost < 1 ms, so not
   needed now. Columns can never come from the S2MM (one line = HSIZE).

To test with someone at the board (live input = capture wedge risk): S2MM
with VSIZE < the input height (band of the top lines; latched EOL/SOF
errors are non-fatal with c_flush_on_fsync), S2MM address re-point rate,
the display stride shear through the UVC dongle.

## 19. Shared slots and one set of buffers (analysis 2026-11-20)

Goal (user, 2026-11-20): a script can draw into a slot where a movie
plays, a manual paint can splat into a slot that a script (or a movie,
or the capture) writes, and the private RAM copies become one set of
buffers.

### The model today (read from the code, 2026-11-20)

Every slot is 8.3 MB of reserved DDR, mapped UNCACHED (`/dev/mem` on a
no-map region; `/dev/fb0` write-combined covers slot 0 only). Writes are
fast (370-660 MB/s with memcpy), reads are slow (~105 MB/s), a
read-modify-write in place is very slow. That is the only reason for the
private copies:

| Writer | Thread / process | How |
|---|---|---|
| debazd paint (draw ops, text, shapes, sprites, image load) | pixel thread | private full shadow (8.3 MB) + dirty-rectangle copy |
| transforms (dz_xform) | pixel thread | second full buffer, swapped; rows to the slot |
| ASCII | pixel thread | reads the source slot, writes the target's shadow, changed cells |
| movie (fbfeed) | own process | YUV -> slot directly, the whole movie rectangle every frame |
| image sequence (anim.c) | pixel thread | JPEG decode straight into ring slots |
| slit | pixel thread | rows / columns slot to slot directly |
| dzlua | own process | private canvas + dirty-rectangle copy |
| capture | PL (VDMA S2MM) | slot 4, every input frame |

Exclusivity: every paint op and `dz_surf()` call `dz_draw_movie_stop()`
(also the dzlua claim hook): the shadow is right only because nobody
else writes the slot. Exceptions: slit drops the shadow each frame, and
the capture is never stopped (so paint on slot 4 "worked": a stroke
lives until the next input frame).

### Rules (agreed 2026-11-20)

A slot is LIVE while another writer refreshes it: a movie plays there,
it is the capture slot, or a script runs there. On a live slot the slot
memory is the picture; a RAM copy is valid only for the op that made it.

| On a live slot | Behaviour |
|---|---|
| brush, stroke, line, rect, ellipse, solid / gradient with a rectangle | splat: read the op's rectangle from the slot, draw, write it back (no stop) |
| text, ttf, polygon / star shapes, sprite draw | splat: the full canvas is read once per OSC message, the buffer is dropped after it |
| clear, unbounded solid / gradient / bars, image load, /img/file, grab, transforms, fade, ASCII target, slit, flood, a movie start | take over: stop the other writer, as before |
| a script start | runs over a movie or the capture (layer mode), stops another script |

Costs (uncached read ~105 MB/s): a 40 x 40 brush stamp 6 KB = ~0.06 ms;
a full 1920 x 1080 read ~80 ms (one-shot ops only). A splat on a movie
lasts one movie frame (fbfeed rewrites the whole rectangle): the strobe
look of painting on the capture. With auto-present off, a splat on a
live slot presents what is pending first.

dzlua LAYER mode: present writes only pixels brighter than a key level
(black = transparent: trails dissolve into the movie), as runs of
memcpy, no reads. Only right where another writer refreshes the slot
every frame (on a still slot old pixels would stay): debazd starts a
script in layer mode when the slot is live, `layer()` in the script or
`/lua/<s>/layer` override. `grab()` pulls the slot into the canvas
(~50 ms) for scripts that want to keep the splats.

### Steps

1. debazd splat on live slots (dz_draw.c: live(), rectangle redirect
   with an origin; text / shapes / sprites read only their box). DONE on
   .236 2026-11-20: a movie keeps playing through brush, stroke, rect and
   text splats (1-30 ms each next to the movie, text 5-7 ms: it read the
   whole slot first, 165-204 ms); clear takes over; slot 6 kept no paint
   buffer after the splats (job end). Costs in sw/README.md "Shared slots".
2. dzlua layer mode + grab(); debazd passes the live state (/lua/<s>/layer
   auto|0|1, web select). DONE on .236: layer over a solid slot correct;
   frame cost +10 ms at 1280 x 1024 (NEON scan). Seen: a script over a
   playing movie shows only between movie frames (the movie rewrites its
   rectangle) - persistent = step 4.
3. Memory: no persistent full shadow for a live slot (step 1 already
   frees the per-op buffers; check the paint tab's batch path).
4. Only if wanted: persistent splats on a moving movie = compositing in
   fbfeed (a shared overlay in /dev/shm, written by debazd paint and
   dzlua, blended into each converted frame: a few ms NEON per frame).
   Conditions (user, 2026-11-20): only as a TOGGLE with low overhead.
   Off = today's write path unchanged and at least as fast (no extra
   test per pixel or row: choose the path once per frame on a flag);
   on = must not slow the playback or the CPU use much (blend only the
   overlay's dirty rows / tiles, skip empty ones; measure fps and fbfeed
   CPU on vs off before it is kept).
5. EXPERIMENT (next, on the build machine, user 2026-11-20): CACHED slots.
   Every private copy exists because the slots are uncached. A kernel
   module that maps the reserved region cached with explicit cache
   maintenance would let every writer draw straight into the slot:
   - candidate: u-dma-buf (ikwzm, out-of-tree, Yocto recipe exists):
     a device node per buffer, `memory-region` = a reserved-memory node,
     mmap cached unless O_SYNC, sync_for_device / sync_for_cpu through
     sysfs or ioctl over a range (dma_sync_single_* = L1 + PL310 L2).
   - the A9 L1/L2 are physically tagged: debazd, fbfeed and dzlua that map
     the same physical slot share one cache, so CPU writers see each other
     without maintenance. Only the DMA side needs it: flush (clean) a
     written range before the VDMA scans it (= the present), invalidate
     before the CPU reads what the capture VDMA wrote.
   - questions to answer: does u-dma-buf accept our no-map 96 MB region
     (it may want a shared-dma-pool / CMA region: a DT change, and the
     simplefb fb0 must stay inside); cached read and write MB/s on this
     board vs uncached (105 / 370-660); cost of a clean by range for a
     full 1920 x 1080 slot (one flush per frame per writer); tearing
     (a writer flushes per frame, the VDMA may scan half-cleaned lines:
     same as today's dirty-rectangle copy).
   - if it works: shadows go away (debazd draws into the slot + flushes
     the dirty rectangle), dzlua's canvas = the slot, saves / ASCII /
     slit / grab read at cached speed, memory frees ~8 MB per painted slot.
   BUILT + MEASURED on .236 2026-11-20 (not u-dma-buf: it allocates from a
   DMA pool, our slots need fixed addresses): kernel module **dzmem**
   (recipe recipes-modules/dzmem, NOT in the image, not loaded at boot;
   sw/include/dzmem.h; push: `pkgpush.sh kernel-module-dzmem dzmem`,
   `sudo insmod /lib/modules/$(uname -r)/extra/dzmem.ko`). /dev/dzmem maps
   the 96 MB region per open file as WB / WT / WC / UC (remap_pfn_range, no
   kernel alias); ioctl SYNC = L1 by address on the caller's mapping
   (__cpuc_flush_dcache_area, broadcast to the other core) + PL310 by
   physical range (outer_*_range). Tool: `sudo dzmemtest bench|check|show|
   capture` (sw/tools/dzmemtest.c).
   - check PASS (64 KB window): TO_DEVICE before sync 15208 / 16384 words
     not in DDR, after 0; FROM_DEVICE before 16352 / 16384 stale, after 0;
     WT writes reach DDR with no clean.
   - bench (slot 10, 8.3 MB): /dev/mem write 296 MB/s, read 127, fade
     1280x720 in place 106 ms; WB write 209, read 238, fade 19.5 ms (5.4x);
     WT write 327, read 132, fade 74; WC write 329, read 153, fade 91; UC
     76 / 53 / 206. Sync WB: clean of a full slot 18.5 ms, invalidate 17.6,
     768 KB (100 rows) 2.4 ms, a 100 px rect row by row 0.3 ms (~3 us/KB:
     PL310 line operations). show (full 720p frame per step): WB + clean 29
     fps (13 ms sync), WT 46 fps (0 ms: WT needs only the write buffer).
   - an oops on the way: the first SYNC had an "L2 all ways" option =
     outer_flush_all, which is BUG_ON(!irqs_disabled()) (single-core
     suspend/kexec only): process killed, kernel tainted, board kept
     running. Removed (the flag returns -EOPNOTSUPP).
   - reading it: CPU-to-CPU sharing is free when every CPU user maps the
     slot cacheable (WB or WT: one PIPT L1 + physical L2), so only the DMA
     side needs maintenance. Full-frame writers (fbfeed, anim, a full
     dzlua present) -> WT: as fast as WC and no clean. Read-heavy or
     read-modify-write work (fades, grab, save, ASCII, slit, splat reads)
     -> WB: 2-5x, but a clean of what changed before the VDMA scans it
     (fine for dirty rectangles, 13 ms for a whole frame). A WB reader of a
     slot that a DMA (the capture) or a non-cacheable writer filled needs
     FROM_DEVICE first.
   - capture test PASSED 2026-11-20 (laptop HDMI-1 -> HDMI_2, 1280x1024,
     an animated window): slot 4 read through WB without FROM_DEVICE =
     STALE (cached checksum != uncached), with FROM_DEVICE before each read
     = identical; the capture kept running (only reads, no dirty lines).
   - INTEGRATED in libdz 2026-11-20 (tested on .236, NOT committed yet;
     step 1 of the integration = same code paths, only the memory type):
     dz_map opens /dev/dzmem twice when it is loaded (INFO base must be
     DZ_SLOT_BASE): `dz_slot()` = a WT mapping (writes reach DDR: the VDMA
     needs no clean, nothing changes for the writers), new `dz_slot_rd()`
     = a WB mapping, READ ONLY (never dirty, so never a clean; L1/L2 are
     physical, so it sees the WT writes of every process at once). The
     capture slot stays uncached (a DMA writes it). Read sites on
     dz_slot_rd: dz_draw adopt + splat read + grab, sprite grab, ASCII
     source, slit source, dzlua grab + first canvas read. fbfeed writes
     through `-d /dev/dzmem -o <offset>` (WT by ioctl). `DZ_DZMEM=0` in the
     environment = the old path (/dev/mem, fb0); debazd logs "slot memory
     CACHED" or "uncached" at start.
   - A/B (interleaved rounds, debazd restarted with DZ_DZMEM=0 / unset,
     1280x1024, a 720p movie on slot 6): grab full slot 125/122 -> 102/100
     ms; sprite grab 4.2/4.3 -> 3.0/3.1 ms; splat rect 6.7/6.3 -> 2.0/2.7
     ms; splat stroke 95/99 -> 87/81 ms; brush, text, ASCII, slit about
     equal; dzlua flower alone 45-46 -> 47-49 ms (writes: WT = same as
     before); movie 22.5-23 fps at ~177 % CPU both ways; flower layer over
     the movie 99-134 ms both ways (noisy). dzmemtest scattered 20000 x
     32 B: write /dev/mem 1.61, WT 1.77, WB 4.70 ms; read /dev/mem 14.5,
     WT 8.95, WB 6.95 ms. Small gains: today's hot paths are writes, and
     debazd's shadows already hide most reads.
   - visual (USB capture of HDMI_1 on the laptop, effects off: LFOs off,
     xfade 0, osc gains 0, then /state/recall): movie + rect splats and the
     flower script = clean frames, no stale stripes, no tearing.
   - lessons: debazd resume restarts the scripts of the last state after
     every restart (clean up before you measure); rmmod fails while
     debazd holds /dev/dzmem (use DZ_DZMEM=0, not rmmod, for A/B).
   - PART 2 (2026-11-20, debazd paint buffer = the slot, NOT committed):
     with dzmem, a full-slot canvas with autoflush on is DIRECT: its
     buffer pointer is the slot's write-back mapping (`dz_slot_wb()`), no
     RAM buffer, no read of the slot to start; present() = dzmem clean of
     the dirty rectangle (`dz_slot_clean()`, row by row when that touches
     much less). Autoflush off (batch), the mode-sized canvas and live
     slots keep a RAM buffer. Fade on a direct surface reads each row
     through write-back and stores it through the write-through alias (no
     dirty lines, no clean: a full-slot clean walks 260k lines, 16.5 ms).
     Transforms move a direct surface back to RAM (dz_surf_ram, RAM
     permitting; the idle trim makes it direct again after 60 s).
     /img/<s>/file draws the image first, then black only around it (a
     black fill first would reach DDR through cache write-backs = a black
     flash). dzmemtest ddr = cached view vs DDR word by word.
     Bench (tools/bench/bench-direct.lua + ab2.sh, slot 9, 2 interleaved
     rounds each, uncached vs direct): RAM in paint buffers 24.3 MB -> 0
     (8.1 MB after a transform); first draw after a restart 88 -> 0.7 ms;
     clear full 40 -> 26; fade 62 -> 53; grab another slot 125 -> 79-103;
     grab own slot 90 -> 0.2; rect 0.5 -> 1.0, brush 0.34 -> 0.47 (the
     clean ioctl); stroke, text, scroll, image load, saves equal;
     rotozoom 72 -> 85-89 for 5 calls (the first moves to RAM, ~150 ms).
     dzmemtest ddr after every direct run: cached view = DDR.
   - ⚠️ BOARD HUNG (2026-11-20 ~04:00, .236; no ping v4/v6, HDMI picture
     frozen; needs a power cycle) in the first run of bench-mem with
     part 2: the first test where debazd had dirty WRITE-BACK lines in a
     slot (slot 6, text splat into the direct buffer of a LIVE slot)
     while fbfeed wrote the same slot WRITE-THROUGH on the other core,
     and ASCII wrote cells through write-back and copied them through the
     write-through alias. Different cache attributes for the same memory
     are not coherent by the architecture ("mismatched memory
     attributes"); not proven to be the cause (the kernel was tainted by
     the earlier oops too). Changed after the hang, NOT yet tested: no
     direct surface on a live slot (get(); dz_surf_splat_area back to
     its RAM buffer), a movie start cleans and drops a direct surface,
     dz_draw_adopt cleans first, ASCII on a direct surface writes only
     through write-through. RULE: never dirty write-back lines in a slot
     that anyone writes through another mapping at the same time.
   - ⚠️ REVIEW 2026-11-20 (after the hang): the Cortex-A9 L1 treats
     write-through pages as NON-CACHEABLE (TRM 7.4.3). A WT store does
     not update a line that the WB mapping holds in the L1: part 1 can
     read stale pixels, part 2 can lose writes (a dirty WB line evicted
     over newer WT data). The design above is replaced by
     `sw/SLOTMEM.md`: one memory type per slot at a time (STILL = WB,
     STREAM / capture = WC, no WT), enforced and flushed by dzmem v2,
     plus a new test plan. The NEXT line below is superseded.
   - NEXT (with the user): power cycle .236, reload dzmem, run bench-mem
     + bench-direct with the rule above, a long soak (movie + splats +
     ASCII + slit + a script) watched on the USB capture; then the dzlua
     canvas = the slot; dzmem into the image + loaded at boot.

