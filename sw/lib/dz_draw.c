/*
 * dz_draw.c - see dz_draw.h. Ported from sw/oscreg/oscdraw.c.
 */
#define _GNU_SOURCE
#include "dz_draw.h"
#include "dz_img.h"
#include "dz_draw_int.h"
#include "dz_text.h"
#include "dz_shape.h"
#include "dz_xform.h"
#include "dz_hw.h"
#include "dz_map.h"
#include "dz_vdma.h"
#include "dz_ain.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <sched.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#if defined(__ARM_NEON)
#include <arm_neon.h>
#endif

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

typedef struct {
	int       w, h;
	size_t    stride;		/* bytes per line in the slot        */
	uint32_t *shadow;		/* w*h words, NULL until first use   */
	int       dx0, dy0, dx1, dy1;	/* dirty rectangle, x1/y1 exclusive  */
	unsigned  alpha;		/* 0..256                            */
	int       blend;		/* dz_blend                          */
	int       autoflush;
	pid_t     player;
	pid_t     aplayer;		/* the movie's audio (own process) */
	int       paused;		/* /movie/<s>/pause: audio SIGSTOPped */
	int       mosh, bloom;		/* dzmosh state as last sent (cues) */
	float     corrupt;
	char      vf[200], af[200];	/* /movie/<s>/vf, /af: ffmpeg filter chains */
	float     trails, ghost;	/* /movie/<s>/trails, /ghost: fbfeed effects */
	int       cmdfd1[2];		/* ffmpeg command FIFOs (video, audio), fd + 1 */
	struct {			/* live filter options waiting to be sent */
		char key[64], val[32];
	} cq[2][16];
	int       cqn[2];
	double    cq_t[2];		/* when the last command went out */
	char      mname[100];		/* the movie, for a restart with new filters */
	float     mfps;
	int       maudio;
	int       mx, my;		/* /movie/<s>/pos: top left in the slot */
	int       once;			/* /movie/<s>/loop 0: play once, then end */
	char      iname[100];		/* /img/<s>/file: the image at its own size,
					 * until something else draws here */
	struct {			/* /movie/<s>/stats: CPU ticks at the last call */
		pid_t pid;
		unsigned long ticks;
	} cpu_prev[16];
	int       cpu_n;
	double    cpu_t;
	double    used;			/* last get(), monotonic s (memory trim) */
	int       evicted;		/* shadow freed clean: rebuild from the slot */
	int       ox, oy;		/* origin in the slot (splat buffers, else 0) */
	unsigned  job;			/* live slot: the OSC message that read it */
	int       direct;		/* shadow = the slot itself (dzmem write-back,
					 * 2026-11-20): nothing to free, present =
					 * cache clean of the dirty rectangle */
	int       npend;		/* direct: rectangles presented but not yet
					 * cleaned (dz_draw_flush_cleans, frame tick) */
	dz_rect   pend[8];
	int       ramonly;		/* a RAM buffer although direct is possible:
					 * transforms (dz_surf_ram), until the buffer
					 * is freed (idle trim, free, adopt) */
} surf_t;

static surf_t surf[DZ_SLOTS];
static int    movie_verbose;	/* debazd -v: fbfeed -v prints fps to the log */

/*
 * Canvas (2026-11-04): a surface is the whole slot by default (1920 x 1080
 * at the fixed line pitch), whatever the video mode: a display shows a
 * mode-sized window of it (/disp/<d>/crop). /surface/<s>/canvas mode = the
 * old behaviour: the size of the running mode, started again (black, its
 * movie stopped) after a mode change. A full canvas costs 8.3 MB of RAM
 * and makes full-frame operations (fade, solid, transforms) 2.25 x slower
 * than a 720p one.
 */
static unsigned char canvas_mode[DZ_SLOTS];	/* 0 = full slot, 1 = mode */
/* for other threads (a cue follows a movie's end, 2026-11-04): the starts per
 * slot, and whether the player still runs (the pixel thread reaps it) */
static unsigned play_gen[DZ_SLOTS];
static int      play_alive[DZ_SLOTS];
static const char *surf_err;			/* why get() failed, for the reply */

static void canvas_size(int i, int *w, int *h, size_t *st)
{
	*st = dz_geom_stride();
	if (canvas_mode[i]) {
		*w = dz_geom_w();
		*h = dz_geom_h();
		return;
	}
	*w = (int)(*st / DZ_BPP);
	*h = (int)(DZ_SLOT_PITCH / *st);
	if (*w > 1920)
		*w = 1920;
	if (*h > 1080)
		*h = 1080;
}

/* MemAvailable in kB, -1 if unknown */
static long mem_avail_kb(void)
{
	char line[128];
	long kb = -1;
	FILE *f = fopen("/proc/meminfo", "r");

	if (!f)
		return -1;
	while (fgets(line, sizeof(line), f))
		if (sscanf(line, "MemAvailable: %ld kB", &kb) == 1)
			break;
	fclose(f);
	return kb;
}

/* keep this much RAM free after a new shadow (ffmpeg, decoders, the rest) */
#define SURF_RESERVE_KB	(24 * 1024)

static double mono_s(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (double)t.tv_sec + t.tv_nsec * 1e-9;
}

/* fill the shadow from the slot memory (uncached: ~60 ms for 1920 x 1080) */
static int adopt_rows(surf_t *s, int i)
{
	const uint8_t *dev = dz_slot_rd(i, (size_t)(s->oy + s->h - 1) * s->stride +
					      (size_t)(s->ox + s->w) * 4);

	if (!dev)
		return -1;
	for (int y = 0; y < s->h; y++) {
		uint32_t *row = s->shadow + (size_t)y * s->w;

		memcpy(row, dev + (size_t)(y + s->oy) * s->stride + (size_t)s->ox * 4, (size_t)s->w * 4);
		for (int x = 0; x < s->w; x++)
			row[x] |= 0xFF000000u;
	}
	return 0;
}

/*
 * Direct surfaces (2026-11-20, ROADMAP.md section 19 step 5 part 2): with
 * the dzmem module, a full-slot canvas (its line pitch = the slot's) with
 * autoflush on paints STRAIGHT INTO THE SLOT through a write-back mapping:
 * no 8 MB copy in RAM, no read of the slot to start (the slot is the
 * picture), fades and other read-modify-write work at cached speed. The
 * changes stay in the caches until present() cleans the dirty rectangle
 * (the VDMA reads DDR); the cache can also write lines back earlier on
 * its own (a change can show a moment before its present: harmless with
 * autoflush). Autoflush off (batch: nothing shows until present) and the
 * mode-sized canvas keep a buffer in RAM, as before. DZ_DZMEM=0 = never.
 */
static uint32_t *direct_ptr(int i, int w, int h, size_t st, int autoflush)
{
	if (!autoflush || (size_t)w * 4 != st || (size_t)h * st > DZ_SLOT_PITCH)
		return NULL;
	return (uint32_t *)dz_slot_wb(i);
}

/* drop the shadow: free it, or only forget the slot pointer; a direct
 * surface's slot goes back to write-combined (the module flushes it: its
 * lines are in DDR before anyone else maps or writes the slot) */
static int clean_pending(surf_t *s);

static void unshadow(surf_t *s)
{
	int direct = s->direct;

	if (direct && s->npend)
		clean_pending(s);	/* the module flushes too: this is cheaper */

	if (!direct)
		free(s->shadow);
	s->shadow = NULL;
	s->direct = 0;
	if (direct)
		dz_slot_cache((int)(s - surf), 0);
}

static void surf_release(int i)
{
	surf_t *s = &surf[i];

	dz_draw_movie_stop(i);
	unshadow(s);
	s->ramonly = 0;
	s->evicted = 0;
	s->dx0 = s->dy0 = s->dx1 = s->dy1 = 0;
}

/*
 * Memory trim (2026-11-19). A shadow whose changes are all in the slot
 * (nothing dirty, autoflush on) is a copy of the slot memory: it can go
 * and come back from the slot on the next use (get(): adopt_rows), the
 * movie of the slot keeps playing. The board has ~144 MB for Linux and a
 * full shadow is 8.1 MB: on 2026-11-18 seven of them + a movie + a PNG save
 * ran it out of memory and the kernel killed debazd.
 */
static int evictable(const surf_t *s)
{
	return s->shadow && !s->direct && s->autoflush && (s->dx1 <= s->dx0 || s->dy1 <= s->dy0);
}

static void evict(int i)
{
	surf_t *s = &surf[i];

	unshadow(s);
	s->ramonly = 0;			/* back to the slot itself when possible */
	s->evicted = 1;			/* w, h, stride kept: adopt at that size */
}

/*
 * Free clean shadows, least recently used first, until want_kb are
 * available; never `keep` and never one used in the last idle_s seconds (an
 * operation can hold two shadows: src + dst, get() passes 1 s). deep = also
 * the transform back buffer and the decode scratch: only BETWEEN jobs.
 */
long dz_draw_trim(long want_kb, int keep, double idle_s, int deep)
{
	long kb;
	double now = mono_s();

	if (deep) {
		dz_xform_trim();	/* the transform back buffer (a whole surface) */
		dz_img_trim();		/* this thread's decode scratch */
	}
	kb = mem_avail_kb();
	while (kb >= 0 && kb < want_kb) {
		int best = -1;

		for (int i = 0; i < DZ_SLOTS; i++)
			if (i != keep && evictable(&surf[i]) && now - surf[i].used >= idle_s &&
			    (best < 0 || surf[i].used < surf[best].used))
				best = i;
		if (best < 0)
			break;
		evict(best);
		fprintf(stderr, "dz_draw: memory: slot %d paint buffer freed (rebuilt from the slot "
			"on its next use)\n", best);
		kb = mem_avail_kb();
	}
	return kb;
}

/* once a second from the pixel thread: low memory = trim; idle buffers go */
#define TRIM_LOW_KB	(48 * 1024)
#define TRIM_IDLE_S	60.0
void dz_draw_mem_tick(void)
{
	static double next;
	double now = mono_s();
	long kb;

	if (now < next)
		return;
	next = now + 1.0;
	kb = mem_avail_kb();
	if (kb >= 0 && kb < TRIM_LOW_KB)
		dz_draw_trim(TRIM_LOW_KB + 16 * 1024, -1, 2.0, 1);
	for (int i = 0; i < DZ_SLOTS; i++)
		if (evictable(&surf[i]) && now - surf[i].used >= TRIM_IDLE_S)
			evict(i);
}

/* someone else writes slot i directly (slit.c): drop its paint buffer, the
 * next draw continues on the slot's picture (a movie keeps playing) */
void dz_draw_adopt(int i)
{
	if (i < 0 || i >= DZ_SLOTS || (!surf[i].shadow && surf[i].evicted))
		return;			/* nothing to drop (slit.c calls it each frame) */
	surf[i].ramonly = 0;
	if (surf[i].shadow) {
		if (surf[i].direct)	/* its lines to DDR before the other writer */
			dz_draw_present(i);
		unshadow(&surf[i]);
		surf[i].dx0 = surf[i].dy0 = surf[i].dx1 = surf[i].dy1 = 0;
		surf[i].evicted = 1;
	} else if (!surf[i].evicted) {
		size_t st;

		canvas_size(i, &surf[i].w, &surf[i].h, &st);
		surf[i].stride = st;
		surf[i].alpha = 256;
		surf[i].blend = DZ_BLEND_NORMAL;
		surf[i].autoflush = 1;
		surf[i].evicted = 1;
	}
	surf[i].iname[0] = 0;
}

/* after a debazd restart: the slots still hold the pictures; the first draw
 * on a slot continues on its picture instead of a black canvas */
void dz_draw_adopt_all(void)
{
	for (int i = 0; i < DZ_SLOTS; i++)
		if (!surf[i].shadow) {
			size_t st;

			canvas_size(i, &surf[i].w, &surf[i].h, &st);
			surf[i].stride = st;
			surf[i].alpha = 256;
			surf[i].blend = DZ_BLEND_NORMAL;
			surf[i].autoflush = 1;
			surf[i].evicted = 1;
		}
}

/*
 * Shared slots (2026-11-20, ROADMAP.md section 19). A slot is LIVE while
 * another writer refreshes it: a movie plays there, it is the capture
 * slot, or (dz_draw_live_hook) a script runs there. On a live slot the
 * slot memory is the picture:
 *   - brush, stroke, line, rect, ellipse, solid / gradient / corners with
 *     a rectangle SPLAT: the op's rectangle is read from the slot into a
 *     buffer of that size (rd, origin ox / oy), drawn and written back.
 *     The other writer keeps running.
 *   - the other users of the paint buffer (text, shapes, sprites via
 *     dz_surf_splat; the take-over ops before they stop the writer) get a
 *     buffer read from the slot once per OSC message; dz_draw_job_end
 *     frees it after the message (it is old as soon as the writer writes).
 */
int (*dz_draw_live_hook)(int slot);
static unsigned job = 1;
static struct {
	int    on, slot;
	surf_t t;
} rd;

static int live(int i)
{
	return surf[i].player > 0 || i == DZ_SLOT_CAPTURE || (dz_draw_live_hook && dz_draw_live_hook(i));
}

int dz_draw_live(int i)
{
	return i >= 0 && i < DZ_SLOTS && live(i);
}

static surf_t *get(int i)
{
	surf_t *s;
	int w, h;
	size_t st;

	if (i < 0 || i >= DZ_SLOTS)
		return NULL;
	if (rd.on && i == rd.slot)
		return &rd.t;
	s = &surf[i];
	if (s->shadow && s->job != job && live(i)) {
		s->job = job;		/* first: present() calls get() */
		dz_draw_present(i);	/* what is pending, then read the slot again */
		dz_draw_adopt(i);
	}
	if (live(i))
		s->job = job;
	canvas_size(i, &w, &h, &st);
	if (s->shadow && (s->w != w || s->h != h || s->stride != st))
		surf_release(i);
	s->used = mono_s();
	if (!s->shadow) {
		/* never on a live slot: another writer (fbfeed, a script) writes
		 * it through the write-through mapping, and dirty write-back
		 * lines of the same memory on the other core = mismatched
		 * cache attributes (2026-11-20: the board hung in the first
		 * test that did that) */
		uint32_t *d = s->ramonly || live(i) ? NULL :
			      direct_ptr(i, w, h, st, s->evicted ? s->autoflush : 1);

		if (d) {			/* the slot itself: nothing to read */
			if (!s->evicted) {
				s->alpha = 256;
				s->blend = DZ_BLEND_NORMAL;
				s->autoflush = 1;
			}
			s->w = w;
			s->h = h;
			s->stride = st;
			s->shadow = d;
			s->direct = 1;
			s->evicted = 0;
			return s;
		}
	}
	if (!s->shadow) {
		size_t bytes = (size_t)w * h * sizeof(uint32_t);
		long kb = mem_avail_kb();
		/* rebuilt from the slot: it was freed clean at this size */
		int adopt = s->evicted && s->w == w && s->h == h && s->stride == st;
		/* a live slot: always its picture (2026-11-20), and the defaults
		 * only for a surface never set up */
		int read = adopt || live(i), fresh = !adopt && !s->evicted;

		if (kb >= 0 && kb - (long)(bytes / 1024) < SURF_RESERVE_KB)
			kb = dz_draw_trim(SURF_RESERVE_KB + (long)(bytes / 1024), i, 1.0, 0);
		if (kb >= 0 && kb - (long)(bytes / 1024) < SURF_RESERVE_KB) {
			fprintf(stderr, "dz_draw: surface %d needs %zu kB, %ld kB free: refused "
				"(/surface/<s>/free, or /surface/<s>/canvas mode)\n", i, bytes / 1024, kb);
			surf_err = "no RAM for the surface: /surface/<s>/free others, "
				   "or /surface/<s>/canvas mode";
			return NULL;
		}
		if (fresh) {			/* a new surface: the defaults */
			s->alpha = 256;
			s->blend = DZ_BLEND_NORMAL;
			s->autoflush = 1;
		}
		s->w = w;
		s->h = h;
		s->stride = st;
		s->shadow = malloc((size_t)s->w * s->h * sizeof(uint32_t));
		if (!s->shadow) {
			fprintf(stderr, "dz_draw: no memory for surface %d\n", i);
			surf_err = "no RAM for the surface";
			return NULL;
		}
		s->evicted = 0;
		if (!read || adopt_rows(s, i) < 0)
			for (size_t k = 0; k < (size_t)s->w * s->h; k++)
				s->shadow[k] = 0xFF000000u;
	}
	return s;
}

/* 0 = full slot, 1 = mode size; a change starts the surface again */
int dz_draw_canvas(int i, int mode)
{
	if (i < 0 || i >= DZ_SLOTS || mode < 0 || mode > 1)
		return -1;
	if (canvas_mode[i] != mode) {
		canvas_mode[i] = (unsigned char)mode;
		if (surf[i].shadow)
			surf_release(i);
	}
	return 0;
}

/* the canvas setting and size (the size it has, or would have on first use);
 * *bytes = RAM in use for the shadow (0 = not allocated) */
int dz_draw_canvas_get(int i, int *w, int *h, size_t *bytes)
{
	size_t st;

	if (i < 0 || i >= DZ_SLOTS)
		return -1;
	canvas_size(i, w, h, &st);
	*bytes = surf[i].shadow && !surf[i].direct ? (size_t)surf[i].w * surf[i].h * 4 : 0;
	return canvas_mode[i];
}

/* give the shadow back (the slot memory keeps its picture); a later draw
 * allocates a black one again */
void dz_draw_free(int i)
{
	if (i >= 0 && i < DZ_SLOTS && surf[i].shadow)
		surf_release(i);
}

const char *dz_draw_take_err(void)
{
	const char *e = surf_err;

	surf_err = NULL;
	return e;
}

void dz_draw_close(void)
{
	for (int i = 0; i < DZ_SLOTS; i++) {
		dz_draw_movie_stop(i);
		unshadow(&surf[i]);
		memset(&surf[i], 0, sizeof(surf[i]));
	}
}

/* ---- dirty tracking + present -------------------------------------------- */
static void dirty(surf_t *s, int x0, int y0, int x1, int y1)
{
	if (s->dx1 <= s->dx0 || s->dy1 <= s->dy0) {
		s->dx0 = x0; s->dy0 = y0; s->dx1 = x1; s->dy1 = y1;
		return;
	}
	if (x0 < s->dx0) s->dx0 = x0;
	if (y0 < s->dy0) s->dy0 = y0;
	if (x1 > s->dx1) s->dx1 = x1;
	if (y1 > s->dy1) s->dy1 = y1;
}

int dz_draw_present(int i)
{
	surf_t *s = get(i);
	uint8_t *dev;
	int x0, y0, x1, y1;

	if (!s)
		return -1;
	if (s->dx1 <= s->dx0 || s->dy1 <= s->dy0)
		return 0;
	if (s->direct) {
		/* the changes are in the slot already, maybe still in the caches.
		 * The clean waits for the frame tick (dz_draw_flush_cleans): one
		 * pass over all rectangles of the frame instead of a SYNC ioctl
		 * per op (sw/SLOTMEM.md T4: +0.1-0.6 ms per small op). Autoflush
		 * = on screen within a frame. */
		dz_rect r = { s->dx0, s->dy0, s->dx1 - s->dx0, s->dy1 - s->dy0 };
		int k;

		s->dx0 = s->dy0 = s->dx1 = s->dy1 = 0;
		for (k = 0; k < s->npend; k++) {	/* overlaps or touches: merge */
			dz_rect *q = &s->pend[k];

			if (r.x <= q->x + q->w && q->x <= r.x + r.w &&
			    r.y <= q->y + q->h && q->y <= r.y + r.h) {
				int x0 = r.x < q->x ? r.x : q->x, y0 = r.y < q->y ? r.y : q->y;
				int x1 = r.x + r.w > q->x + q->w ? r.x + r.w : q->x + q->w;
				int y1 = r.y + r.h > q->y + q->h ? r.y + r.h : q->y + q->h;

				*q = (dz_rect){ x0, y0, x1 - x0, y1 - y0 };
				return 0;
			}
		}
		if (s->npend < (int)(sizeof(s->pend) / sizeof(s->pend[0]))) {
			s->pend[s->npend++] = r;
			return 0;
		}
		for (k = 1; k < s->npend; k++) {	/* full: one bounding box */
			dz_rect *q = &s->pend[k], *b = &s->pend[0];
			int x0 = b->x < q->x ? b->x : q->x, y0 = b->y < q->y ? b->y : q->y;
			int x1 = b->x + b->w > q->x + q->w ? b->x + b->w : q->x + q->w;
			int y1 = b->y + b->h > q->y + q->h ? b->y + b->h : q->y + q->h;

			*b = (dz_rect){ x0, y0, x1 - x0, y1 - y0 };
		}
		s->npend = 1;
		{
			dz_rect *b = &s->pend[0];
			int x0 = b->x < r.x ? b->x : r.x, y0 = b->y < r.y ? b->y : r.y;
			int x1 = b->x + b->w > r.x + r.w ? b->x + b->w : r.x + r.w;
			int y1 = b->y + b->h > r.y + r.h ? b->y + b->h : r.y + r.h;

			*b = (dz_rect){ x0, y0, x1 - x0, y1 - y0 };
		}
		return 0;
	}
	dev = dz_slot(i, (size_t)(s->oy + s->h - 1) * s->stride + (size_t)(s->ox + s->w) * 4, NULL);
	if (!dev)
		return -1;
	x0 = s->dx0; y0 = s->dy0; x1 = s->dx1; y1 = s->dy1;
	for (int y = y0; y < y1; y++)
		memcpy(dev + (size_t)(y + s->oy) * s->stride + (size_t)(x0 + s->ox) * 4,
		       s->shadow + (size_t)y * s->w + x0, (size_t)(x1 - x0) * 4);
	/* drain the write buffer: the VDMA reads DDR and does not snoop */
	__sync_synchronize();
	s->dx0 = s->dy0 = s->dx1 = s->dy1 = 0;
	return 0;
}

/* clean the pending rectangles of direct surface s (row by row when that
 * touches much less than one range over all rows: a call costs ~2 KB) */
static int clean_pending(surf_t *s)
{
	int rc = 0;

	for (int k = 0; k < s->npend; k++) {
		dz_rect *r = &s->pend[k];
		const uint8_t *b = (const uint8_t *)s->shadow;
		size_t rb = (size_t)r->w * 4, rows = (size_t)r->h;
		size_t all = (rows - 1) * s->stride + rb;

		if (!s->shadow || !rows || !rb)
			continue;
		b += (size_t)r->y * s->stride + (size_t)r->x * 4;
		if (rows * (rb + 2048) < all)
			for (size_t y = 0; y < rows; y++)
				rc |= dz_slot_clean(b + y * s->stride, rb);
		else
			rc |= dz_slot_clean(b, all);
	}
	s->npend = 0;
	return rc;
}

/* the frame tick (pix.c): the presents of this frame reach DDR */
void dz_draw_flush_cleans(void)
{
	for (int i = 0; i < DZ_SLOTS; i++)
		if (surf[i].direct && surf[i].npend)
			clean_pending(&surf[i]);
}

int dz_draw_present_all(int i)
{
	surf_t *s = get(i);

	if (!s)
		return -1;
	dirty(s, 0, 0, s->w, s->h);
	return dz_draw_present(i);
}

static int fails;	/* operations whose present failed, see dz_draw_take_fails */

int dz_draw_take_fails(void)
{
	int n = fails;

	fails = 0;
	return n;
}

static void finish(surf_t *s, int i)
{
	if (s->autoflush && dz_draw_present(i) < 0)
		fails++;
}

void dz_draw_set_alpha(int i, float a)
{
	surf_t *s = get(i);

	if (!s)
		return;
	a = a < 0.0f ? 0.0f : (a > 1.0f ? 1.0f : a);
	s->alpha = (unsigned)(a * 256.0f + 0.5f);
}

void dz_draw_set_auto(int i, int on)
{
	surf_t *s = get(i);

	if (!s || rd.on)
		return;
	on = on != 0;
	if (on == s->autoflush)
		return;
	/* a direct surface shows its changes (cache write-backs): batch mode
	 * needs a buffer in RAM; back to autoflush = back to the slot */
	if (s->direct || (on && direct_ptr(i, s->w, s->h, s->stride, 1))) {
		dz_draw_present(i);
		unshadow(s);
		s->evicted = 1;		/* get(): the slot's picture */
	}
	if (on)
		s->ramonly = 0;
	s->autoflush = on;
}

/* ---- pixels --------------------------------------------------------------- */
static uint32_t pack(dz_color c)	/* a8r8g8b8 */
{
	return 0xFF000000u | ((uint32_t)c.r << 16) | ((uint32_t)c.g << 8) | c.b;
}

static uint32_t mix(uint32_t d, uint32_t v, unsigned a)
{
	int dr, dg, db;

	if (a >= 256)
		return v;
	if (a == 0)
		return d;
	dr = (int)((d >> 16) & 0xFF); dg = (int)((d >> 8) & 0xFF); db = (int)(d & 0xFF);
	dr += ((((int)(v >> 16) & 0xFF) - dr) * (int)a) >> 8;
	dg += ((((int)(v >> 8) & 0xFF) - dg) * (int)a) >> 8;
	db += ((((int)v & 0xFF) - db) * (int)a) >> 8;
	return 0xFF000000u | ((uint32_t)dr << 16) | ((uint32_t)dg << 8) | (uint32_t)db;
}

/* d = destination pixel, v = new colour, a = coverage 0..256, mode = dz_blend */
static uint32_t blendpx(uint32_t d, uint32_t v, unsigned a, int mode)
{
	unsigned dr, dg, db, vr, vg, vb, r, g, b;

	if (mode == DZ_BLEND_NORMAL)
		return mix(d, v, a);
	if (a == 0)
		return d;
	dr = (d >> 16) & 0xFF; dg = (d >> 8) & 0xFF; db = d & 0xFF;
	vr = (v >> 16) & 0xFF; vg = (v >> 8) & 0xFF; vb = v & 0xFF;
	switch (mode) {
	case DZ_BLEND_ADD:	/* light painting: coverage scales the light */
		r = dr + ((vr * a) >> 8); g = dg + ((vg * a) >> 8); b = db + ((vb * a) >> 8);
		r = r > 255 ? 255 : r; g = g > 255 ? 255 : g; b = b > 255 ? 255 : b;
		return 0xFF000000u | (r << 16) | (g << 8) | b;
	case DZ_BLEND_LIGHTEN:
		r = vr > dr ? vr : dr; g = vg > dg ? vg : dg; b = vb > db ? vb : db;
		break;
	case DZ_BLEND_MULTIPLY:
		r = dr * vr / 255; g = dg * vg / 255; b = db * vb / 255;
		break;
	default:
		return mix(d, v, a);
	}
	return mix(d, 0xFF000000u | (r << 16) | (g << 8) | b, a);
}

/* one pixel, with the surface alpha and blend mode, scaled by cov (0..256) */
static void put(surf_t *s, uint32_t *p, uint32_t v, unsigned cov)
{
	unsigned a = (s->alpha * cov) >> 8;

	*p = (a >= 256 && s->blend == DZ_BLEND_NORMAL) ? v : blendpx(*p, v, a, s->blend);
}

static int clip(const surf_t *s, dz_rect *r)
{
	if (r->w == 0 && r->h == 0 && r->x == 0 && r->y == 0) {
		r->w = s->w;
		r->h = s->h;
	}
	if (r->w < 0) { r->x += r->w; r->w = -r->w; }
	if (r->h < 0) { r->y += r->h; r->h = -r->h; }
	if (r->x < 0) { r->w += r->x; r->x = 0; }
	if (r->y < 0) { r->h += r->y; r->y = 0; }
	if (r->x + r->w > s->w) r->w = s->w - r->x;
	if (r->y + r->h > s->h) r->h = s->h - r->y;
	return r->w > 0 && r->h > 0;
}

static void span(surf_t *s, int y, int x0, int x1, uint32_t v)
{
	uint32_t *p;

	if (y < 0 || y >= s->h)
		return;
	if (x0 < 0) x0 = 0;
	if (x1 > s->w) x1 = s->w;
	if (x1 <= x0)
		return;
	p = s->shadow + (size_t)y * s->w;
	if (s->alpha >= 256 && s->blend == DZ_BLEND_NORMAL)	/* plain: a fill (2026-11-20: the */
		for (int x = x0; x < x1; x++)			/* erase boxes of 17 sprites per frame) */
			p[x] = v;
	else
		for (int x = x0; x < x1; x++)
			put(s, &p[x], v, 256);
	dirty(s, x0, y, x1, y + 1);			/* both: the present copies it */
}

/* ---- splat on a live slot -------------------------------------------------- */
/* start: the slot rectangle x0..x1, y0..y1 (exclusive, clipped to the
 * canvas) into a buffer of its size; -1 = nothing to draw, -2 = no RAM */
static int splat_begin(int i, int x0, int y0, int x1, int y1, int *ox, int *oy)
{
	surf_t *b = &surf[i], *t = &rd.t;
	int w, h, have = b->shadow || b->evicted;
	size_t st;

	canvas_size(i, &w, &h, &st);
	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 > w) x1 = w;
	if (y1 > h) y1 = h;
	if (x1 <= x0 || y1 <= y0)
		return -1;
	if (b->shadow) {		/* a full buffer is old here: drop it */
		b->job = job;		/* present() -> get(): no new read */
		dz_draw_present(i);
		dz_draw_adopt(i);
	}
	memset(t, 0, sizeof(*t));
	t->w = x1 - x0;
	t->h = y1 - y0;
	t->stride = st;
	t->ox = x0;
	t->oy = y0;
	t->alpha = have ? b->alpha : 256;
	t->blend = have ? b->blend : DZ_BLEND_NORMAL;
	t->autoflush = 1;
	t->shadow = malloc((size_t)t->w * t->h * 4);
	if (!t->shadow) {
		surf_err = "no RAM for the splat";
		return -2;
	}
	if (adopt_rows(t, i) < 0) {
		free(t->shadow);
		return -2;
	}
	b->iname[0] = 0;
	rd.slot = i;
	rd.on = 1;
	*ox = x0;
	*oy = y0;
	return 0;
}

static void splat_end(void)
{
	free(rd.t.shadow);
	rd.t.shadow = NULL;
	rd.on = 0;
}

/* in an op: on a live slot, run the op again on the rectangle's buffer
 * (call uses ox_ / oy_ to move its coordinates) and return its result */
#define SPLAT(i, x0, y0, x1, y1, call) do {					\
		int ox_, oy_, rc_ = splat_begin((i), (x0), (y0), (x1), (y1), &ox_, &oy_); \
		if (rc_ == -1)							\
			return 0;						\
		if (rc_ < 0)							\
			return -1;						\
		rc_ = (call);							\
		splat_end();							\
		return rc_;							\
	} while (0)
#define SPLATTING(i)	(!rd.on && live(i))

static int is_all(dz_rect r)
{
	return r.x == 0 && r.y == 0 && r.w == 0 && r.h == 0;
}

static dz_rect norm_rect(dz_rect r)
{
	if (r.w < 0) { r.x += r.w; r.w = -r.w; }
	if (r.h < 0) { r.y += r.h; r.h = -r.h; }
	return r;
}

/* the buffer of the canvas for text, shapes and sprites. On a live slot
 * only the area x0..x1, y0..y1 (exclusive) is read from the slot, into a
 * full-size buffer whose other pages are never touched (malloc = lazy
 * zero pages): the op must draw inside the area. The buffer lives for
 * this OSC message (dz_draw_job_end); the other writer keeps running. */
uint32_t *dz_surf_splat_area(int i, int *w, int *h, int x0, int y0, int x1, int y1)
{
	surf_t *s;
	int cw, ch;
	size_t st;
	const uint8_t *dev;

	if (i < 0 || i >= DZ_SLOTS || !live(i))
		return dz_surf(i, w, h);
	s = &surf[i];
	canvas_size(i, &cw, &ch, &st);
	if (s->shadow && (s->job != job || s->w != cw || s->h != ch || s->stride != st)) {
		s->job = job;		/* present() -> get(): no new read */
		dz_draw_present(i);
		dz_draw_adopt(i);
	}
	if (!s->shadow) {
		long kb = mem_avail_kb(), need = (long)((size_t)cw * ch * 4 / 1024);

		if (kb >= 0 && kb - need < SURF_RESERVE_KB)
			kb = dz_draw_trim(SURF_RESERVE_KB + need, i, 1.0, 0);
		if (kb >= 0 && kb - need < SURF_RESERVE_KB) {
			surf_err = "no RAM for the surface";
			return NULL;
		}
		if (!s->evicted) {		/* never set up: the defaults */
			s->alpha = 256;
			s->blend = DZ_BLEND_NORMAL;
			s->autoflush = 1;
		}
		s->w = cw;
		s->h = ch;
		s->stride = st;
		s->shadow = malloc((size_t)cw * ch * 4);	/* not filled: lazy pages */
		if (!s->shadow) {
			surf_err = "no RAM for the surface";
			return NULL;
		}
		s->evicted = 0;
		s->dx0 = s->dy0 = s->dx1 = s->dy1 = 0;
	}
	s->job = job;
	s->used = mono_s();
	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 > cw) x1 = cw;
	if (y1 > ch) y1 = ch;
	dev = dz_slot_rd(i, (size_t)(ch - 1) * st + (size_t)cw * 4);
	if (dev && x1 > x0)
		for (int y = y0; y < y1; y++)
			memcpy(s->shadow + (size_t)y * cw + x0, dev + (size_t)y * st + (size_t)x0 * 4,
			       (size_t)(x1 - x0) * 4);
	s->iname[0] = 0;
	*w = cw;
	*h = ch;
	return s->shadow;
}

uint32_t *dz_surf_splat(int i, int *w, int *h)
{
	return dz_surf_splat_area(i, w, h, 0, 0, 1 << 20, 1 << 20);
}

/* after each OSC message (pixel thread): the buffers read from live slots
 * this message are old now: present what is pending, free them */
void dz_draw_job_end(void)
{
	for (int i = 0; i < DZ_SLOTS; i++)
		if (surf[i].shadow && surf[i].job == job && live(i)) {
			dz_draw_present(i);
			dz_draw_adopt(i);
		}
	job++;
	if (!job)
		job = 1;
}

/* ---- drawing ---------------------------------------------------------------- */
int dz_draw_solid(int i, dz_color c, dz_rect r)
{
	if (SPLATTING(i) && !is_all(r)) {
		dz_rect n = norm_rect(r);

		if (!n.w || !n.h)
			return 0;
		SPLAT(i, n.x, n.y, n.x + n.w, n.y + n.h,
		      dz_draw_solid(i, c, (dz_rect){ n.x - ox_, n.y - oy_, n.w, n.h }));
	}
	surf_t *s = get(i);
	uint32_t v;

	if (!s || !clip(s, &r))
		return -1;
	dz_draw_movie_stop(i);
	v = pack(c);
	for (int y = r.y; y < r.y + r.h; y++)
		span(s, y, r.x, r.x + r.w, v);
	finish(s, i);
	return 0;
}

int dz_draw_bars(int i)
{
	static const dz_color bars[8] = {
		{ 255, 255, 255 }, { 255, 255, 0 }, { 0, 255, 255 }, { 0, 255, 0 },
		{ 255, 0, 255 },   { 255, 0, 0 },   { 0, 0, 255 },   { 0, 0, 0 },
	};
	surf_t *s = get(i);

	if (!s)
		return -1;
	dz_draw_movie_stop(i);
	for (int b = 0; b < 8; b++) {
		int x0 = s->w * b / 8, x1 = s->w * (b + 1) / 8;

		for (int y = 0; y < s->h; y++)
			span(s, y, x0, x1, pack(bars[b]));
	}
	finish(s, i);
	return 0;
}

int dz_draw_gradient(int i, dz_color a, dz_color b, float degrees, dz_rect r)
{
	if (SPLATTING(i) && !is_all(r)) {
		dz_rect n = norm_rect(r);

		if (!n.w || !n.h)
			return 0;
		SPLAT(i, n.x, n.y, n.x + n.w, n.y + n.h,
		      dz_draw_gradient(i, a, b, degrees, (dz_rect){ n.x - ox_, n.y - oy_, n.w, n.h }));
	}
	surf_t *s = get(i);
	float rad, ca, sa, p0, p1, den, corner[4];

	if (!s || !clip(s, &r))
		return -1;
	dz_draw_movie_stop(i);
	rad = degrees * (float)M_PI / 180.0f;
	ca = cosf(rad);
	sa = sinf(rad);
	corner[0] = 0.0f;
	corner[1] = (float)(r.w - 1) * ca;
	corner[2] = (float)(r.h - 1) * sa;
	corner[3] = corner[1] + corner[2];
	p0 = p1 = 0.0f;
	for (int k = 1; k < 4; k++) {
		if (corner[k] < p0) p0 = corner[k];
		if (corner[k] > p1) p1 = corner[k];
	}
	den = p1 - p0;
	if (den == 0.0f)
		den = 1.0f;
	for (int y = 0; y < r.h; y++) {
		float base = (float)y * sa - p0;
		uint32_t *row = s->shadow + (size_t)(r.y + y) * s->w;

		for (int x = 0; x < r.w; x++) {
			float t = (base + (float)x * ca) / den;
			uint32_t v;

			t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
			v = pack(DZ_RGB8(a.r + (int)((b.r - a.r) * t),
					 a.g + (int)((b.g - a.g) * t),
					 a.b + (int)((b.b - a.b) * t)));
			put(s, &row[r.x + x], v, 256);
		}
	}
	dirty(s, r.x, r.y, r.x + r.w, r.y + r.h);
	finish(s, i);
	return 0;
}

int dz_draw_corners(int i, dz_color tl, dz_color tr, dz_color bl, dz_color br,
		    dz_rect r)
{
	if (SPLATTING(i) && !is_all(r)) {
		dz_rect n = norm_rect(r);

		if (!n.w || !n.h)
			return 0;
		SPLAT(i, n.x, n.y, n.x + n.w, n.y + n.h,
		      dz_draw_corners(i, tl, tr, bl, br, (dz_rect){ n.x - ox_, n.y - oy_, n.w, n.h }));
	}
	surf_t *s = get(i);

	if (!s || !clip(s, &r))
		return -1;
	dz_draw_movie_stop(i);
	for (int y = 0; y < r.h; y++) {
		int vq = r.h > 1 ? y * 256 / (r.h - 1) : 0;
		int lr = tl.r + (((bl.r - tl.r) * vq) >> 8);
		int lg = tl.g + (((bl.g - tl.g) * vq) >> 8);
		int lb = tl.b + (((bl.b - tl.b) * vq) >> 8);
		int rr = tr.r + (((br.r - tr.r) * vq) >> 8);
		int rg = tr.g + (((br.g - tr.g) * vq) >> 8);
		int rb = tr.b + (((br.b - tr.b) * vq) >> 8);
		uint32_t *row = s->shadow + (size_t)(r.y + y) * s->w;

		for (int x = 0; x < r.w; x++) {
			int uq = r.w > 1 ? x * 256 / (r.w - 1) : 0;
			uint32_t v = pack(DZ_RGB8(lr + (((rr - lr) * uq) >> 8),
						  lg + (((rg - lg) * uq) >> 8),
						  lb + (((rb - lb) * uq) >> 8)));

			put(s, &row[r.x + x], v, 256);
		}
	}
	dirty(s, r.x, r.y, r.x + r.w, r.y + r.h);
	finish(s, i);
	return 0;
}

int dz_draw_rect(int i, dz_color c, dz_rect r, int t)
{
	if (t <= 0)
		return dz_draw_solid(i, c, r);
	if (SPLATTING(i) && !is_all(r)) {
		dz_rect n = norm_rect(r);

		if (!n.w || !n.h)
			return 0;
		SPLAT(i, n.x, n.y, n.x + n.w, n.y + n.h,
		      dz_draw_rect(i, c, (dz_rect){ n.x - ox_, n.y - oy_, n.w, n.h }, t));
	}
	surf_t *s = get(i);
	uint32_t v;

	if (!s)
		return -1;
	if (t <= 0)
		return dz_draw_solid(i, c, r);
	if (!clip(s, &r))
		return -1;
	dz_draw_movie_stop(i);
	v = pack(c);
	if (t > r.h / 2 + 1)
		t = r.h / 2 + 1;
	for (int y = r.y; y < r.y + r.h; y++) {
		if (y < r.y + t || y >= r.y + r.h - t) {
			span(s, y, r.x, r.x + r.w, v);
		} else {
			span(s, y, r.x, r.x + t, v);
			span(s, y, r.x + r.w - t, r.x + r.w, v);
		}
	}
	finish(s, i);
	return 0;
}

int dz_draw_ellipse(int i, dz_color c, int cx, int cy, int rx, int ry, int t)
{
	if (SPLATTING(i) && rx > 0 && ry > 0)
		SPLAT(i, cx - rx - 1, cy - ry - 1, cx + rx + 2, cy + ry + 2,
		      dz_draw_ellipse(i, c, cx - ox_, cy - oy_, rx, ry, t));
	surf_t *s = get(i);
	uint32_t v;

	if (!s || rx <= 0 || ry <= 0)
		return -1;
	dz_draw_movie_stop(i);
	v = pack(c);
	if (t < 0)
		t = 0;
	for (int y = cy - ry; y <= cy + ry; y++) {
		float dy, k, ho, hi = 0.0f;

		if (y < 0 || y >= s->h)
			continue;
		dy = (float)(y - cy) / (float)ry;
		k = 1.0f - dy * dy;
		if (k < 0.0f)
			continue;
		ho = (float)rx * sqrtf(k);
		if (t > 0 && rx - t > 0 && ry - t > 0) {
			float di = (float)(y - cy) / (float)(ry - t);
			float ki = 1.0f - di * di;

			if (ki > 0.0f)
				hi = (float)(rx - t) * sqrtf(ki);
		}
		if (t == 0 || hi <= 0.0f) {
			span(s, y, cx - (int)ho, cx + (int)ho + 1, v);
		} else {
			span(s, y, cx - (int)ho, cx - (int)hi, v);
			span(s, y, cx + (int)hi + 1, cx + (int)ho + 1, v);
		}
	}
	finish(s, i);
	return 0;
}

/* ---- painting: brush, line, stroke, fade ----------------------------------- */
void dz_draw_set_blend(int i, int mode)
{
	surf_t *s = get(i);

	if (s && mode >= DZ_BLEND_NORMAL && mode <= DZ_BLEND_MULTIPLY)
		s->blend = mode;
}

/*
 * Soft round stamp. Full coverage inside radius*hardness, then a linear
 * falloff to 0 at radius. hardness 1 = hard edge. No present.
 */
static void stamp(surf_t *s, uint32_t v, float cx, float cy, float r, float hard)
{
	int x0 = (int)floorf(cx - r), x1 = (int)ceilf(cx + r);
	int y0 = (int)floorf(cy - r), y1 = (int)ceilf(cy + r);
	float ri, edge;

	if (r < 0.5f)
		r = 0.5f;
	hard = hard < 0.0f ? 0.0f : (hard > 1.0f ? 1.0f : hard);
	ri = r * hard;
	edge = r - ri > 0.5f ? r - ri : 0.5f;	/* at least half a pixel of AA */
	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 > s->w - 1) x1 = s->w - 1;
	if (y1 > s->h - 1) y1 = s->h - 1;
	for (int y = y0; y <= y1; y++) {
		uint32_t *row = s->shadow + (size_t)y * s->w;
		float dy = (float)y - cy;

		for (int x = x0; x <= x1; x++) {
			float dx = (float)x - cx, d = sqrtf(dx * dx + dy * dy);
			unsigned cov;

			if (d >= r)
				continue;
			cov = d <= ri ? 256u : (unsigned)(256.0f * (r - d) / edge);
			if (cov > 256)
				cov = 256;
			put(s, &row[x], v, cov);
		}
	}
	if (x1 >= x0 && y1 >= y0)
		dirty(s, x0, y0, x1 + 1, y1 + 1);
}

/* stamps from (x0,y0) to (x1,y1); the first point is skipped when skip0 */
static void stamp_line(surf_t *s, uint32_t v, float x0, float y0, float x1, float y1,
		       float r, float hard, int skip0)
{
	float dx = x1 - x0, dy = y1 - y0, len = sqrtf(dx * dx + dy * dy);
	float step = r / 3.0f > 1.0f ? r / 3.0f : 1.0f;	/* overlap: no gaps */
	int n = (int)(len / step);

	for (int k = skip0 ? 1 : 0; k <= n; k++) {
		float t = n ? (float)k / (float)n : 0.0f;

		stamp(s, v, x0 + dx * t, y0 + dy * t, r, hard);
	}
}

int dz_draw_brush(int i, dz_color c, int x, int y, int radius, float hardness)
{
	if (SPLATTING(i) && radius > 0)
		SPLAT(i, x - radius - 1, y - radius - 1, x + radius + 2, y + radius + 2,
		      dz_draw_brush(i, c, x - ox_, y - oy_, radius, hardness));
	surf_t *s = get(i);

	if (!s || radius <= 0)
		return -1;
	dz_draw_movie_stop(i);
	stamp(s, pack(c), (float)x, (float)y, (float)radius, hardness);
	finish(s, i);
	return 0;
}

int dz_draw_line(int i, dz_color c, int x0, int y0, int x1, int y1, int width)
{
	if (SPLATTING(i)) {
		int m = (width > 1 ? width / 2 : 0) + 2;

		SPLAT(i, (x0 < x1 ? x0 : x1) - m, (y0 < y1 ? y0 : y1) - m,
		      (x0 > x1 ? x0 : x1) + m + 1, (y0 > y1 ? y0 : y1) + m + 1,
		      dz_draw_line(i, c, x0 - ox_, y0 - oy_, x1 - ox_, y1 - oy_, width));
	}
	surf_t *s = get(i);
	uint32_t v;

	if (!s)
		return -1;
	dz_draw_movie_stop(i);
	v = pack(c);
	if (width <= 1) {	/* 1 px Bresenham */
		int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
		int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1, err = dx + dy;

		for (;;) {
			if (x0 >= 0 && x0 < s->w && y0 >= 0 && y0 < s->h) {
				put(s, &s->shadow[(size_t)y0 * s->w + x0], v, 256);
				dirty(s, x0, y0, x0 + 1, y0 + 1);
			}
			if (x0 == x1 && y0 == y1)
				break;
			int e2 = 2 * err;

			if (e2 >= dy) { err += dy; x0 += sx; }
			if (e2 <= dx) { err += dx; y0 += sy; }
		}
	} else {
		stamp_line(s, v, (float)x0, (float)y0, (float)x1, (float)y1,
			   (float)width / 2.0f, 1.0f, 0);
	}
	finish(s, i);
	return 0;
}

int dz_draw_stroke(int i, dz_color c, int radius, float hardness, const int *xy, int npts)
{
	if (SPLATTING(i) && radius > 0 && npts >= 1) {
		int bx0 = xy[0], by0 = xy[1], bx1 = xy[0], by1 = xy[1], rc;
		int *q = malloc(sizeof(int) * 2 * (size_t)npts);

		if (!q)
			return -1;
		for (int k = 1; k < npts; k++) {
			bx0 = xy[2 * k] < bx0 ? xy[2 * k] : bx0;
			bx1 = xy[2 * k] > bx1 ? xy[2 * k] : bx1;
			by0 = xy[2 * k + 1] < by0 ? xy[2 * k + 1] : by0;
			by1 = xy[2 * k + 1] > by1 ? xy[2 * k + 1] : by1;
		}
		{
			int ox_, oy_;

			rc = splat_begin(i, bx0 - radius - 1, by0 - radius - 1, bx1 + radius + 2,
					 by1 + radius + 2, &ox_, &oy_);
			if (rc == 0) {
				for (int k = 0; k < npts; k++) {
					q[2 * k] = xy[2 * k] - ox_;
					q[2 * k + 1] = xy[2 * k + 1] - oy_;
				}
				rc = dz_draw_stroke(i, c, radius, hardness, q, npts);
				splat_end();
			} else if (rc == -1) {
				rc = 0;
			}
		}
		free(q);
		return rc;
	}
	surf_t *s = get(i);
	uint32_t v;

	if (!s || radius <= 0 || npts < 1)
		return -1;
	dz_draw_movie_stop(i);
	v = pack(c);
	stamp(s, v, (float)xy[0], (float)xy[1], (float)radius, hardness);
	for (int k = 1; k < npts; k++)
		stamp_line(s, v, (float)xy[2 * k - 2], (float)xy[2 * k - 1],
			   (float)xy[2 * k], (float)xy[2 * k + 1], (float)radius, hardness, 1);
	finish(s, i);
	return 0;
}

/*
 * Every byte: d + (((t - d) * a) >> 7), a = 0..128 (t = target byte, alpha
 * byte included). NEON does 16 bytes per step; the C loop uses the same
 * formula, so both give the same result.
 */
static void fade_buf(uint8_t *p, size_t len, uint32_t target, unsigned a)
{
	uint8_t tb[4] = { (uint8_t)target, (uint8_t)(target >> 8),
			  (uint8_t)(target >> 16), (uint8_t)(target >> 24) };
	size_t k = 0;

#if defined(__ARM_NEON)
	{
		uint8_t pat[16];
		int16x8_t tlo, thi, av = vdupq_n_s16((int16_t)a);

		for (int j = 0; j < 16; j++)
			pat[j] = tb[j & 3];
		tlo = vreinterpretq_s16_u16(vmovl_u8(vld1_u8(pat)));
		thi = vreinterpretq_s16_u16(vmovl_u8(vld1_u8(pat + 8)));
		for (; k + 16 <= len; k += 16) {
			uint8x16_t d = vld1q_u8(p + k);
			int16x8_t dl = vreinterpretq_s16_u16(vmovl_u8(vget_low_u8(d)));
			int16x8_t dh = vreinterpretq_s16_u16(vmovl_u8(vget_high_u8(d)));

			dl = vaddq_s16(dl, vshrq_n_s16(vmulq_s16(vsubq_s16(tlo, dl), av), 7));
			dh = vaddq_s16(dh, vshrq_n_s16(vmulq_s16(vsubq_s16(thi, dh), av), 7));
			vst1q_u8(p + k, vcombine_u8(vqmovun_s16(dl), vqmovun_s16(dh)));
		}
	}
#endif
	for (; k < len; k++) {
		int d = p[k];

		p[k] = (uint8_t)(d + (((tb[k & 3] - d) * (int)a) >> 7));
	}
}

int dz_draw_fade(int i, float amount, dz_color to)
{
	surf_t *s = get(i);
	unsigned a;
	uint32_t t;

	if (!s)
		return -1;
	dz_draw_movie_stop(i);
	amount = amount < 0.0f ? 0.0f : (amount > 1.0f ? 1.0f : amount);
	a = (unsigned)(amount * 128.0f + 0.5f);	/* 7 bit: products fit in int16 */
	t = pack(to);
	if (s->direct) {
		/* the paint buffer is the slot (write-back): fade in place, the
		 * present cleans it (one memory type per slot: the old store
		 * through a write-through alias lost writes, sw/SLOTMEM.md) */
		fade_buf((uint8_t *)s->shadow, (size_t)s->w * 4 * s->h, t, a);
		dirty(s, 0, 0, s->w, s->h);
		finish(s, i);
		return 0;
	}
	if (s->autoflush) {
		/* fade + present in one pass: copy each row while it is in cache */
		size_t rowb = (size_t)s->w * 4;
		uint8_t *dev = dz_slot(i, (size_t)(s->h - 1) * s->stride + rowb, NULL);

		if (dz_draw_present(i) < 0 || !dev) {	/* flush pending work first */
			fails++;
			fade_buf((uint8_t *)s->shadow, rowb * s->h, t, a);
			dirty(s, 0, 0, s->w, s->h);
			return -1;
		}
		for (int y = 0; y < s->h; y++) {
			uint8_t *row = (uint8_t *)(s->shadow + (size_t)y * s->w);

			fade_buf(row, rowb, t, a);
			memcpy(dev + (size_t)y * s->stride, row, rowb);
		}
		__sync_synchronize();
		return 0;
	}
	fade_buf((uint8_t *)s->shadow, (size_t)s->w * s->h * 4, t, a);
	dirty(s, 0, 0, s->w, s->h);
	return 0;
}

/*
 * Copy the real content of slot src (live capture, a paused movie, ...) into
 * the painting buffer of surface i. The slot is uncached memory: this read is
 * slow (tens of ms) - use it to freeze a frame, not every frame.
 */
int dz_draw_grab(int i, int src)
{
	surf_t *s = get(i);
	const uint8_t *dev;

	if (!s || src < 0 || src >= DZ_SLOTS)
		return -1;
	dev = dz_slot_rd(src, (size_t)(s->h - 1) * s->stride + (size_t)s->w * 4);
	if (!dev)
		return -1;
	for (int y = 0; dev != (const uint8_t *)s->shadow && y < s->h; y++) {
		uint32_t *row = s->shadow + (size_t)y * s->w;

		memcpy(row, dev + (size_t)y * s->stride, (size_t)s->w * 4);
		for (int x = 0; x < s->w; x++)
			row[x] |= 0xFF000000u;
	}
	dz_draw_movie_stop(i);		/* after the copy: freezes a playing movie */
	if (src != i) {
		dirty(s, 0, 0, s->w, s->h);
		finish(s, i);
	}
	return 0;
}

int dz_draw_peek(int i, int x, int y, dz_color *c)
{
	surf_t *s = get(i);
	uint32_t v;

	if (!s || x < 0 || y < 0 || x >= s->w || y >= s->h)
		return -1;
	v = s->shadow[(size_t)y * s->w + x];
	*c = DZ_RGB8(v >> 16, v >> 8, v);
	return 0;
}

/* ---- internal interface for dz_sprite.c, dz_xform.c, dz_text.c ------------- */
uint32_t *dz_surf(int i, int *w, int *h)
{
	surf_t *s = get(i);

	if (!s)
		return NULL;
	dz_draw_movie_stop(i);
	s->iname[0] = 0;
	*w = s->w;
	*h = s->h;
	return s->shadow;
}

/* one pixel. Callers run it per pixel (sprites, shapes), so the surface
 * is looked up once per OSC message: get() checks the live state and reads
 * the clock (a system call here), 2026-11-20: one bouncing sprite took 50 %
 * of the pixel thread, a quarter of it in clock_gettime */
void dz_surf_put(int i, uint32_t *p, uint32_t v, unsigned cov)
{
	static int c_i = -1, c_rd;
	static unsigned c_job;
	static surf_t *c_s;
	static uint32_t *c_shadow;
	surf_t *s;

	if (i == c_i && job == c_job && rd.on == c_rd && c_s && c_s->shadow == c_shadow && c_shadow) {
		put(c_s, p, v, cov);
		return;
	}
	s = get(i);
	if (!s)
		return;
	c_i = i;
	c_job = job;
	c_rd = rd.on;
	c_s = s;
	c_shadow = s->shadow;
	put(s, p, v, cov);
}

/* mix() of a whole span: d + (((v - d) * a) >> 8) per colour byte, alpha
 * byte 0xFF (2026-11-02: ASCII into a slot with alpha took 229 ms per
 * frame with a dz_surf_put call per pixel) */
void dz_surf_put_span(int i, uint32_t *dst, const uint32_t *src, size_t n)
{
	surf_t *s = get(i);
	unsigned a;
	size_t k = 0;

	if (!s)
		return;
	if (s->blend != DZ_BLEND_NORMAL || s->alpha >= 256) {
		for (; k < n; k++)
			put(s, &dst[k], src[k], 256);
		return;
	}
	a = s->alpha;
	if (a == 0)
		return;
#if defined(__ARM_NEON)
	{
		int16x4_t av = vdup_n_s16((int16_t)a);
		uint32x4_t opaque = vdupq_n_u32(0xFF000000u);

		for (; k + 4 <= n; k += 4) {
			uint8x16_t d = vreinterpretq_u8_u32(vld1q_u32(dst + k));
			uint8x16_t v = vreinterpretq_u8_u32(vld1q_u32(src + k));
			int16x8_t el = vreinterpretq_s16_u16(vsubl_u8(vget_low_u8(v), vget_low_u8(d)));
			int16x8_t eh = vreinterpretq_s16_u16(vsubl_u8(vget_high_u8(v), vget_high_u8(d)));
			int16x8_t ml = vcombine_s16(vmovn_s32(vshrq_n_s32(vmull_s16(vget_low_s16(el), av), 8)),
						    vmovn_s32(vshrq_n_s32(vmull_s16(vget_high_s16(el), av), 8)));
			int16x8_t mh = vcombine_s16(vmovn_s32(vshrq_n_s32(vmull_s16(vget_low_s16(eh), av), 8)),
						    vmovn_s32(vshrq_n_s32(vmull_s16(vget_high_s16(eh), av), 8)));
			uint16x8_t rl = vaddq_u16(vreinterpretq_u16_s16(ml), vmovl_u8(vget_low_u8(d)));
			uint16x8_t rh = vaddq_u16(vreinterpretq_u16_s16(mh), vmovl_u8(vget_high_u8(d)));
			uint8x16_t r = vcombine_u8(vmovn_u16(rl), vmovn_u16(rh));

			vst1q_u32(dst + k, vorrq_u32(vreinterpretq_u32_u8(r), opaque));
		}
	}
#endif
	for (; k < n; k++)
		dst[k] = mix(dst[k], src[k], a);
}

void dz_surf_dirty(int i, int x0, int y0, int x1, int y1)
{
	surf_t *s = get(i);

	if (!s)
		return;
	x0 = x0 < 0 ? 0 : x0;
	y0 = y0 < 0 ? 0 : y0;
	x1 = x1 > s->w ? s->w : x1;
	y1 = y1 > s->h ? s->h : y1;
	if (x1 > x0 && y1 > y0)
		dirty(s, x0, y0, x1, y1);
}

void dz_surf_finish(int i)
{
	surf_t *s = get(i);

	if (s)
		finish(s, i);
}

uint32_t *dz_surf_swap(int i, uint32_t *buf)
{
	surf_t *s = get(i);
	uint32_t *old;

	if (!s || !buf || s->direct)	/* the slot itself: never swapped out */
		return NULL;
	old = s->shadow;
	s->shadow = buf;
	return old;
}

uint8_t *dz_surf_dev(int i, size_t *stride)
{
	surf_t *s = get(i);

	if (!s || !s->autoflush || dz_draw_present(i) < 0)
		return NULL;
	*stride = s->stride;
	return dz_slot(i, (size_t)(s->h - 1) * s->stride + (size_t)s->w * 4, NULL);
}

void dz_surf_clean(int i)
{
	surf_t *s = get(i);

	if (s)
		s->dx0 = s->dy0 = s->dx1 = s->dy1 = 0;
}

/* transforms (dz_xform.c): a direct surface gets a RAM buffer again (read
 * from the slot once), when RAM allows: the transform then writes each
 * row to the slot while it is in cache and swaps buffers, as before
 * (2026-11-20: from the slot itself, a full frame into a spare buffer
 * and one copy at the end, rotozoom 95 ms against 73). The idle trim
 * frees the buffer after 60 s and the surface is direct again. */
void dz_surf_ram(int i)
{
	surf_t *s = get(i);
	long kb, need;

	if (!s || !s->direct || rd.on)
		return;
	need = (long)((size_t)s->w * s->h * 4 / 1024);
	kb = mem_avail_kb();
	if (kb >= 0 && kb - need < SURF_RESERVE_KB + 16 * 1024)
		return;			/* stay direct: the transform copes */
	dz_draw_present(i);
	unshadow(s);
	s->evicted = 1;			/* get(): read the slot into the buffer */
	s->ramonly = 1;
}

/* the paint buffer is the slot (write-back, see direct_ptr) */
/* another writer takes slot i over (anim ring slots, slit targets, a dzlua
 * script): stop a movie there, put a direct surface's picture into DDR and
 * the slot back to write-combined (one memory type per slot) */
void dz_draw_takeover(int i)
{
	if (i < 0 || i >= DZ_SLOTS)
		return;
	dz_draw_movie_stop(i);
	if (surf[i].shadow && surf[i].direct) {
		dz_draw_present(i);
		unshadow(&surf[i]);
		surf[i].dx0 = surf[i].dy0 = surf[i].dx1 = surf[i].dy1 = 0;
		surf[i].evicted = 1;
	}
	dz_slot_cache(i, 0);
}

int dz_surf_direct(int i)
{
	surf_t *s = get(i);

	return s && s->direct;
}

int dz_surf_plain(int i)
{
	surf_t *s = get(i);

	return s && s->alpha >= 256 && s->blend == DZ_BLEND_NORMAL;
}

void dz_surf_fail(void)
{
	fails++;
}

/* ---- files ------------------------------------------------------------------ */
/* Only a plain file name: this runs on a network port. */
/* /movie/<s>/vf and /af (2026-11-01): a preset name or an ffmpeg filter
 * chain. Measured on the board (720p, decode alone 60 fps): swapuv, random,
 * shuffleframes ~59, hflip / chromashift / hue ~43, negate / lutyuv / noise
 * ~36, tblend ~20, lagfun ~10, tmix ~6 fps (the movie then plays slower). */
static const char *const vf_presets[][2] = {
	{ "lagfun",  "lagfun=decay=0.95" },	/* slow: use /movie/<s>/trails */
	{ "tmix",    "tmix=frames=3" },		/* slow: use /movie/<s>/ghost */
	{ "split",   "chromashift=cbh=12:crv=-12" },
	{ "invert",  "negate" },
	{ "hue",     "hue=h=90:s=2" },
	{ "swap",    "swapuv" },
	{ "mirror",  "hflip" },
	{ "shuffle", "random=frames=8" },
	{ "stutter", "framestep=3" },
	{ "pixel",   "scale=160:90:flags=neighbor" },
	{ "noise",   "noise=alls=40:allf=t" },
	{ "diff",    "tblend=all_mode=difference" },
	{ "edges",   "scale=320:180,edgedetect=mode=colormix" },
};
static const char *const af_presets[][2] = {
	{ "echo",    "aecho=0.8:0.8:250|500:0.5|0.3" },
	{ "chorus",  "chorus=0.6:0.9:50|60:0.4|0.32:0.25|0.4:2|1.3" },
	{ "flanger", "flanger=delay=5:depth=5:speed=0.4" },
	{ "phaser",  "aphaser=speed=0.4" },
	{ "tremolo", "tremolo=f=6:d=0.8" },
	{ "vibrato", "vibrato=f=6:d=0.5" },
	{ "crush",   "acrusher=bits=6:samples=8:mix=1" },
	{ "lowpass", "lowpass=f=600" },
	{ "highpass","highpass=f=1500" },
	{ "radio",   "highpass=f=400,lowpass=f=3000,acrusher=bits=10:mix=0.5" },
};

/* a preset name -> its chain; else the chain itself if it is safe: it goes
 * into a shell command and ffmpeg. Allowed: letters, digits = : . , _ + - *
 * / ( ) | (one linear chain: no [labels], ; or quotes) and no filter that
 * opens a file. NULL = refused. "" = no filter. */
static const char *filter_chain(const char *in, const char *const presets[][2], size_t np)
{
	static const char *const bad[] = { "movie", "sendcmd", "zmq", "subtitles", "ass",
					    "ladspa", "lv2", "frei0r", "file", "url" };

	if (!in || !*in)
		return "";
	for (size_t i = 0; i < np; i++)
		if (!strcmp(in, presets[i][0]))
			return presets[i][1];
	if (strlen(in) > 190)
		return NULL;
	for (const char *p = in; *p; p++)
		if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') ||
		      strchr("=:.,_+-*/()|", *p)))
			return NULL;
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
		if (strstr(in, bad[i]))
			return NULL;
	return in;
}

static int name_ok(const char *n)
{
	if (!n || !*n || *n == '.' || strlen(n) > 96 || strstr(n, ".."))
		return 0;
	for (const char *p = n; *p; p++)
		if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
		      (*p >= '0' && *p <= '9') || *p == '.' || *p == '_' ||
		      *p == '-'))
			return 0;
	return 1;
}

/* a w x h picture at its own size at the top left; a larger one made
 * smaller to fit the surface (aspect kept) */
static dz_rect own_size(const surf_t *s, int w, int h)
{
	dz_rect r = { 0, 0, w, h };

	if (w > s->w || h > s->h) {
		if ((long)w * s->h > (long)h * s->w) {
			r.w = s->w;
			r.h = (int)((long)h * s->w / w);
		} else {
			r.h = s->h;
			r.w = (int)((long)w * s->h / h);
		}
	}
	if (r.w < 1) r.w = 1;
	if (r.h < 1) r.h = 1;
	return r;
}

static dz_rect img_last;	/* where the last dz_draw_image put its picture */

int dz_draw_image(int i, const char *name, dz_rect r)
{
	surf_t *s = get(i);
	char cmd[512];
	uint32_t *line;
	FILE *fp;
	int rows = 0;
	/* no rectangle = the picture's own size (2026-11-04: the surface is the
	 * whole slot, so "fill the surface" would scale it up) */
	int own = !r.x && !r.y && !r.w && !r.h;

	if (!s || !name_ok(name) || (!own && !clip(s, &r)))
		return -1;
	dz_draw_movie_stop(i);
	s->iname[0] = 0;
	/* JPEG / PNG in process (dz_img, 2026-11-01: ~60 ms, ffmpeg 0.8-1.7 s);
	 * same result: the picture stretched to the rectangle */
	if (dz_img_available(dz_img_kind(name))) {
		char path[192], err[96];
		int w, h;
		uint32_t *pic, *fit;

		snprintf(path, sizeof(path), "%s/%s", DZ_IMG_DIR, name);
		pic = dz_img_load(path, own ? s->w : r.w, own ? s->h : r.h, &w, &h, err, sizeof(err));
		/* a smaller picture comes at its full size, a larger one scaled
		 * on decode to just cover the surface: the aspect is the same */
		if (pic && own)
			r = own_size(s, w, h);
		if (pic) {
			fit = pic;
			if (w != r.w || h != r.h) {
				fit = malloc((size_t)r.w * r.h * 4);
				if (fit)
					dz_img_resize(pic, w, h, fit, (size_t)r.w * 4, r.w, r.h);
			}
			if (fit) {
				for (int y = 0; y < r.h; y++) {
					uint32_t *row = s->shadow + (size_t)(r.y + y) * s->w + r.x;
					const uint32_t *src = fit + (size_t)y * r.w;

					for (int x = 0; x < r.w; x++)
						put(s, &row[x], src[x] | 0xFF000000u, 256);
				}
				if (fit != pic)
					free(fit);
				free(pic);
				dirty(s, r.x, r.y, r.x + r.w, r.y + r.h);
				finish(s, i);
				if (own)
					snprintf(s->iname, sizeof(s->iname), "%s", name);
				img_last = r;
				return 0;
			}
			free(pic);
		}
		fprintf(stderr, "dz_draw: %s: %s - trying ffmpeg\n", name, pic ? "out of memory" : err);
	}
	if (own) {
		int w = 0, h = 0;

		snprintf(cmd, sizeof(cmd), "ffprobe -v error -select_streams v:0 -show_entries "
			 "stream=width,height -of csv=p=0 '%s/%s'", DZ_IMG_DIR, name);
		fp = popen(cmd, "r");
		if (fp) {
			if (fscanf(fp, "%d,%d", &w, &h) != 2)
				w = h = 0;
			pclose(fp);
		}
		r = DZ_ALL;
		if (w > 0 && h > 0)
			r = own_size(s, w, h);
		else if (!clip(s, &r))
			return -1;
	}
	snprintf(cmd, sizeof(cmd),
		 "ffmpeg -nostdin -hide_banner -loglevel error -i '%s/%s' -frames:v 1 "
		 "-vf scale=%d:%d -pix_fmt bgra -f rawvideo pipe:1",
		 DZ_IMG_DIR, name, r.w, r.h);
	fp = popen(cmd, "r");
	if (!fp)
		return -1;
	line = malloc((size_t)r.w * 4);
	if (!line) {
		pclose(fp);
		return -1;
	}
	for (int y = 0; y < r.h; y++) {
		uint32_t *row = s->shadow + (size_t)(r.y + y) * s->w + r.x;

		if (fread(line, 4, (size_t)r.w, fp) != (size_t)r.w)
			break;
		for (int x = 0; x < r.w; x++)
			put(s, &row[x], line[x] | 0xFF000000u, 256);
		rows++;
	}
	free(line);
	pclose(fp);
	if (!rows)
		return -1;
	dirty(s, r.x, r.y, r.x + r.w, r.y + rows);
	finish(s, i);
	if (own)
		snprintf(s->iname, sizeof(s->iname), "%s", name);
	img_last = (dz_rect){ r.x, r.y, r.w, rows };
	return 0;
}

/* /img/<s>/file: the image at its own size now ("" = none) */
const char *dz_draw_img_name(int i)
{
	return i >= 0 && i < DZ_SLOTS ? surf[i].iname : "";
}

/* posix_spawn, not fork (2026-11-03): glibc spawns with vfork semantics
 * (CLONE_VM), so the time does not grow with the page tables of debazd. A
 * fork copied them: 9 ms with the 12 slots mapped, 19 ms with 40 MB of
 * shadow buffers, in the frame tick (33-37 ms ticks while react restarted
 * arecord every 4 s). posix_spawn also returns only after the exec (it
 * reports a failed exec), so the group exists when it returns: a stop right
 * after the start reaches it. Before 2026-11-01 a stop could come between
 * fork and the child's setsid: kill(-pid) found no group, waitpid(pid) then
 * waited for a movie that kept running and debazd hung. */
extern char **environ;

/*
 * debazd.service gives debazd OOMScoreAdjust=-800 (2026-11-19): the kernel
 * kills a movie, not the daemon, when RAM runs out. Children inherit it,
 * so the shell of every child sets its own value back to 0 first.
 */
static int own_oom_adj(void)
{
	static int v = 1;	/* 1 = not read yet */

	if (v == 1) {
		FILE *f = fopen("/proc/self/oom_score_adj", "r");

		v = 0;
		if (f) {
			if (fscanf(f, "%d", &v) != 1)
				v = 0;
			fclose(f);
		}
	}
	return v;
}

static pid_t spawn_sh(const char *cmd, int rt_prio, const char *out)
{
	posix_spawnattr_t at;
	posix_spawn_file_actions_t fa;
	static const char pre[] = "echo 0 > /proc/self/oom_score_adj 2>/dev/null; ";
	char *full = NULL;
	char *argv[] = { "sh", "-c", (char *)cmd, NULL };

	if (own_oom_adj() < 0 && (full = malloc(sizeof(pre) + strlen(cmd)))) {
		memcpy(full, pre, sizeof(pre) - 1);
		strcpy(full + sizeof(pre) - 1, cmd);
		argv[2] = full;
	}
	short fl = POSIX_SPAWN_SETSID;
	pid_t pid = 0;
	int rc;

	if (posix_spawnattr_init(&at)) {
		free(full);
		return 0;
	}
	if (posix_spawn_file_actions_init(&fa)) {
		posix_spawnattr_destroy(&at);
		free(full);
		return 0;
	}
	if (rt_prio > 0) {	/* inherited by ffmpeg */
		struct sched_param sp = { .sched_priority = rt_prio };

		fl |= POSIX_SPAWN_SETSCHEDULER;
		posix_spawnattr_setschedpolicy(&at, SCHED_FIFO);
		posix_spawnattr_setschedparam(&at, &sp);
	}
	posix_spawnattr_setflags(&at, fl);
	if (out) {		/* detached: nothing of debazd lives on in it */
		posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
		posix_spawn_file_actions_addopen(&fa, 1, out, O_WRONLY | O_CREAT | O_TRUNC, 0644);
		posix_spawn_file_actions_adddup2(&fa, 1, 2);
	}
	/* fds 3+ never: a movie that outlived debazd held the debazd.lock flock
	 * and the next debazd refused to start (2026-11-04). The commands open
	 * their FIFOs in the shell (0<>, 3<>). */
	posix_spawn_file_actions_addclosefrom_np(&fa, 3);
	rc = posix_spawn(&pid, "/bin/sh", &fa, &at, argv, environ);
	posix_spawn_file_actions_destroy(&fa);
	posix_spawnattr_destroy(&at);
	free(full);
	return rc == 0 ? pid : 0;
}

pid_t dz_spawn(const char *cmd, int rt_prio)
{
	return spawn_sh(cmd, rt_prio, NULL);
}

/* ( cmd ) in the background of a short sh (no zombie, debazd does not wait for
 * it), in its own session, fds 0-2 = /dev/null and out, all others closed
 * (the OSC socket and the debazd.lock flock must not live on in it) */
int dz_spawn_detached(const char *cmd, const char *out)
{
	char bg[1100];
	pid_t pid;

	/* ( ): "a && b; c &" would put only c in the background */
	if (snprintf(bg, sizeof(bg), "( %s ) &", cmd) >= (int)sizeof(bg))
		return -1;
	pid = spawn_sh(bg, 0, out ? out : "/dev/null");
	if (pid <= 0)
		return -1;
	waitpid(pid, NULL, 0);	/* the sh only: it exits after the "&" */
	return 0;
}

/* At most ~0.5 s, then SIGKILL (2026-11-03): an arecord without input
 * samples ends only when its ALSA read times out, 10 s later, and the wait
 * blocked debazd's main loop for those 10 s (/audio/react/source in a
 * recall: 10.2 s; a debazd stop: 10.3 s). */
void dz_kill_group(pid_t pid, int sig)
{
	int grp = 1;

	if (pid <= 0)
		return;
	if (kill(-pid, sig) < 0 && errno == ESRCH) {
		grp = 0;
		kill(pid, sig);
	}
	for (int k = 0; k < 50 && sig != SIGKILL; k++) {
		pid_t r = waitpid(pid, NULL, WNOHANG);

		if (r == pid || (r < 0 && errno == ECHILD))
			return;
		nanosleep(&(struct timespec){ 0, 10000000 }, NULL);
	}
	if (sig != SIGKILL)
		kill(grp ? -pid : pid, SIGKILL);
	waitpid(pid, NULL, 0);
}

int dz_draw_movie_running(int i)
{
	surf_t *s = (i >= 0 && i < DZ_SLOTS) ? &surf[i] : NULL;

	if (s && s->aplayer > 0 && waitpid(s->aplayer, NULL, WNOHANG) == s->aplayer)
		s->aplayer = 0;
	if (!s || s->player <= 0)
		return 0;
	if (waitpid(s->player, NULL, WNOHANG) == s->player) {
		s->player = 0;
		__atomic_store_n(&play_alive[i], 0, __ATOMIC_RELEASE);
		return 0;
	}
	return 1;
}

void (*dz_draw_claim_hook)(int slot);

int dz_draw_movie_stop(int i)
{
	surf_t *s = (i >= 0 && i < DZ_SLOTS) ? &surf[i] : NULL;

	if (rd.on && i == rd.slot)	/* a splat: the writer keeps running */
		return 0;
	if (s && dz_draw_claim_hook)	/* another writer of the slot stops too */
		dz_draw_claim_hook(i);

	if (s && s->aplayer > 0) {
		dz_kill_group(s->aplayer, SIGKILL);	/* at once: no ALSA buffer play-out */
		s->aplayer = 0;
	}
	/* the clean-up only when something ran: every draw op that takes the slot
	 * comes here, and the two unlink()s per call were 5 % of the pixel thread
	 * with 17 bouncing sprites (2026-11-20) */
	if (s && (s->player > 0 || s->cmdfd1[0] || s->cmdfd1[1] || s->cpu_n)) {
		s->paused = s->mosh = s->bloom = 0;
		s->corrupt = 0.0f;
		for (int k = 0; k < 2; k++)
			if (s->cmdfd1[k]) {
				char fp[64];

				close(s->cmdfd1[k] - 1);
				s->cmdfd1[k] = 0;
				snprintf(fp, sizeof(fp), k ? DZ_FFA_CTL : DZ_FFV_CTL, i);
				unlink(fp);
			}
		for (int k = 0; k < 2; k++) {	/* stats files of the old pipeline */
			char fp[64];

			snprintf(fp, sizeof(fp), k ? DZ_FBFEED_STAT : DZ_MOSH_STAT, i);
			unlink(fp);
		}
		s->cpu_n = 0;
		s->cpu_t = 0;
	}
	if (!s || s->player <= 0)
		return 0;
	dz_kill_group(s->player, SIGTERM);
	s->player = 0;
	__atomic_store_n(&play_alive[i], 0, __ATOMIC_RELEASE);
	return 1;
}

int dz_draw_movie_play(int i, const char *name)
{
	return dz_draw_movie_play_fps(i, name, 0.0f);
}

int dz_draw_movie_play_fps(int i, const char *name, float fps)
{
	return dz_draw_movie_play_av(i, name, fps, 0);
}

/* the movie's audio track to ALSA card DEBAZ (2026-10-28): bit 0 = HDMI 0
 * (PCM 0), bit 1 = HDMI 1 (PCM 1), bit 2 = I2S (PCM 3). Several bits = the
 * same audio on several PCMs; the route controls choose what each output
 * plays (a swap = route changes only).
 * The audio is a SECOND ffmpeg (same file, -re, same start, same loop) at
 * SCHED_FIFO 20: in one ffmpeg the audio waited for every video frame, and
 * with two movies + uploads (8 fps) it broke up (PCM in XRUN, 2026-10-28).
 * Now the sound stays smooth; on an overloaded CPU the picture falls behind
 * instead. A file without audio: the shell checks for an audio stream
 * (ffprobe) and exits, so this call does not wait. */
/*
 * The surface of a movie slot WITHOUT a shadow (2026-11-19): fbfeed writes
 * the slot itself, only the line pitch matters. Before, every movie slot
 * allocated an 8.1 MB shadow it never used. A later draw adopts the slot
 * (the movie frame).
 */
static surf_t *movie_surf(int i)
{
	surf_t *s;
	int w, h;
	size_t st;

	if (i < 0 || i >= DZ_SLOTS)
		return NULL;
	s = &surf[i];
	canvas_size(i, &w, &h, &st);
	if (s->shadow && (s->w != w || s->h != h || s->stride != st))
		surf_release(i);
	if (s->shadow && s->direct) {	/* fbfeed maps it next (write-combined): */
		dz_draw_present(i);	/* back to WC first, else its mmap is refused */
		unshadow(s);
		s->evicted = 1;
	}
	if (!s->shadow) {
		if (!s->evicted) {
			s->alpha = 256;
			s->blend = DZ_BLEND_NORMAL;
			s->autoflush = 1;
		}
		s->w = w;
		s->h = h;
		s->stride = st;
		s->evicted = 1;
	}
	s->used = mono_s();
	return s;
}

/* a movie chain (ffmpeg copy + decoder + audio, dzmosh, fbfeed) takes ~20-25
 * MB: free paint buffers for it, refuse when RAM stays short */
#define MOVIE_WANT_KB	(40 * 1024)
#define MOVIE_MIN_KB	(24 * 1024)
/* a movie's processes take ~11 MB (12.7 with audio; measured on .236
 * 2026-11-22) within 1-3 s of the start. 12 movies started at once all saw
 * the same free memory, passed the guard and the OOM killer ran for a
 * minute (the board did not answer ssh). A movie started in the last
 * MOVIE_CLAIM_S counts as MOVIE_COST_KB already used. */
#define MOVIE_COST_KB	(12 * 1024)
#define MOVIE_CLAIM_S	3.0
static double movie_t0[DZ_SLOTS];

int dz_draw_movie_play_av(int i, const char *name, float fps, int audio)
{
	surf_t *s = movie_surf(i);
	char cmd[3200], path[256], dst[96], cap[32] = "", aud[1200] = "", vf[210] = "";
	char mname[100], fxo[80], geo[128];
	static const int pcm_of[3] = { 0, 1, 3 };
	pid_t pid;

	if (!s || !name_ok(name))
		return -1;
	{
		long kb = mem_avail_kb(), pend = 0;
		double now = mono_s();

		for (int k = 0; k < DZ_SLOTS; k++)
			if (k != i && movie_t0[k] > 0.0 && now - movie_t0[k] < MOVIE_CLAIM_S)
				pend += MOVIE_COST_KB;
		if (kb >= 0 && kb - pend < MOVIE_WANT_KB)
			kb = dz_draw_trim(MOVIE_WANT_KB + pend, -1, 1.0, 0);
		if (kb >= 0)
			kb -= pend;
		if (kb >= 0 && kb < MOVIE_MIN_KB) {
			fprintf(stderr, "dz_draw: movie on slot %d refused: %ld kB free\n", i, kb);
			surf_err = "no RAM for a movie: /surface/<s>/free paint buffers or stop a movie";
			return -1;
		}
	}
	movie_t0[i] = mono_s();
	snprintf(mname, sizeof(mname), "%s", name);	/* name may be s->mname */
	dz_draw_movie_stop(i);
	s->iname[0] = 0;
	snprintf(s->mname, sizeof(s->mname), "%s", mname);
	s->mfps = fps;
	s->maudio = audio;
	name = s->mname;
	if (s->vf[0])
		snprintf(vf, sizeof(vf), "%s,", s->vf);
	/* ffmpeg runtime commands (/movie/<s>/vf/<filter>/<option>): a FIFO as
	 * the decoder's and the audio ffmpeg's stdin; kept open read-write here
	 * and by the shell (0<>), so it never blocks or reads EOF */
	for (int k = 0; k < 2; k++) {
		char fp[64];

		snprintf(fp, sizeof(fp), k ? DZ_FFA_CTL : DZ_FFV_CTL, i);
		unlink(fp);
		if (mkfifo(fp, 0600) == 0) {
			int fd = open(fp, O_RDWR | O_NONBLOCK);

			s->cmdfd1[k] = fd >= 0 ? fd + 1 : 0;
		}
		s->cqn[k] = 0;
	}
	/* fbfeed: the frame effects and their FIFO (live /trails, /ghost) */
	snprintf(fxo, sizeof(fxo), " -L " DZ_FBFEED_CTL "%s%s", i,
		 s->trails > 0 ? " -T " : s->ghost > 0 ? " -G " : "", "");
	if (s->trails > 0 || s->ghost > 0)
		snprintf(fxo + strlen(fxo), sizeof(fxo) - strlen(fxo), "%.3f",
			 s->trails > 0 ? s->trails : s->ghost);
	snprintf(path, sizeof(path), "%s/%s", DZ_MOVIE_DIR, name);
	if (access(path, R_OK) != 0) {
		fprintf(stderr, "dz_draw: no such movie %s\n", path);
		return -1;
	}
	if (!dz_reserved(DZ_SLOT_ADDR(i), DZ_SLOT_PITCH)) {
		fprintf(stderr, "dz_draw: slot %d is outside reserved memory - refused\n", i);
		return -1;
	}
	if (dz_map_simulating())
		return 0;
	/*
	 * ffmpeg decodes to yuv420p and fbfeed -y converts with NEON: ffmpeg's
	 * own yuv420p -> bgra path is slow on ARM (measured 2026-10-24, two 720p
	 * movies at once: 7 fps each with bgra, 12.5 fps each with this).
	 * slot 0 lies inside /dev/fb0: use its write-combined mapping.
	 */
	if (dz_slot_cached()[0])	/* dzmem: fbfeed maps the slot write-combined */
		snprintf(dst, sizeof(dst), "-d /dev/dzmem -o $((%u + o))", (unsigned)(i * DZ_SLOT_PITCH));
	else if (i == DZ_SLOT_FB0)
		snprintf(dst, sizeof(dst), "-d /dev/fb0 -o $o");
	else
		snprintf(dst, sizeof(dst), "-a $((%u + o))", (unsigned)DZ_SLOT_ADDR(i));
	/*
	 * The movie's own size (2026-11-04): never scaled to the video mode
	 * (measured on the board, 720p movie, decode alone 46 fps: + scale to
	 * 640x480 34 fps, to 1024x768 27, to 1080p 16). Its top left sits at
	 * /movie/<s>/pos in the slot and a display shows a window of the slot
	 * (/disp/<d>/crop). Not clamped: a movie taller than the slot or placed
	 * near its edge runs on into the next slot (on purpose: the user wants
	 * it); fbfeed refuses rows wider than the line (1920) and anything
	 * outside reserved memory. Odd sizes are rounded down to even: fbfeed
	 * reads w/2 chroma columns, ffmpeg's yuv420p has ceil(w/2), and the
	 * frames would drift. The final scale stays in the chain: a no-op at
	 * the same size, and it undoes a preset's own scale (pixel, edges).
	 */
	snprintf(geo, sizeof(geo), "w=$((${2:-1280} & ~1)); h=$((${3:-720} & ~1)); o=%u; L='%s'; ",
		 (unsigned)((size_t)s->my * s->stride + (size_t)s->mx * DZ_BPP),
		 s->once ? "" : "-stream_loop -1");
	/* frame-rate cap before the scaler: a dropped frame costs no scaling,
	 * pipe copy or conversion (DDR traffic at 1080p60, CLAUDE.md) */
	if (fps > 0.0f && fps <= 120.0f)
		snprintf(cap, sizeof(cap), "fps=%.3f,", fps);
	/*
	 * Where the sound goes (2026-11-22): while dzaudio runs it owns the
	 * DEBAZ PCMs, so the audio goes into its stream input for this slot
	 * (FIFO /tmp/dzin.<slot>, lib/dz_ain.h) and /mix/stream routes it to the
	 * chosen outputs; the mixer adds it to the synth. Without dzaudio: the
	 * PCMs straight, as before, and a busy PCM is now logged (the audio
	 * ffmpeg's errors go to /dev/null: a busy PCM played nothing, silently).
	 */
	unsigned devmask = 0;
	int ain;

	for (int k = 0; k < 3; k++)
		if (audio & (1 << k))
			devmask |= 1u << pcm_of[k];
	ain = devmask && dz_ain_ready(i);
	if (ain)
		snprintf(aud, sizeof(aud), " -map 0:a:0%s%s%s -ac 2 -ar 48000 -f s16le pipe:4",
			 s->af[0] ? " -af '" : "", s->af, s->af[0] ? "'" : "");
	else
		for (int k = 0; k < 3; k++)
			if (audio & (1 << k)) {
				char who[48];

				if (dz_pcm_owner(pcm_of[k], who, sizeof(who)))
					fprintf(stderr, "dz_draw: slot %d movie audio: hw:DEBAZ,%d is busy (pid %s), "
						"no sound there\n", i, pcm_of[k], who);
				snprintf(aud + strlen(aud), sizeof(aud) - strlen(aud),
					 " -map 0:a:0%s%s%s -ac 2 -ar 48000 -f alsa hw:DEBAZ,%d",
					 s->af[0] ? " -af '" : "", s->af, s->af[0] ? "'" : "", pcm_of[k]);
			}
	if (aud[0]) {
		char acmd[1800], tap[64] = "", ainf[40] = "";
		struct stat st;

		/* the tap for the audio analysis (2026-11-04): one more output with
		 * the same filter, raw into a FIFO that debazd (react.c) reads every
		 * frame. The FIFO stays (react keeps it open); the shell opens it
		 * read-write (3<>), so the open never blocks. Never a plain file:
		 * ffmpeg would fill /tmp. */
		snprintf(tap, sizeof(tap), DZ_MAUDIO, i);
		if (lstat(tap, &st) == 0 && !S_ISFIFO(st.st_mode))
			unlink(tap);
		if (mkfifo(tap, 0600) == 0 || errno == EEXIST)
			snprintf(aud + strlen(aud), sizeof(aud) - strlen(aud),
				 " -map 0:a:0%s%s%s -ac 2 -ar 48000 -f s16le pipe:3",
				 s->af[0] ? " -af '" : "", s->af, s->af[0] ? "'" : "");
		else
			tap[0] = 0;
		if (ain)	/* read-write open: never blocks (dzaudio reads it) */
			snprintf(ainf, sizeof(ainf), " 4<>" DZA_FIFO, i);
		snprintf(acmd, sizeof(acmd),
			 "ffprobe -v error -select_streams a:0 -show_entries stream=index "
			 "-of csv=p=0 '%s' | grep -q . || exit 0; "
			 "exec ffmpeg -hide_banner -loglevel error %s-re "
			 "-i '%s'%s 0<>" DZ_FFA_CTL "%s%s%s 2>/dev/null", path,
			 s->once ? "" : "-stream_loop -1 ", path, aud, i,
			 tap[0] ? " 3<>" : "", tap, ainf);
		pid = dz_spawn(acmd, 20);
		s->aplayer = pid > 0 ? pid : 0;
		if (ain && pid > 0) {
			dz_ain_route(i, devmask);
			fprintf(stderr, "dz_draw: slot %d movie audio -> dzaudio stream %d (devices 0x%x)\n",
				i, i, devmask);
		}
	}
	/*
	 * MPEG-4 Part 2 (what mkmedia makes) goes through dzmosh (2026-10-30):
	 * ffmpeg copies the video stream out as raw m4v, dzmosh sets the pace
	 * (the file's frame rate, so no -re) and takes /movie/<s>/mosh, bloom,
	 * corrupt and pause on its FIFO, a second ffmpeg decodes. Timestamps =
	 * arrival time (repeated frames have the same time code); -vsync
	 * passthrough: no frame drop or repeat by the raw output. The decoder
	 * logs only fatal errors: corrupt makes an error line per frame.
	 * Other codecs: one ffmpeg with -re, as before (no mosh, no pause).
	 */
	snprintf(cmd, sizeof(cmd),
		 "set -- $(ffprobe -v error -select_streams v:0 -show_entries "
		 "stream=codec_name,width,height,r_frame_rate,avg_frame_rate -of csv=p=0 '%s' "
		 "| tr , ' '); r=$4; [ \"$r\" = 0/0 ] && r=$5; %s"
		 "if [ \"$1\" = mpeg4 ] && [ -x %s ]; then "
		 "ffmpeg -nostdin -hide_banner -loglevel error $L -i '%s' "
		 "-map 0:v:0 -c:v copy -bsf:v dump_extra -f m4v pipe:1 "
		 "| %s -r \"$r\" -c " DZ_MOSH_CTL " -S " DZ_MOSH_STAT " "
		 "| ffmpeg -hide_banner -loglevel fatal -use_wallclock_as_timestamps 1 "
		 "-f m4v -i /dev/fd/3 -vsync passthrough "
		 "-vf '%s%sscale='$w:$h':flags=fast_bilinear' -pix_fmt yuv420p -f rawvideo pipe:1 "
		 "3<&0 0<>" DZ_FFV_CTL " 2>/dev/null "
		 "| %s -y %s -w $w -h $h -s %u -S " DZ_FBFEED_STAT "%s%s; "
		 "else "
		 "ffmpeg -hide_banner -loglevel error $L -re "
		 "-i '%s' -map 0:v:0 -vf '%s%sscale='$w:$h':flags=fast_bilinear' -pix_fmt yuv420p "
		 "-f rawvideo pipe:1 0<>" DZ_FFV_CTL " 2>/dev/null "
		 "| %s -y %s -w $w -h $h -s %u -S " DZ_FBFEED_STAT "%s%s; fi",
		 path, geo, DZ_DZMOSH, path, DZ_DZMOSH, i, i,
		 cap, vf, i, DZ_FBFEED, dst, (unsigned)s->stride, i,
		 movie_verbose ? " -v" : "", fxo,
		 path, cap, vf, i, DZ_FBFEED, dst, (unsigned)s->stride, i,
		 movie_verbose ? " -v" : "", fxo);
	pid = dz_spawn(cmd, 0);
	if (!pid)
		return -1;
	s->player = pid;
	__atomic_store_n(&play_alive[i], 1, __ATOMIC_RELEASE);	/* before the new start count */
	__atomic_add_fetch(&play_gen[i], 1, __ATOMIC_RELEASE);
	return 0;
}

/* /movie/<s>/loop 0|1 (2026-11-04): 0 = play once and end (a cue can
 * follow the end); a playing movie restarts when it changes */
int dz_draw_movie_loop(int i, int loop)
{
	surf_t *s;

	if (i < 0 || i >= DZ_SLOTS)
		return -1;
	s = &surf[i];
	if (s->once == !loop)
		return 0;			/* cue recalls: no restart */
	s->once = !loop;
	if (dz_draw_movie_running(i) && s->mname[0])
		return dz_draw_movie_play_av(i, s->mname, s->mfps, s->maudio);
	return 0;
}

int dz_draw_movie_loop_get(int i)
{
	return i >= 0 && i < DZ_SLOTS ? !surf[i].once : 1;
}

unsigned dz_draw_movie_gen(int i)
{
	return i >= 0 && i < DZ_SLOTS ? __atomic_load_n(&play_gen[i], __ATOMIC_ACQUIRE) : 0;
}

int dz_draw_movie_alive(int i)
{
	return i >= 0 && i < DZ_SLOTS ? __atomic_load_n(&play_alive[i], __ATOMIC_ACQUIRE) : 0;
}

/* /movie/<s>/pos x y: where the movie's top left sits in the slot (x even;
 * not moved in: a movie may run on into the next slot); a playing movie
 * restarts */
int dz_draw_movie_pos(int i, int x, int y)
{
	surf_t *s;

	if (i < 0 || i >= DZ_SLOTS)
		return -1;
	s = &surf[i];
	x = x < 0 ? 0 : x > 1918 ? 1918 : x & ~1;
	y = y < 0 ? 0 : y > 1079 ? 1079 : y;
	if (s->mx == x && s->my == y)
		return 0;			/* cue recalls: no restart */
	s->mx = x;
	s->my = y;
	if (dz_draw_movie_running(i) && s->mname[0])
		return dz_draw_movie_play_av(i, s->mname, s->mfps, s->maudio);
	return 0;
}

int dz_draw_movie_pos_get(int i, int *x, int *y)
{
	if (i < 0 || i >= DZ_SLOTS)
		return -1;
	*x = surf[i].mx;
	*y = surf[i].my;
	return 0;
}

/* One command line to the movie's dzmosh (its FIFO): 0, or -1 when the slot
 * plays no movie through dzmosh (not MPEG-4, not started yet, stopped). */
int dz_draw_movie_ctl(int i, const char *line)
{
	char path[64];
	int fd, rc;

	if (i < 0 || i >= DZ_SLOTS || !dz_draw_movie_running(i))
		return -1;
	snprintf(path, sizeof(path), DZ_MOSH_CTL, i);
	fd = open(path, O_WRONLY | O_NONBLOCK);	/* ENXIO: no reader */
	if (fd < 0)
		return -1;
	rc = write(fd, line, strlen(line)) == (ssize_t)strlen(line) ? 0 : -1;
	close(fd);
	return rc;
}

/* options ffmpeg 4.4 can change while it runs ("T" in ffmpeg -h filter=x,
 * measured on the board 2026-11-01), for the filters debazd offers */
static int live_opt(const char *filter, const char *opt)
{
	static const char *const tab[] = {
		"hue h", "hue s", "hue b", "hue H", "chromashift cbh", "chromashift cbv",
		"chromashift crh", "chromashift crv", "chromashift edge", "lagfun decay",
		"tblend all_mode", "tblend all_opacity", "lowpass f", "lowpass w", "lowpass mix",
		"highpass f", "highpass w", "highpass mix", "acrusher bits", "acrusher samples",
		"acrusher mix", "acrusher level_in", "acrusher level_out", "volume volume",
		"atempo tempo", "rgbashift rh", "rgbashift rv", "rgbashift gh", "rgbashift gv",
		"rgbashift bh", "rgbashift bv" };
	char k[80];

	snprintf(k, sizeof(k), "%s %s", filter, opt);
	for (size_t i = 0; i < sizeof(tab) / sizeof(tab[0]); i++)
		if (!strcmp(tab[i], k))
			return 1;
	return 0;
}

/* old -> new without a restart: the same filters in the same order and only
 * live options differ. Sends them (dz_draw_movie_live) and returns 1; 0 =
 * a restart is needed. (A cue go from hue h=0 to h=120 restarted the movie
 * from the start, 2026-11-01.) */
static int chain_live_switch(int i, int audio, const char *old, const char *new_)
{
	char a[256], b[256], *sa, *sb, *pa = a, *pb = b;
	int n = 0;
	struct { char f[32], o[32], v[32]; } ch[16];

	if (!old[0] || !new_[0])
		return 0;
	snprintf(a, sizeof(a), "%s", old);
	snprintf(b, sizeof(b), "%s", new_);
	for (;;) {
		char *ea = strchr(pa, ','), *eb = strchr(pb, ',');

		if (ea) *ea = 0;
		if (eb) *eb = 0;
		/* one segment: name[=k=v:k=v] - same name, then compare the options */
		sa = strchr(pa, '=');
		sb = strchr(pb, '=');
		size_t la = sa ? (size_t)(sa - pa) : strlen(pa), lb = sb ? (size_t)(sb - pb) : strlen(pb);
		if (la != lb || strncmp(pa, pb, la) || la >= 32)
			return 0;
		if (strcmp(pa, pb)) {			/* options differ: each must be k=v and live */
			char *ta = sa ? sa + 1 : (char *)"", *tb = sb ? sb + 1 : (char *)"";
			char fa[256], fb[256], *x, *y, *ra, *rb;

			snprintf(fa, sizeof(fa), "%s", ta);
			snprintf(fb, sizeof(fb), "%s", tb);
			/* the new options: each one that is not in the old list unchanged must be live */
			for (y = strtok_r(fb, ":", &rb); y; y = strtok_r(NULL, ":", &rb)) {
				char *eq = strchr(y, '=');
				int same = 0;

				if (!eq)
					return 0;		/* a positional option: no name */
				snprintf(fa, sizeof(fa), "%s", ta);
				for (x = strtok_r(fa, ":", &ra); x; x = strtok_r(NULL, ":", &ra))
					same |= !strcmp(x, y);
				if (same)
					continue;
				char fname[32];

				*eq = 0;
				snprintf(fname, sizeof(fname), "%.*s", (int)la, pa);
				if (!live_opt(fname, y) || n >= 16)
					return 0;
				snprintf(ch[n].f, sizeof(ch[n].f), "%.*s", (int)la, pa);
				snprintf(ch[n].o, sizeof(ch[n].o), "%s", y);
				snprintf(ch[n].v, sizeof(ch[n].v), "%s", eq + 1);
				n++;
			}
			/* an option the new list drops: not handled live */
			snprintf(fa, sizeof(fa), "%s", ta);
			for (x = strtok_r(fa, ":", &ra); x; x = strtok_r(NULL, ":", &ra)) {
				char *eq = strchr(x, '=');
				char key[40];

				if (!eq)
					return 0;
				snprintf(key, sizeof(key), ":%.*s=", (int)(eq - x), x);
				char nb[260];
				snprintf(nb, sizeof(nb), ":%s", tb);
				if (!strstr(nb, key))
					return 0;
			}
		}
		if (!ea && !eb)
			break;
		if (!ea || !eb)
			return 0;			/* a different number of filters */
		pa = ea + 1;
		pb = eb + 1;
	}
	for (int k = 0; k < n; k++)
		if (dz_draw_movie_live(i, audio, ch[k].f, ch[k].o, ch[k].v) < 0)
			return 0;
	return 1;
}

/* /movie/<s>/vf, /af: set the chain (preset or filters; "" = none); a
 * playing movie starts again with it, unless only live options changed
 * (then they are sent live). -1 = refused (unsafe or unknown). */
int dz_draw_movie_filter(int i, int audio, const char *in)
{
	surf_t *s = (i >= 0 && i < DZ_SLOTS) ? &surf[i] : NULL;
	const char *c = audio ? filter_chain(in, af_presets, sizeof(af_presets) / sizeof(af_presets[0]))
			      : filter_chain(in, vf_presets, sizeof(vf_presets) / sizeof(vf_presets[0]));

	if (!s)
		return -1;
	if (!audio && (!strcmp(in, "trails") || !strcmp(in, "ghost")))	/* the cheap ones */
		return dz_draw_movie_memfx(i, in[0] == 'g', in[0] == 'g' ? 0.6f : 0.9f);
	if (!c)
		return -1;
	if (!strcmp(audio ? s->af : s->vf, c))
		return 0;			/* the same chain: no restart (cue recalls) */
	if (dz_draw_movie_running(i) && chain_live_switch(i, audio, audio ? s->af : s->vf, c)) {
		snprintf(audio ? s->af : s->vf, sizeof(s->vf), "%s", c);
		return 0;			/* only live options: sent, no restart */
	}
	snprintf(audio ? s->af : s->vf, sizeof(s->vf), "%s", c);
	if (dz_draw_movie_running(i) && s->mname[0])
		return dz_draw_movie_play_av(i, s->mname, s->mfps, s->maudio);
	return 0;
}

/* the movie of slot i as last started: name, fps cap, audio mask; returns
 * 1 while it plays (the state model) */
int dz_draw_movie_info(int i, char *name, size_t cap, float *fps, int *audio)
{
	surf_t *s = (i >= 0 && i < DZ_SLOTS) ? &surf[i] : NULL;

	snprintf(name, cap, "%s", s ? s->mname : "");
	*fps = s ? s->mfps : 0.0f;
	*audio = s ? s->maudio : 0;
	return s ? dz_draw_movie_running(i) : 0;
}

const char *dz_draw_movie_vf(int i)
{
	return i >= 0 && i < DZ_SLOTS ? surf[i].vf : "";
}

const char *dz_draw_movie_af(int i)
{
	return i >= 0 && i < DZ_SLOTS ? surf[i].af : "";
}

/* a name of a filter or option: [a-z0-9_], 1..31 */
static int word_ok(const char *w, int value)
{
	size_t n = strlen(w);

	if (n < 1 || n > 31)
		return 0;
	for (const char *p = w; *p; p++)
		if (!((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '_' ||
		      (value && ((*p >= 'A' && *p <= 'Z') || strchr(".+-", *p)))))
			return 0;
	return 1;
}

/* opt=val inside the segment of filter in chain (so a restart keeps a live
 * change): replaced, or appended as :opt=val; nothing if the filter is not in it */
static void chain_set(char *chain, size_t cap, const char *filter, const char *opt, const char *val)
{
	char out[256] = "", seg[256];
	const char *p = chain;
	size_t fl = strlen(filter), ol = strlen(opt);

	while (*p) {
		const char *e = strchr(p, ',');
		size_t n = e ? (size_t)(e - p) : strlen(p);

		snprintf(seg, sizeof(seg), "%.*s", (int)n, p);
		if (!strncmp(seg, filter, fl) && (seg[fl] == '=' || seg[fl] == 0)) {
			char *q = seg[fl] == '=' ? seg + fl + 1 : NULL, *hit = NULL;

			for (char *t = q; t && *t;) {	/* key=value items split by ':' */
				if (!strncmp(t, opt, ol) && t[ol] == '=') {
					hit = t;
					break;
				}
				t = strchr(t, ':');
				t = t ? t + 1 : NULL;
			}
			if (hit) {
				char *end = strchr(hit, ':'), rest[256];

				snprintf(rest, sizeof(rest), "%s", end ? end : "");
				snprintf(hit, sizeof(seg) - (size_t)(hit - seg), "%s=%s%s", opt, val, rest);
			} else {
				size_t l = strlen(seg);
				snprintf(seg + l, sizeof(seg) - l, "%s%s=%s", q ? ":" : "=", opt, val);
			}
		}
		snprintf(out + strlen(out), sizeof(out) - strlen(out), "%s%s", out[0] ? "," : "", seg);
		p += n + (e ? 1 : 0);
	}
	if (strlen(out) < cap)
		snprintf(chain, cap, "%s", out);
}

/* /movie/<s>/vf/<filter>/<option> v, /af/...: change a running filter (only
 * options ffmpeg marks as runtime, "T" in ffmpeg -h filter=x; else ffmpeg
 * answers an error, which goes to /dev/null). Queued: ffmpeg reads its stdin
 * every 100 ms, so dz_draw_movie_tick sends one command per 110 ms and keeps
 * only the latest value per option. -1 = refused. */
int dz_draw_movie_live(int i, int audio, const char *filter, const char *opt, const char *val)
{
	surf_t *s = (i >= 0 && i < DZ_SLOTS) ? &surf[i] : NULL;
	char key[64];
	int k = audio ? 1 : 0;

	if (!s || !word_ok(filter, 0) || !word_ok(opt, 0) || !word_ok(val, 1))
		return -1;
	chain_set(audio ? s->af : s->vf, sizeof(s->vf), filter, opt, val);
	snprintf(key, sizeof(key), "%s %s", filter, opt);
	for (int j = 0; j < s->cqn[k]; j++)
		if (!strcmp(s->cq[k][j].key, key)) {
			snprintf(s->cq[k][j].val, sizeof(s->cq[k][j].val), "%s", val);
			return 0;
		}
	if (s->cqn[k] >= 16)
		return -1;
	snprintf(s->cq[k][s->cqn[k]].key, sizeof(key), "%s", key);
	snprintf(s->cq[k][s->cqn[k]].val, sizeof(s->cq[k][0].val), "%s", val);
	s->cqn[k]++;
	return 0;
}

void dz_draw_movie_tick(void)
{
	struct timespec ts;
	double now;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	now = ts.tv_sec + ts.tv_nsec / 1e9;
	for (int i = 0; i < DZ_SLOTS; i++)
		for (int k = 0; k < 2; k++) {
			surf_t *s = &surf[i];
			char line[128];

			if (!s->cqn[k] || now - s->cq_t[k] < 0.11)
				continue;
			if (s->cmdfd1[k] && s->player > 0) {
				const char *key = s->cq[k][0].key, *sp = strchr(key, ' ');

				/* ffmpeg's interactive command: c<filter> <time -1 = now> <opt> <val> */
				snprintf(line, sizeof(line), "c%.*s -1 %s %s\n", (int)(sp - key), key,
					 sp + 1, s->cq[k][0].val);
				ssize_t w = write(s->cmdfd1[k] - 1, line, strlen(line));
				(void)w;
			}
			memmove(&s->cq[k][0], &s->cq[k][1], sizeof(s->cq[k][0]) * (size_t)--s->cqn[k]);
			s->cq_t[k] = now;
		}
}

/* /movie/<s>/trails d, /ghost k (fbfeed): kept per slot (a restart keeps
 * them), sent live to the playing movie's fbfeed. One of the two at a time:
 * setting one above 0 turns the other off. */
int dz_draw_movie_memfx(int i, int ghost, float v)
{
	surf_t *s = (i >= 0 && i < DZ_SLOTS) ? &surf[i] : NULL;
	char path[64], line[32];
	int fd;

	if (!s)
		return -1;
	v = v < 0 ? 0 : v > 1 ? 1 : v;
	if (ghost) {
		s->ghost = v;
		if (v > 0)
			s->trails = 0;
	} else {
		s->trails = v;
		if (v > 0)
			s->ghost = 0;
	}
	if (!dz_draw_movie_running(i))
		return 0;
	snprintf(path, sizeof(path), DZ_FBFEED_CTL, i);
	fd = open(path, O_WRONLY | O_NONBLOCK);
	if (fd < 0)
		return 0;		/* not yet started: the start options carry it */
	if (s->trails > 0)
		snprintf(line, sizeof(line), "trails %.4f\n", s->trails);
	else if (s->ghost > 0)
		snprintf(line, sizeof(line), "ghost %.4f\n", s->ghost);
	else
		snprintf(line, sizeof(line), "off\n");
	ssize_t w = write(fd, line, strlen(line));	/* full FIFO: the next one gets through */

	(void)w;
	close(fd);
	return 0;
}

void dz_draw_movie_memfx_get(int i, float *trails, float *ghost)
{
	*trails = i >= 0 && i < DZ_SLOTS ? surf[i].trails : 0;
	*ghost = i >= 0 && i < DZ_SLOTS ? surf[i].ghost : 0;
}

/* ---- /movie/<s>/stats (2026-11-02) ---- */

/* a stats file line of fbfeed / dzmosh; "" when missing or older than 2.5 s
 * (the program waits: no input) */
static int stat_line(const char *fmt, int i, char *buf, size_t n)
{
	char fp[64];
	struct stat sb;
	struct timespec now;
	FILE *f;

	snprintf(fp, sizeof(fp), fmt, i);
	buf[0] = 0;
	if (stat(fp, &sb) < 0)
		return 0;
	clock_gettime(CLOCK_REALTIME, &now);
	if (now.tv_sec - sb.st_mtim.tv_sec > 2)
		return 0;
	if (!(f = fopen(fp, "r")))
		return 0;
	if (!fgets(buf, (int)n, f))
		buf[0] = 0;
	fclose(f);
	return buf[0] != 0;
}

/* CPU of the movie's process groups (video pipeline + audio ffmpeg): ticks
 * since the last call per process, summed per program name */
static void movie_cpu(surf_t *s, dz_movie_stats *st)
{
	struct { char name[16]; unsigned long d; } by[8];
	int nby = 0, n = 0;
	unsigned long total = 0;
	__typeof__(s->cpu_prev[0]) cur[16];
	struct timespec ts;
	double t, dt;
	DIR *dp = opendir("/proc");
	struct dirent *e;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	t = ts.tv_sec + ts.tv_nsec / 1e9;
	dt = s->cpu_t > 0 ? t - s->cpu_t : 0;
	st->cpu = -1;
	st->procs[0] = 0;
	if (!dp)
		return;
	while ((e = readdir(dp)) && n < 16) {
		char fp[64], line[512], name[16], *rp;
		long pgrp;
		unsigned long ut, stt, d = 0;
		FILE *f;
		pid_t pid = (pid_t)atoi(e->d_name);

		if (pid <= 0)
			continue;
		snprintf(fp, sizeof(fp), "/proc/%d/stat", (int)pid);
		if (!(f = fopen(fp, "r")))
			continue;
		rp = fgets(line, sizeof(line), f) ? strrchr(line, ')') : NULL;
		fclose(f);
		/* after "pid (comm)": state ppid pgrp session tty tpgid flags
		 * minflt cminflt majflt cmajflt utime stime */
		if (!rp || sscanf(rp + 2, "%*c %*d %ld %*d %*d %*d %*u %*u %*u %*u %*u %lu %lu",
				  &pgrp, &ut, &stt) != 3)
			continue;
		if (pgrp != s->player && !(s->aplayer > 0 && pgrp == s->aplayer))
			continue;
		cur[n].pid = pid;
		cur[n].ticks = ut + stt;
		for (int k = 0; k < s->cpu_n; k++)
			if (s->cpu_prev[k].pid == pid)
				d = cur[n].ticks - s->cpu_prev[k].ticks;
		n++;
		if (pgrp == s->aplayer)
			snprintf(name, sizeof(name), "audio");
		else {
			char *lp = strchr(line, '(');

			snprintf(name, sizeof(name), "%.*s", lp ? (int)(rp - lp - 1) : 0, lp ? lp + 1 : "");
		}
		if (!strcmp(name, "sh"))
			continue;	/* the pipeline's shell: waits only */
		int k;
		for (k = 0; k < nby && strcmp(by[k].name, name); k++)
			;
		if (k == nby && nby < 8) {
			snprintf(by[nby].name, sizeof(by[0].name), "%s", name);
			by[nby++].d = 0;
		}
		if (k < nby)
			by[k].d += d;
		total += d;
	}
	closedir(dp);
	memcpy(s->cpu_prev, cur, sizeof(cur[0]) * (size_t)n);
	s->cpu_n = n;
	s->cpu_t = t;
	if (dt < 0.2 || dt > 30)
		return;		/* first call, or too long ago: no useful rate */
	double hz = (double)sysconf(_SC_CLK_TCK);

	st->cpu = (float)(total / hz / dt * 100.0);
	for (int k = 0; k < nby; k++) {
		size_t l = strlen(st->procs);

		snprintf(st->procs + l, sizeof(st->procs) - l, "%s%s %.0f", l ? " " : "",
			 by[k].name, by[k].d / hz / dt * 100.0);
	}
}

int dz_draw_movie_stats(int i, dz_movie_stats *st)
{
	surf_t *s = (i >= 0 && i < DZ_SLOTS) ? &surf[i] : NULL;
	char line[200];

	memset(st, 0, sizeof(*st));
	st->cpu = -1;
	if (!s || !(st->running = dz_draw_movie_running(i)))
		return 0;
	if (stat_line(DZ_FBFEED_STAT, i, line, sizeof(line)))
		sscanf(line, "frames %lu fps %f ms %f", &st->frames, &st->fps, &st->ms);
	if (stat_line(DZ_MOSH_STAT, i, line, sizeof(line)))
		st->mosh = sscanf(line, "in %lu out %lu dropI %lu bloom %lu flips %lu late %lu fps %f",
				  &st->in, &st->out, &st->drop_i, &st->bloom, &st->flips,
				  &st->late, &st->mosh_fps) == 7;
	movie_cpu(s, st);
	st->queued = s->cqn[0] + s->cqn[1];
	st->cap = s->mfps;
	return 1;
}

/* the dzmosh state as last sent; returns 1 while a movie plays */
int dz_draw_movie_fx(int i, int *mosh, int *bloom, float *corrupt, int *paused)
{
	if (i < 0 || i >= DZ_SLOTS) {
		*mosh = *bloom = *paused = 0;
		*corrupt = 0.0f;
		return 0;
	}
	*mosh = surf[i].mosh;
	*bloom = surf[i].bloom;
	*corrupt = surf[i].corrupt;
	*paused = surf[i].paused;
	return dz_draw_movie_running(i);
}

/* pause 1|0: dzmosh stops sending frames (the picture holds), the audio
 * ffmpeg is stopped with SIGSTOP and goes on where it was with SIGCONT */
int dz_draw_movie_pause(int i, int on)
{
	char line[16];

	snprintf(line, sizeof(line), "pause %d\n", on ? 1 : 0);
	if (dz_draw_movie_ctl(i, line) < 0)
		return -1;
	if (surf[i].aplayer > 0)
		kill(-surf[i].aplayer, on ? SIGSTOP : SIGCONT);
	surf[i].paused = on ? 1 : 0;
	return 0;
}

/* PPM, written at once (debugging; also what older versions wrote) */
static int save_ppm(surf_t *s, const char *name)
{
	char path[256];
	FILE *fp;

	snprintf(path, sizeof(path), "%s/%.96s", DZ_IMG_DIR, name);	/* name_ok: <= 96 */
	fp = fopen(path, "wb");
	if (!fp)
		return -1;
	fprintf(fp, "P6\n%d %d\n255\n", s->w, s->h);
	for (size_t k = 0; k < (size_t)s->w * s->h; k++) {
		uint32_t v = s->shadow[k];
		uint8_t px[3] = { (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v };

		fwrite(px, 1, 3, fp);
	}
	fclose(fp);
	return 0;
}

/*
 * Save (2026-11-19): PNG (default, lossless: the paint drafts) or JPEG
 * (quality 92: smaller, faster to load in a cue), encoded here, written
 * hidden and renamed. Was: a raw copy in /tmp (= RAM) + a background
 * ffmpeg (~25 MB): that ran the board out of memory on 2026-11-18. A slot
 * without a paint buffer saves its picture (adopted from the slot memory),
 * not black.
 */
int dz_draw_save(int i, const char *name)
{
	surf_t *s;
	char base[100], path[300], err[160] = "";
	size_t l;
	int jpg = 0, rc;
	double t0 = mono_s();

	if (i < 0 || i >= DZ_SLOTS || !name_ok(name))
		return -1;
	if (!surf[i].shadow && !surf[i].evicted) {	/* never drawn: the slot's picture */
		size_t st;

		canvas_size(i, &surf[i].w, &surf[i].h, &st);
		surf[i].stride = st;
		surf[i].alpha = 256;
		surf[i].blend = DZ_BLEND_NORMAL;
		surf[i].autoflush = 1;
		surf[i].evicted = 1;
	}
	s = get(i);
	if (!s)
		return -1;
	l = strlen(name);
	if (l > 4 && !strcmp(name + l - 4, ".ppm"))
		return save_ppm(s, name);
	snprintf(base, sizeof(base), "%.96s", name);
	if (l > 4 && !strcasecmp(base + l - 4, ".png")) {
		base[l - 4] = 0;
	} else if (l > 4 && !strcasecmp(base + l - 4, ".jpg")) {
		base[l - 4] = 0;
		jpg = 1;
	} else if (l > 5 && !strcasecmp(base + l - 5, ".jpeg")) {
		base[l - 5] = 0;
		jpg = 1;
	}
	snprintf(path, sizeof(path), "%s/%s.%s", DZ_IMG_DIR, base, jpg ? "jpg" : "png");
	if (jpg)
		rc = dz_img_save_jpeg(path, (const uint8_t *)s->shadow, (size_t)s->w * 4, s->w, s->h,
				      92, err, sizeof(err));
	else
		rc = dz_img_save_png(path, (const uint8_t *)s->shadow, (size_t)s->w * 4, s->w, s->h,
				     err, sizeof(err));
	if (rc) {
		fprintf(stderr, "dz_draw: save %s: %s\n", path, err);
		surf_err = "save failed (see the log)";
		return -1;
	}
	fprintf(stderr, "dz_draw: saved slot %d -> %s (%dx%d, %.0f ms)\n", i, path, s->w, s->h,
		(mono_s() - t0) * 1000.0);
	return 0;
}

long dz_draw_mem_avail_kb(void)
{
	return mem_avail_kb();
}

int dz_draw_buffers(int *n, long *kb)
{
	*n = 0;
	*kb = 0;
	for (int i = 0; i < DZ_SLOTS; i++)
		if (surf[i].shadow && !surf[i].direct) {
			(*n)++;
			*kb += (long)((size_t)surf[i].w * surf[i].h * 4 / 1024);
		}
	return *n;
}

/* ---- OSC ------------------------------------------------------------------- */
static uint8_t comp(const dz_arg *a)
{
	if (a->type == 'f')
		return a->f <= 0.0f ? 0 : a->f >= 1.0f ? 255 : (uint8_t)(a->f * 255.0f + 0.5f);
	return a->i <= 0 ? 0 : a->i >= 255 ? 255 : (uint8_t)a->i;
}

static dz_color col(const dz_arg *a, int k)
{
	return DZ_RGB8(comp(&a[k]), comp(&a[k + 1]), comp(&a[k + 2]));
}

static dz_rect rect_at(const dz_arg *a, int n, int k)
{
	dz_rect r = DZ_ALL;

	if (n >= k + 4) {
		r.x = a[k].i; r.y = a[k + 1].i; r.w = a[k + 2].i; r.h = a[k + 3].i;
	}
	return r;
}

/* a plain number: float or int as is */
static float argn(const dz_arg *a)
{
	return a->type == 'f' ? a->f : (float)a->i;
}

/* float 0..1: a float as is, an int as 0..255 */
static float argf(const dz_arg *a)
{
	return a->type == 'f' ? a->f : (float)a->i / 255.0f;
}

static int blend_of(const dz_arg *a)
{
	static const char *names[] = { "normal", "add", "lighten", "multiply" };

	if (a->type == 's') {
		for (int k = 0; k < 4; k++)
			if (!strcmp(a->s, names[k]))
				return k;
		return -1;
	}
	return a->i;
}

/* "/draw/2/solid" -> slot mask, tail "solid" */
static int split(const char *path, const char *group, unsigned *mask, const char **tail)
{
	size_t gl = strlen(group);
	const char *p, *q;
	int v = 0, any = 0;

	if (path[0] != '/' || strncmp(path + 1, group, gl) || path[1 + gl] != '/')
		return 0;
	p = path + 2 + gl;
	q = strchr(p, '/');
	if (*p == '*') {
		*mask = (1u << DZ_SLOTS) - 1u;
	} else {
		for (const char *c = p; c != q && *c; c++) {
			if (*c < '0' || *c > '9')
				return 0;
			v = v * 10 + (*c - '0');
			any = 1;
		}
		if (!any || v >= DZ_SLOTS)
			return 0;
		*mask = 1u << v;
	}
	*tail = q ? q + 1 : "";
	/* the black slot (frame store 2 of every display: blanking) is never
	 * written (2026-11-22, edge.py: a movie or a draw on slot 11 made every
	 * blank show it); read-only ops still reach it */
	if (*mask & (1u << DZ_SLOT_BLANK)) {
		static const char *const ro[] = { "stop", "stats", "peek", "status", "fx", "vf", "af", NULL };
		int keep = 0;

		for (int k = 0; ro[k]; k++)
			if (!strcmp(*tail, ro[k]))
				keep = 1;
		if (!keep)
			*mask &= ~(1u << DZ_SLOT_BLANK);
		if (!*mask)
			return 0;
	}
	return 1;
}

#define NI(k) ((int)argn(&a[k]))

/* rect/square: x y w h [thickness] [angle]; k = index of thickness */
static int op_rect(int i, const dz_arg *a, int n, float w, float h, int k)
{
	int t = n > k ? NI(k) : 0;
	float ang = n > k + 1 ? argn(&a[k + 1]) : 0.0f;

	if (ang == 0.0f && !dz_shape_fancy(i))	/* the old exact pixels */
		return dz_draw_rect(i, col(a, 0), (dz_rect){ NI(3), NI(4), (int)w, (int)h }, t);
	return dz_shape_rect(i, col(a, 0), argn(&a[3]), argn(&a[4]), w, h, t, ang);
}

/* circle/ellipse: cx cy rx ry [thickness] [angle] */
static int op_ellipse(int i, const dz_arg *a, int n, float rx, float ry, int k)
{
	int t = n > k ? NI(k) : 0;
	float ang = n > k + 1 ? argn(&a[k + 1]) : 0.0f;

	if (ang == 0.0f && !dz_shape_fancy(i))
		return dz_draw_ellipse(i, col(a, 0), NI(3), NI(4), (int)rx, (int)ry, t);
	return dz_shape_ellipse(i, col(a, 0), argn(&a[3]), argn(&a[4]), rx, ry, t, ang);
}

/* fill solid | linear r2 g2 b2 [deg] | radial r2 g2 b2   (or mode 0/1/2) */
static int op_fill(int i, const dz_arg *a, int n)
{
	int mode = -1;

	if (a[0].type == 's')
		mode = !strcmp(a[0].s, "solid") ? DZ_FILL_SOLID :
		       !strcmp(a[0].s, "linear") ? DZ_FILL_LINEAR :
		       !strcmp(a[0].s, "radial") ? DZ_FILL_RADIAL : -1;
	else
		mode = a[0].i;
	if (mode < DZ_FILL_SOLID || mode > DZ_FILL_RADIAL || (mode != DZ_FILL_SOLID && n < 4))
		return -1;
	dz_shape_fill(i, mode, mode == DZ_FILL_SOLID ? DZ_RGB8(0, 0, 0) : col(a, 1),
		      n >= 5 ? argn(&a[4]) : 0.0f);
	return 0;
}

/* the transform ops of /draw/<s>/... (dz_xform.c) */
static int is_xform_op(const char *op)
{
	static const char *const ops[] = { "transform", "rotozoom", "scroll", "mirror", "wave" };

	for (size_t k = 0; k < sizeof(ops) / sizeof(ops[0]); k++)
		if (!strcmp(op, ops[k]))
			return 1;
	return 0;
}

int dz_draw_dispatch(const dz_msg *m, int verbose)
{
	movie_verbose = verbose;
	surf_err = NULL;
	const dz_arg *a = m->a;
	const char *op = "";
	unsigned mask = 0;
	int n = m->n, hits = 0;

	if (split(m->path, "draw", &mask, &op)) {
		for (int i = 0; i < DZ_SLOTS; i++) {
			int rc;

			if (!(mask & (1u << i)))
				continue;
			/* a transform in place works on the painting buffer: when a movie
			 * plays on the slot, take its frame first (2026-10-29; grab stops
			 * the movie, as every drawing op does). Images load into the
			 * buffer already. */
			if (is_xform_op(op) && dz_draw_movie_running(i))
				dz_draw_grab(i, i);
			surf[i].iname[0] = 0;		/* drawn on: no longer that image */
			if (!strcmp(op, "solid") && n >= 3)
				rc = dz_draw_solid(i, col(a, 0), rect_at(a, n, 3));
			else if (!strcmp(op, "clear"))
				rc = dz_draw_solid(i, n >= 3 ? col(a, 0) : DZ_RGB8(0, 0, 0), DZ_ALL);
			else if (!strcmp(op, "bars"))
				rc = dz_draw_bars(i);
			else if (!strcmp(op, "gradient/h") && n >= 6)
				rc = dz_draw_gradient(i, col(a, 0), col(a, 3), 0.0f, rect_at(a, n, 6));
			else if (!strcmp(op, "gradient/v") && n >= 6)
				rc = dz_draw_gradient(i, col(a, 0), col(a, 3), 90.0f, rect_at(a, n, 6));
			else if (!strcmp(op, "gradient/angle") && n >= 7)
				rc = dz_draw_gradient(i, col(a, 1), col(a, 4), argn(&a[0]), rect_at(a, n, 7));
			else if (!strcmp(op, "gradient/corners") && n >= 12)
				rc = dz_draw_corners(i, col(a, 0), col(a, 3), col(a, 6), col(a, 9),
						     rect_at(a, n, 12));
			else if (!strcmp(op, "rect") && n >= 7)
				rc = op_rect(i, a, n, argn(&a[5]), argn(&a[6]), 7);
			else if (!strcmp(op, "square") && n >= 6)
				rc = op_rect(i, a, n, argn(&a[5]), argn(&a[5]), 6);
			else if (!strcmp(op, "circle") && n >= 6)
				rc = op_ellipse(i, a, n, argn(&a[5]), argn(&a[5]), 6);
			else if (!strcmp(op, "ellipse") && n >= 7)
				rc = op_ellipse(i, a, n, argn(&a[5]), argn(&a[6]), 7);
			else if (!strcmp(op, "polygon") && n >= 8)
				rc = dz_shape_polygon(i, col(a, 0), argn(&a[3]), argn(&a[4]), argn(&a[5]),
						      argn(&a[6]), NI(7), n >= 9 ? NI(8) : 0,
						      n >= 10 ? argn(&a[9]) : 0.0f);
			else if (!strcmp(op, "star") && n >= 8)
				rc = dz_shape_star(i, col(a, 0), argn(&a[3]), argn(&a[4]), argn(&a[5]),
						   argn(&a[6]), NI(7), n >= 9 ? argn(&a[8]) : 0.0f,
						   n >= 10 ? NI(9) : 0, n >= 11 ? argn(&a[10]) : 0.0f);
			else if (!strcmp(op, "starpoly") && n >= 9)
				rc = dz_shape_starpoly(i, col(a, 0), argn(&a[3]), argn(&a[4]), argn(&a[5]),
						       argn(&a[6]), NI(7), NI(8), n >= 10 ? NI(9) : 0,
						       n >= 11 ? argn(&a[10]) : 0.0f);
			else if (!strcmp(op, "gradient/radial") && n >= 6)
				rc = dz_shape_radial(i, col(a, 0), col(a, 3),
						     n >= 8 ? argn(&a[6]) : dz_geom_w() / 2.0f,
						     n >= 8 ? argn(&a[7]) : dz_geom_h() / 2.0f,
						     n >= 9 ? argn(&a[8]) : 0.0f);
			else if (!strcmp(op, "flood") && n >= 5)
				rc = dz_shape_flood(i, col(a, 0), NI(3), NI(4), n >= 6 ? NI(5) : 32);
			else if (!strcmp(op, "fill") && n >= 1) {
				rc = op_fill(i, a, n);
			} else if (!strcmp(op, "text") && n >= 6 && a[5].type == 's')
				rc = dz_text_draw_rot(i, col(a, 0), a[3].i, a[4].i, a[5].s,
						      n >= 7 ? a[6].i : 1, n >= 8 ? a[7].i : 16,
						      n >= 9 ? argn(&a[8]) : 0.0f);
			else if (!strcmp(op, "ttf") && n >= 7 && a[6].type == 's') {
				/* [font] and [angle]: a string after the text is the font */
				int hf = n >= 8 && a[7].type == 's';
				int ka = hf ? 8 : 7;
				rc = dz_ttf_draw_rot(i, col(a, 0), a[3].i, a[4].i, argn(&a[5]), a[6].s,
						     hf ? a[7].s : NULL, n > ka ? argn(&a[ka]) : 0.0f);
			}
			else if (!strcmp(op, "transform") && n >= 6) {
				float mm[6];

				for (int k = 0; k < 6; k++)
					mm[k] = argn(&a[k]);
				rc = dz_xform_affine(i, n >= 7 ? a[6].i : -1, mm);
			} else if (!strcmp(op, "rotozoom") && n >= 2)
				rc = dz_xform_rotozoom(i, n >= 5 ? a[4].i : -1, argn(&a[0]), argn(&a[1]),
						       n >= 4 ? argn(&a[2]) : dz_geom_w() / 2.0f,
						       n >= 4 ? argn(&a[3]) : dz_geom_h() / 2.0f);
			else if (!strcmp(op, "scroll") && n >= 2)
				rc = dz_xform_scroll(i, n >= 3 ? a[2].i : -1, a[0].i, a[1].i);
			else if (!strcmp(op, "mirror") && n >= 1)
				rc = dz_xform_mirror(i, a[0].type == 's'
						     ? (!strcmp(a[0].s, "v") ? 1 : !strcmp(a[0].s, "quad") ? 2 : 0)
						     : a[0].i);
			else if (!strcmp(op, "wave") && n >= 4)
				rc = dz_xform_wave(i, n >= 5 ? a[4].i : -1, a[0].i, argn(&a[1]),
						   argn(&a[2]), argn(&a[3]));
			else if (!strcmp(op, "line") && n >= 7)
				rc = dz_draw_line(i, col(a, 0), a[3].i, a[4].i, a[5].i, a[6].i,
						  n >= 8 ? a[7].i : 1);
			else if (!strcmp(op, "brush") && n >= 6)
				rc = dz_draw_brush(i, col(a, 0), a[3].i, a[4].i, a[5].i,
						   n >= 7 ? argf(&a[6]) : 0.5f);
			else if (!strcmp(op, "stroke") && n >= 7 && (n - 5) % 2 == 0) {
				int xy[2 * DZ_OSC_MAX_ARGS];

				for (int k = 5; k < n; k++)
					xy[k - 5] = a[k].i;
				rc = dz_draw_stroke(i, col(a, 0), a[3].i, argf(&a[4]), xy, (n - 5) / 2);
			} else if (!strcmp(op, "fade") && n >= 1)
				rc = dz_draw_fade(i, argf(&a[0]) , n >= 4 ? col(a, 1) : DZ_RGB8(0, 0, 0));
			else if (!strcmp(op, "blend") && n >= 1) {
				dz_draw_set_blend(i, blend_of(&a[0]));
				rc = 0;
			} else if (!strcmp(op, "alpha") && n >= 1) {
				dz_draw_set_alpha(i, a[0].type == 'f' ? a[0].f : (float)a[0].i);
				rc = 0;
			} else
				continue;
			hits++;
			if (rc)
				fails++;
			if (verbose)
				fprintf(stderr, "dz_draw: slot %d %s%s\n", i, op, rc ? " FAILED" : "");
		}
		return hits;
	}
	if (split(m->path, "img", &mask, &op)) {
		for (int i = 0; i < DZ_SLOTS; i++)
			if ((mask & (1u << i)) && !strcmp(op, "file") && n >= 1 && a[0].type == 's') {
				/* the state model (cues): "" = forget it (the picture
				 * stays), the same image = nothing, else the slot black
				 * and the image at its own size at the top left (a
				 * playlist: no movie frame left around a small image) */
				if (!a[0].s[0]) {
					surf[i].iname[0] = 0;
				} else if (strcmp(surf[i].iname, a[0].s)) {
					/* black + image in the paint buffer, then ONE copy
					 * to the slot (2026-11-19): a shown slot never
					 * flashes the black fill */
					surf_t *s = get(i);
					int rc = -1;

					if (s) {
						int af = s->autoflush;

						/* the image first, then black only around
						 * it (2026-11-20): on a direct surface the
						 * buffer is the slot and the cache writes
						 * lines back on its own - a black fill
						 * first flashed black over the picture */
						s->autoflush = 0;
						rc = dz_draw_image(i, a[0].s, DZ_ALL);
						if (!rc) {
							dz_rect r = img_last, o[4] = {
								{ 0, 0, s->w, r.y },
								{ 0, r.y + r.h, s->w, s->h - r.y - r.h },
								{ 0, r.y, r.x, r.h },
								{ r.x + r.w, r.y, s->w - r.x - r.w, r.h } };
							char keep[sizeof(s->iname)];

							memcpy(keep, s->iname, sizeof(keep));
							for (int k = 0; k < 4; k++)
								if (o[k].w > 0 && o[k].h > 0)
									dz_draw_solid(i, DZ_RGB8(0, 0, 0), o[k]);
							memcpy(s->iname, keep, sizeof(keep));
						}
						s->autoflush = af;
						if (dz_draw_present(i) < 0)
							rc = -1;
					}
					if (rc)
						fails++;
				}
				hits++;
			} else if ((mask & (1u << i)) && !strcmp(op, "load") && n >= 1 && a[0].type == 's') {
				int rc = dz_draw_image(i, a[0].s, rect_at(a, n, 1));

				hits++;
				if (rc)
					fails++;
				if (verbose)
					fprintf(stderr, "dz_draw: slot %d img %s%s\n", i, a[0].s,
						rc ? " FAILED" : "");
			}
		return hits;
	}
	if (split(m->path, "movie", &mask, &op)) {
		for (int i = 0; i < DZ_SLOTS; i++) {
			if (!(mask & (1u << i)))
				continue;
			if (!strcmp(op, "play") && n >= 1 && a[0].type == 's') {
				float fps = n >= 2 ? (a[1].type == 'f' ? a[1].f :
						      a[1].type == 'i' ? (float)a[1].i : 0.0f) : 0.0f;
				int au = n >= 3 ? (a[2].type == 'f' ? (int)a[2].f :
						      a[2].type == 'i' ? a[2].i : 0) : 0;
				int rc = dz_draw_movie_play_av(i, a[0].s, fps, au & 7);

				if (rc)
					fails++;
				if (verbose)
					fprintf(stderr, "dz_draw: slot %d movie %s%s\n", i, a[0].s,
						rc ? " FAILED" : "");
				hits++;
			} else if (!strcmp(op, "stop")) {
				dz_draw_movie_stop(i);
				hits++;
			} else if (!strcmp(op, "loop") && n >= 1) {
				if (dz_draw_movie_loop(i, (int)argn(&a[0]) != 0))
					fails++;
				hits++;
			} else if (!strcmp(op, "pos") && n >= 2) {
				if (dz_draw_movie_pos(i, (int)argn(&a[0]), (int)argn(&a[1])))
					fails++;
				hits++;
			} else if (!strcmp(op, "file") && n >= 1 && a[0].type == 's') {
				/* the state model: "" = stop; the same movie, fps and
				 * audio already playing = nothing (it keeps its place) */
				float fps = n >= 2 ? (a[1].type == 'f' ? a[1].f : a[1].type == 'i' ? (float)a[1].i : 0.0f) : 0.0f;
				int au = n >= 3 ? (a[2].type == 'f' ? (int)a[2].f : a[2].type == 'i' ? a[2].i : 0) : 0;

				if (!a[0].s[0]) {
					/* only a movie that plays (2026-12-02): a stop of
					 * nothing claimed the slot and killed the Lua
					 * script running there (a cue's "no movie" target,
					 * recorded because the old audio flag differed) */
					if (dz_draw_movie_running(i) || surf[i].aplayer > 0)
						dz_draw_movie_stop(i);
				} else if (!(dz_draw_movie_running(i) && !strcmp(surf[i].mname, a[0].s) &&
					   surf[i].mfps == fps && surf[i].maudio == (au & 7)) &&
					 dz_draw_movie_play_av(i, a[0].s, fps, au & 7))
					fails++;
				hits++;
			} else if ((!strncmp(op, "vf/", 3) || !strncmp(op, "af/", 3)) && n >= 1) {
				char f[40], o[40], v[40];
				const char *sl2 = strchr(op + 3, '/');

				if (!sl2 || (size_t)(sl2 - op - 3) >= sizeof(f)) {
					fails++;
				} else {
					snprintf(f, sizeof(f), "%.*s", (int)(sl2 - op - 3), op + 3);
					snprintf(o, sizeof(o), "%s", sl2 + 1);
					if (a[0].type == 'f')
						snprintf(v, sizeof(v), "%g", a[0].f);
					else if (a[0].type == 'i')
						snprintf(v, sizeof(v), "%d", a[0].i);
					else
						snprintf(v, sizeof(v), "%.31s", a[0].type == 's' ? a[0].s : "");
					if (dz_draw_movie_live(i, op[0] == 'a', f, o, v))
						fails++;
				}
				hits++;
			} else if ((!strcmp(op, "trails") || !strcmp(op, "ghost")) && n >= 1) {
				float v = a[0].type == 'f' ? a[0].f : a[0].type == 'i' ? (float)a[0].i : 0.0f;

				dz_draw_movie_memfx(i, op[0] == 'g', v);
				hits++;
			} else if ((!strcmp(op, "vf") || !strcmp(op, "af")) && n >= 1 && a[0].type == 's') {
				if (dz_draw_movie_filter(i, op[0] == 'a', a[0].s))
					fails++;
				hits++;
			} else if (!strcmp(op, "pause")) {
				int on = n >= 1 ? (a[0].type == 'f' ? a[0].f != 0.0f :
						   a[0].type == 'i' ? a[0].i != 0 : 1) : 1;
				if (dz_draw_movie_pause(i, on))
					fails++;
				hits++;
			} else if (!strcmp(op, "mosh") || !strcmp(op, "bloom") ||
				   !strcmp(op, "corrupt")) {
				char line[48];
				double v = n >= 1 ? (a[0].type == 'f' ? a[0].f :
						     a[0].type == 'i' ? a[0].i : 0) : 0;

				snprintf(line, sizeof(line), "%s %g\n", op, v);
				if (dz_draw_movie_ctl(i, line))
					fails++;
				else if (op[0] == 'm')
					surf[i].mosh = (int)v;
				else if (op[0] == 'b')
					surf[i].bloom = (int)v;
				else
					surf[i].corrupt = (float)v;
				hits++;
			}
		}
		return hits;
	}
	if (split(m->path, "surface", &mask, &op)) {
		for (int i = 0; i < DZ_SLOTS; i++) {
			if (!(mask & (1u << i)))
				continue;
			if (!strcmp(op, "present")) {
				if (dz_draw_present_all(i) < 0)
					fails++;
			}
			else if (!strcmp(op, "auto") && n >= 1)
				dz_draw_set_auto(i, a[0].i);
			else if (!strcmp(op, "canvas") && n >= 1) {
				int mode = a[0].type == 's' ? (!strcmp(a[0].s, "mode") ? 1 :
							       !strcmp(a[0].s, "full") ? 0 : -1) :
					   a[0].type == 'f' ? (int)a[0].f : a[0].i;

				if (dz_draw_canvas(i, mode) < 0)
					fails++;
			}
			else if (!strcmp(op, "free"))
				dz_draw_free(i);
			else if (!strcmp(op, "save") && n >= 1 && a[0].type == 's') {
				if (dz_draw_save(i, a[0].s) < 0)
					fails++;
			}
			else if (!strcmp(op, "grab")) {
				if (dz_draw_grab(i, n >= 1 && a[0].type != 's' ? a[0].i : i) < 0)
					fails++;
			}
			else
				continue;
			hits++;
		}
		return hits;
	}
	return 0;
}
