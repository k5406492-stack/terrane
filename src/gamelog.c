#include "gamelog.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

const uint16_t GLOG_BUCKET_MS[GLOG_BUCKETS - 1] = {25, 33, 40, 50, 67, 100, 200, 500};

/* A frame is a stutter if it takes this many times the last second's average, and at
 * least STUTTER_MIN_MS. Over LONG_MS it's a long frame (a near-freeze). */
#define STUTTER_TIMES 2
#define STUTTER_MIN_MS 80
#define LONG_MS 1000

static void write_out(GameLog *l, uint32_t (*clock_us)(void))
{
    if (!l->f || !l->len)
        return;
    uint32_t t0 = clock_us ? clock_us() : 0;
    fwrite(l->buf, 1, (size_t)l->len, l->f);
    fflush(l->f);
    l->len = 0;
    l->flush_us = clock_us ? clock_us() - t0 : 0;
    l->flushed_this_frame = 1;
}

static void vadd(GameLog *l, uint32_t now_ms, const char *fmt, va_list ap)
{
    if (!l->f)
        return;
    if (l->len > GLOG_BUF - 256)
        write_out(l, 0);
    int room = GLOG_BUF - l->len;
    int n = snprintf(l->buf + l->len, (size_t)room, "%5u.%03u  ", (unsigned)(now_ms / 1000),
                     (unsigned)(now_ms % 1000));
    if (n > 0 && n < room)
        l->len += n;
    room = GLOG_BUF - l->len;
    n = vsnprintf(l->buf + l->len, (size_t)room, fmt, ap);
    if (n < 0)
        n = 0;
    if (n >= room - 1)
        n = room - 2;                     /* cut a line that's too long */
    l->len += n;
    l->buf[l->len++] = '\n';
}

void glog_line(GameLog *l, uint32_t now_ms, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vadd(l, now_ms, fmt, ap);
    va_end(ap);
}

int glog_open(GameLog *l, const char *path)
{
    memset(l, 0, sizeof *l);
    l->f = path ? fopen(path, "wb") : 0;
    l->sec_min = UINT32_MAX;
    l->scale = 0;
    return l->f ? 0 : -1;
}

/* ms with one decimal, for frame times */
#define MS10(us) ((unsigned)((us) / 1000)), ((unsigned)((us) / 100 % 10))

void glog_frame(GameLog *l, const Game *g, int scale, uint32_t now_ms, const FrameTimes *ft,
                uint32_t (*clock_us)(void))
{
    if (!l->f)
        return;
    const uint32_t us = ft->frame_us;
    const int had_write = l->flushed_this_frame;
    l->flushed_this_frame = 0;

    if (scale != l->scale) {
        glog_line(l, now_ms, "detail: %s", scale == 1 ? "full" : "half");
        l->scale = scale;
        l->prev_avg_us = 0;               /* a new detail level: a new "usual" */
        l->sec_mixed = 1;
    }
    /* the whole run */
    if (!l->frames)
        l->sec_chunks = g->world.chunks_made;   /* the start-up's chunks are logged apart */
    l->frames++;
    l->total_us += us;
    if (us > l->worst_us)
        l->worst_us = us, l->worst_at_ms = now_ms;
    int b = 0;
    while (b < GLOG_BUCKETS - 1 && us >= (uint32_t)GLOG_BUCKET_MS[b] * 1000)
        b++;
    l->buckets[b]++;
    if (us >= LONG_MS * 1000u) {
        l->long_frames++;
        glog_line(l, now_ms, "LONG FRAME %u.%u ms (update %u.%u, draw %u.%u, screen %u.%u)%s",
                  MS10(us), MS10(ft->update_us), MS10(ft->draw_us), MS10(ft->blit_us),
                  had_write ? ", log write in it" : "");
    } else if (l->prev_avg_us && us >= STUTTER_TIMES * l->prev_avg_us &&
               us >= STUTTER_MIN_MS * 1000u) {
        if (had_write) {
            glog_line(l, now_ms, "slow frame %u.%u ms during a log write", MS10(us));
        } else {
            l->stutters++;
            glog_line(l, now_ms, "STUTTER %u.%u ms, usual %u.%u (update %u.%u, draw %u.%u, "
                      "screen %u.%u)", MS10(us), MS10(l->prev_avg_us), MS10(ft->update_us),
                      MS10(ft->draw_us), MS10(ft->blit_us));
        }
    }
    /* this second */
    l->sec_frames++;
    l->sec_us += us;
    l->sec_update += ft->update_us, l->sec_draw += ft->draw_us, l->sec_blit += ft->blit_us;
    if (us < l->sec_min)
        l->sec_min = us;
    if (us > l->sec_max)
        l->sec_max = us;
    if (now_ms - l->sec_start_ms >= 1000) {
        const int n = l->sec_frames;
        const uint32_t avg = (uint32_t)(l->sec_us / (uint64_t)n);
        Camera c = game_camera(g);
        /* frames per second to one decimal, from the time this second's frames took */
        unsigned fps10 = l->sec_us ? (unsigned)((uint64_t)n * 10000000u / l->sec_us) : 0;
        const unsigned made = g->world.chunks_made - l->sec_chunks;
        char chunks[32] = "";
        if (made)
            snprintf(chunks, sizeof chunks, "  chunks made %u", made);
        l->sec_chunks = g->world.chunks_made;
        /* the time of day as minutes:seconds into it, and light bands rebuilt this second */
        char day[96];
        const unsigned ds = g->day_ms / 1000u;
        const int rebuilt = render_day_work();
        snprintf(day, sizeof day, "  %s %u:%02u", day_part(g->day_ms), ds / 60, ds % 60);
        if (rebuilt)
            snprintf(day + strlen(day), sizeof day - strlen(day), "  light %d bands", rebuilt);
        if (animals_count(&g->animals))
            snprintf(day + strlen(day), sizeof day - strlen(day), "  animals %d (%d boxes)",
                     animals_count(&g->animals), render_boxes_drawn);
        glog_line(l, now_ms, "fps %2u.%u  frame ms avg %u.%u min %u.%u max %u.%u  "
                  "(update %u.%u draw %u.%u screen %u.%u)  at %d,%d,%d facing %d up %d%s%s%s%s",
                  fps10 / 10, fps10 % 10, MS10(avg), MS10(l->sec_min), MS10(l->sec_max),
                  MS10(l->sec_update / (uint64_t)n), MS10(l->sec_draw / (uint64_t)n),
                  MS10(l->sec_blit / (uint64_t)n), (int)(c.x >> 16), (int)(c.y >> 16),
                  (int)(c.z >> 16), c.yaw * 360 / ANGLE_STEPS, c.pitch * 360 / ANGLE_STEPS,
                  g->player.in_water ? "  in water" : "",
                  g->player.on_ground ? "" : "  in the air", chunks, g->clock_off ? "" : day);
        if (g->world.realm != l->realm) {
            glog_line(l, now_ms, "now %s", g->world.realm == REALM_HOLLOW ? "in the Netherglow"
                                                  : g->world.realm == REALM_EMBER ? "in the Ember" : g->world.realm == REALM_DEEPS ? "in the Deeps" : g->world.realm == REALM_END ? "at the World's End"
                                                                          : "on the surface");
            l->realm = g->world.realm;
        }
        l->prev_avg_us = l->sec_mixed ? 0 : avg;  /* a usual only from one detail level */
        l->sec_mixed = 0;
        l->sec_start_ms = now_ms;
        l->sec_frames = 0;
        l->sec_us = l->sec_update = l->sec_draw = l->sec_blit = 0;
        l->sec_min = UINT32_MAX, l->sec_max = 0;
    }
    if (now_ms - l->last_flush_ms >= GLOG_FLUSH_MS) {
        if (l->flush_us)
            glog_line(l, now_ms, "(the last log write took %u.%u ms)", MS10(l->flush_us));
        l->last_flush_ms = now_ms;
        write_out(l, clock_us);
    }
}

void glog_flush(GameLog *l) { write_out(l, 0); }

void glog_close(GameLog *l, uint32_t now_ms, const char *why)
{
    if (!l->f)
        return;
    glog_line(l, now_ms, "end: %s", why);
    if (l->frames) {
        unsigned fps10 = l->total_us ? (unsigned)((uint64_t)l->frames * 10000000u / l->total_us)
                                     : 0;
        glog_line(l, now_ms, "%u frames, average %u.%u fps, worst frame %u.%u ms (at %u.%03u s),"
                  " %u stutters, %u long frames", (unsigned)l->frames, fps10 / 10, fps10 % 10,
                  MS10(l->worst_us), (unsigned)(l->worst_at_ms / 1000),
                  (unsigned)(l->worst_at_ms % 1000), (unsigned)l->stutters,
                  (unsigned)l->long_frames);
        glog_line(l, now_ms, "frame times:");
        for (int b = 0; b < GLOG_BUCKETS; b++) {
            char label[32];
            if (b == 0)
                snprintf(label, sizeof label, "under %u ms", GLOG_BUCKET_MS[0]);
            else if (b < GLOG_BUCKETS - 1)
                snprintf(label, sizeof label, "%u-%u ms", GLOG_BUCKET_MS[b - 1], GLOG_BUCKET_MS[b]);
            else
                snprintf(label, sizeof label, "%u ms or more", GLOG_BUCKET_MS[b - 1]);
            glog_line(l, now_ms, "  %-14s %6u  (%u%%)", label, (unsigned)l->buckets[b],
                      (unsigned)(l->buckets[b] * 100u / l->frames));
        }
    }
    write_out(l, 0);
    fclose(l->f);
    l->f = 0;
}
