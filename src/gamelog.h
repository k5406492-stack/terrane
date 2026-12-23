/* The game log: a plain-text record of how a run went, for reading on the PC afterwards.
 *
 * Every second: frames per second, frame times (average, shortest, longest) and where the
 * time went (game update, drawing, copying to the screen), plus where the player is and
 * which way they face. As it happens: stutters (a frame much slower than the ones before),
 * long frames (over a second: near-freezes), detail changes. At the end: totals and a
 * table of how many frames took how long.
 *
 * Lines are kept in memory and written to the file every few seconds, so a freeze or crash
 * loses at most the last few seconds. Each write's own cost is measured and logged, and a
 * frame that included a write is not counted as a stutter.
 *
 * Platform-free: the caller supplies the time (microseconds since the start). */
#pragma once
#include <stdint.h>
#include <stdio.h>
#include "game.h"

#define GLOG_BUF 8192
#define GLOG_FLUSH_MS 5000    /* write to the file at least this often */
#define GLOG_BUCKETS 9

typedef struct {
    uint32_t update_us, draw_us, blit_us;   /* parts of one frame */
    uint32_t frame_us;                      /* the whole frame, start to start */
} FrameTimes;

typedef struct {
    FILE *f;
    char buf[GLOG_BUF];
    int len;
    uint32_t last_flush_ms;
    uint32_t flush_us;        /* the last write's cost, logged with the next one */
    int flushed_this_frame;   /* the frame being timed included a write */
    int realm;                /* the realm the last line was in (part F) */
    int scale;                /* last detail level seen (to log changes) */
    int sec_mixed;            /* this second's frames were not all at one detail level */
    /* this second */
    uint32_t sec_start_ms;
    int sec_frames;
    uint64_t sec_us, sec_update, sec_draw, sec_blit;
    uint32_t sec_min, sec_max;
    uint32_t sec_chunks;      /* the world's chunk count when this second started */
    uint32_t prev_avg_us;     /* the last second's average frame, for stutter checks */
    /* the whole run */
    uint32_t frames, stutters, long_frames, worst_us, worst_at_ms;
    uint64_t total_us;
    uint32_t buckets[GLOG_BUCKETS];
} GameLog;

/* Open (and replace) the log at path. path 0, or a file that won't open: log nothing.
 * Returns 0 if the log is being written. */
int glog_open(GameLog *l, const char *path);
/* A free-form line, stamped with the time. */
void glog_line(GameLog *l, uint32_t now_ms, const char *fmt, ...)
    __attribute__((format(printf, 3, 4)));
/* Record one frame that ended at now_ms. clock_us, if given, times the file writes. */
void glog_frame(GameLog *l, const Game *g, int scale, uint32_t now_ms, const FrameTimes *ft,
                uint32_t (*clock_us)(void));
/* Write what's in memory out to the file now. */
void glog_flush(GameLog *l);
/* Totals and the frame-time table; write everything out and close. */
void glog_close(GameLog *l, uint32_t now_ms, const char *why);

/* Frame-time table rows, in ms: under 25 (40+ fps), 33, 40, 50 (20 fps), 67, 100, 200,
 * 500, and the rest. */
extern const uint16_t GLOG_BUCKET_MS[GLOG_BUCKETS - 1];
