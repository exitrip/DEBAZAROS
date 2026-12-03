/*
 * mix.c - the dzaudio mixer in debazd's state and cues (2026-11-22).
 *
 * dzaudio (sw/dzaudio, OSC UDP 9002) is its own process: its routing matrix
 * and gains were not in /state, so cues could not record them, and a /mix
 * message in a cue (/cue/add) found no handler. Now:
 *   /mix/...        any /mix message is passed on to dzaudio; the reply
 *                   of a query (levels, info, status, streams, ping,
 *                   routes / gains without a value) comes back from here
 *                   (2026-12-02; waits <= 30 ms, then 2 s of at-once errors
 *                   if dzaudio did not answer), setters never wait
 *   state targets   while dzaudio runs (its stream FIFOs have a reader):
 *                   /mix/routes s:"in>pair:gain ..." (the matrix without
 *                   the movie streams, which debazd routes itself),
 *                   /mix/gain f, /mix/pair/<p>/gain f
 * A state dump asks dzaudio once (/mix/state, a reply in < 50 ms); without
 * dzaudio no wait and no /mix targets.
 *
 * The synth on demand (2026-12-02): dzaudio is off at boot (dzstart.conf
 * SYNTH= empty: it costs ~7 % of a core and ~18 MB RAM idle, measured on
 * .236) and starts when something wants it:
 *   /synth/start [s:outs]   start dzsynth.sh (outs: "0,1" default) if
 *                           dzaudio does not run; reply /synth s:running |
 *                           starting | stopped. Lua midi.open() sends it
 *                           when "FLUID Synth" is missing.
 *   /synth/stop             dzsynth.sh stop
 *   /synth                  the state, as above
 * dzsynth.sh runs in its own systemd scope (systemd-run --scope): in
 * debazd's cgroup a debazd restart (KillMode=control-group) would kill
 * the synth with it.
 */
#include "debazd.h"
#include "dz_ain.h"
#include "dz_draw.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

static void to_dzaudio(int fd, const uint8_t *b, size_t len)
{
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(DZA_PORT) };

	a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	sendto(fd, b, len, 0, (struct sockaddr *)&a, sizeof(a));
}

static double synth_t;			/* when the last start was sent */

static double mono_now(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec + t.tv_nsec * 1e-9;
}

static const char *synth_state(void)
{
	if (dz_ain_ready(0))
		return "running";
	if (synth_t > 0 && mono_now() - synth_t < 10)
		return "starting";
	return "stopped";
}

static void synth_run(const char *args)
{
	char cmd[300];
	const char *sh = dz_prog("dzsynth.sh");

	if (access("/usr/bin/systemd-run", X_OK) == 0)
		snprintf(cmd, sizeof(cmd), "/usr/bin/systemd-run --scope --quiet --collect "
			 "--description='DEBAZAROS synth' /bin/sh %s %s", sh, args);
	else
		snprintf(cmd, sizeof(cmd), "/bin/sh %s %s", sh, args);
	if (dz_spawn_detached(cmd, "/tmp/dzsynth.start.log") < 0)
		dzd_log("synth: cannot run %s\n", cmd);
}

static int synth_dispatch(const dz_msg *m)
{
	if (!strcmp(m->path, "/synth/start")) {
		char one[12];
		const char *outs = m->n >= 1 && m->a[0].type == 's' ? m->a[0].s : "0,1";

		if (m->n >= 1 && m->a[0].type != 's') {	/* dzctl sends "1" as an int */
			snprintf(one, sizeof(one), "%d", m->a[0].type == 'f' ? (int)m->a[0].f : m->a[0].i);
			outs = one;			/* a negative one fails the check */
		}

		if (!*outs || strspn(outs, "0123456789,") != strlen(outs) || strlen(outs) > 16) {
			dzd_reply("/error", "ss", "/synth/start", "outs: a comma list of DEBAZ outputs (0,1)");
			return 1;
		}
		if (!strcmp(synth_state(), "stopped")) {
			char a[40];

			snprintf(a, sizeof(a), "start %s", outs);
			synth_run(a);
			synth_t = mono_now();
			dzd_log("synth: start (outs %s)\n", outs);
		}
	} else if (!strcmp(m->path, "/synth/stop")) {
		synth_run("stop");
		synth_t = 0;
		dzd_log("synth: stop\n");
	} else if (strcmp(m->path, "/synth"))
		return 0;
	dzd_reply("/synth", "s", synth_state());
	return 1;
}

/* a query: its reply goes back to the sender (2026-12-02, web Mixer card;
 * dzweb talks to debazd only). Setters (route, preset, stream, panic, a
 * gain with a value) never wait: LFOs and cues send those every frame. */
static int is_query(const dz_msg *m)
{
	const char *p = m->path + 5;

	if (!strcmp(p, "levels") || !strcmp(p, "info") || !strcmp(p, "status") ||
	    !strcmp(p, "streams") || !strcmp(p, "ping"))
		return 1;
	return m->n == 0 && (!strcmp(p, "routes") || !strcmp(p, "gain") ||
			     (!strncmp(p, "pair/", 5) && strstr(p, "/gain")));
}

/* a query that got no reply in 30 ms: the next ones are answered at once
 * until then (a stopped dzaudio + 3 web pages blocked the main loop for
 * 540 ms of every second: LFOs, cues and fades stood still) */
static double mute_until;

int mix_dispatch(const dz_msg *m)
{
	static int fd = -1;
	uint8_t b[DZ_OSC_MAX_PKT];
	size_t len;
	int q;

	if (!strncmp(m->path, "/synth", 6))
		return synth_dispatch(m);
	if (strncmp(m->path, "/mix/", 5))
		return 0;
	if (fd < 0)
		fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
	if (fd < 0)
		return 1;
	q = is_query(m);
	if (q && !dz_ain_ready(0)) {		/* no dzaudio: answer at once */
		dzd_reply("/error", "ss", "dzaudio is not running (/synth/start)", m->path);
		return 1;
	}
	if (q && mono_now() < mute_until) {	/* hung: no 30 ms waits (edge test) */
		dzd_reply("/error", "ss", "dzaudio does not answer", m->path);
		return 1;
	}
	while (recv(fd, b, sizeof(b), 0) > 0)	/* stale replies of setters */
		;
	len = dz_osc_build_args(b, sizeof(b), m->path, m->a, m->n);
	if (!len)
		return 1;
	to_dzaudio(fd, b, len);
	if (q) {	/* the reply to THIS query: a late /error of a setter is skipped */
		double end = mono_now() + 0.030;
		struct pollfd pf = { .fd = fd, .events = POLLIN };
		dz_msg r;
		ssize_t n;
		int left;

		while ((left = (int)((end - mono_now()) * 1000.0 + 0.5)) > 0 &&
		       poll(&pf, 1, left) == 1)
			if ((n = recv(fd, b, sizeof(b), 0)) > 0 && dz_osc_parse(b, (size_t)n, &r) == 0 &&
			    (!strcmp(r.path, m->path) || !strcmp(m->path, "/mix/ping") ||
			     (!strcmp(r.path, "/error") && r.n >= 1 && r.a[0].type == 's' &&
			      !strcmp(r.a[0].s, m->path)))) {
				dzd_reply_args(r.path, r.a, r.n);
				return 1;
			}
		dzd_reply("/error", "ss", "no reply from dzaudio", m->path);
		mute_until = mono_now() + 2.0;	/* then one try every 2 s */
	}
	return 1;
}

void mix_state(state_cb cb, void *ctx)
{
	uint8_t b[DZ_OSC_MAX_PKT];
	struct pollfd pf;
	dz_msg m;
	size_t len;
	ssize_t n;
	int fd;

	if (!dz_ain_ready(0))			/* dzaudio is not running */
		return;
	fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
	if (fd < 0)
		return;
	len = dz_osc_build(b, sizeof(b), "/mix/state", "");
	to_dzaudio(fd, b, len);
	pf = (struct pollfd){ .fd = fd, .events = POLLIN };
	if (poll(&pf, 1, 50) == 1 && (n = recv(fd, b, sizeof(b), 0)) > 0 &&
	    dz_osc_parse(b, (size_t)n, &m) == 0 && !strcmp(m.path, "/mix/state") &&
	    m.n >= 2 && m.a[0].type == 's') {
		char p[32];

		st_emit(cb, ctx, NULL, "/mix/routes", "s", m.a[0].s);
		st_emit(cb, ctx, NULL, "/mix/gain", "f", (double)m.a[1].f);
		for (int q = 0; q + 2 < m.n; q++) {
			snprintf(p, sizeof(p), "/mix/pair/%d/gain", q);
			st_emit(cb, ctx, NULL, p, "f", (double)m.a[q + 2].f);
		}
	}
	close(fd);
}
