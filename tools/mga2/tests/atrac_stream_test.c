/* sceAtrac position rules and gapless loop refills (runtime/audio.patch, atrac_stream.h). */
#include "atrac_stream.h"

#include <stdio.h>

static int failures;

static void check(const char *name, long long got, long long expected) {
    if (got != expected) {
        fprintf(stderr, "FAIL: %s: got %lld, expected %lld\n", name, got, expected);
        failures++;
    }
}

/* Header values of the main-menu track, a fully buffered 60.8-second loop. */
static SrAtracLayout menu_track(void) {
    SrAtracLayout track = {2048, 0x170, 3003 + 0x170, 194205 + 0x170, 2684559 + 0x170,
                           164u, 376u, 164u + 493312u};
    return track;
}

static void test_menu_track(void) {
    SrAtracLayout track = menu_track();
    int drop = -1;
    uint32_t frames = (track.file_end - track.data_offset) / track.frame_bytes;
    long long decodable = (long long)(frames - (uint32_t)(track.first_valid / 2048)) * 2048 -
        track.first_valid % 2048;
    /* Dropping one frame more than this ran out of data before the last sample. */
    check("menu track covers its last sample", decodable >= 2683400, 1);
    check("loop ends on a frame boundary", (track.loop_end + 1) % 2048, 0);
    check("loop end is inside the file",
          sr_atrac_loop_end_offset(&track) <= track.file_end, 1);
    check("loop start offset", sr_atrac_seek(&track, track.loop_start, &drop), 164 + 93 * 376);
    check("loop start warm-up", drop, 2);
}

static void test_seek(void) {
    SrAtracLayout track = {2048, 0x170, 2048 + 0x170, -1, -1, 100u, 10u, 1100u};
    int drop = -1;
    check("mid-frame offset", sr_atrac_seek(&track, 5 * 2048 + 1000, &drop), 140);
    check("mid-frame warm-up", drop, 1);
    check("frame-start offset", sr_atrac_seek(&track, 5 * 2048 + 10, &drop), 130);
    check("frame-start warm-up", drop, 2);
    check("first frame offset", sr_atrac_seek(&track, 500, &drop), 100);
    check("first frame warm-up", drop, 0);
    check("second frame offset", sr_atrac_seek(&track, 2048 + 10, &drop), 100);
    check("second frame warm-up", drop, 1);
}

/* Play a streamed track the way a game does: top the buffer up, then take one frame. Every
 * frame must be the one the file order and loop points call for, and never be missing. */
static void test_stream(int loops, int expected_frames) {
    SrAtracLayout track = {2048, 0x170, 2048 + 0x170, 3 * 2048 + 700, 9 * 2048 - 1,
                           100u, 10u, 100u + 12u * 10u};
    uint32_t buffer[64];
    uint32_t head = 0, queued = 5;
    SrAtracFeed feed = {100u + 5u * 10u, loops};
    uint32_t expected = 100u;
    int loops_left = loops;
    int played = 0;
    for (uint32_t i = 0; i < queued; i++) buffer[i] = 100u + i * 10u;
    sr_atrac_feed_wrap(&track, &feed);

    while (played < 200) {
        while (queued < 5) {
            uint32_t remaining = sr_atrac_feed_remaining(&track, &feed);
            if (!remaining) break;
            buffer[(head + queued++) % 64] = feed.file_offset;
            sr_atrac_feed_advance(&track, &feed, 10u);
        }
        if (expected == track.file_end) break;
        if (!queued) {
            fprintf(stderr, "FAIL: starved with loops=%d after %d frames\n", loops, played);
            failures++;
            return;
        }
        check("streamed frame", buffer[head % 64], expected);
        head++;
        queued--;
        played++;
        expected += 10u;
        if (loops_left && expected == sr_atrac_loop_end_offset(&track)) {
            expected = sr_atrac_seek(&track, track.loop_start, 0);
            if (loops_left > 0) loops_left--;
        }
    }
    check("frames played", played, expected_frames);
    if (loops >= 0) check("nothing left over", queued, 0);
}

int main(void) {
    test_menu_track();
    test_seek();
    test_stream(0, 12);         /* a one-shot track plays through and stops */
    test_stream(2, 12 + 2 * 7); /* a counted loop, then the trailer */
    test_stream(-1, 200);       /* an endless loop never starves */
    if (failures) return 1;
    puts("atrac stream tests passed");
    return 0;
}
