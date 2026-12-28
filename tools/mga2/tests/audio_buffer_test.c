/* The music queue grows after a dropout; sound effects keep their latency. */
#include "audio_mixer.h"

#include <stdio.h>

static SrAudioMixer mixer;
static int16_t block[2048 * 2];
static int16_t out[256 * 2];
static int failures;

static void check(const char *name, long long actual, long long expected) {
    if (actual == expected) return;
    fprintf(stderr, "%s: got %lld, expected %lld\n", name, actual, expected);
    failures++;
}

static void play(int frames) {
    for (int done = 0; done < frames; done += 256) {
        sr_audio_mixer_render(&mixer, out, 256);
        sr_audio_mixer_complete(&mixer, 256);
    }
}

int main(void) {
    sr_audio_mixer_init(&mixer);
    sr_audio_mixer_push(&mixer, 2, block, 2048, 32767, 32767);
    check("first block is not a dropout", sr_audio_mixer_extra_lead(&mixer, 2048), 0);
    play(1024);
    sr_audio_mixer_push(&mixer, 2, block, 2048, 32767, 32767);
    check("steady playback adds nothing", sr_audio_mixer_extra_lead(&mixer, 2048), 0);

    play(4096);
    sr_audio_mixer_push(&mixer, 2, block, 2048, 32767, 32767);
    check("dropout grows the music queue",
          sr_audio_mixer_extra_lead(&mixer, 2048), SR_AUDIO_LEAD_STEP);
    check("sound effects are unaffected", sr_audio_mixer_extra_lead(&mixer, 256), 0);
    check("dropout is counted", (long long)sr_audio_mixer_stats(&mixer)->ran_dry, 1);

    play(2048 + SR_AUDIO_DRY_WINDOW + 256);
    sr_audio_mixer_push(&mixer, 2, block, 2048, 32767, 32767);
    check("a new track after a pause is not a dropout",
          sr_audio_mixer_extra_lead(&mixer, 2048), SR_AUDIO_LEAD_STEP);

    /* Another channel still has audio queued, so this is a sound ending and restarting. */
    for (int i = 0; i < 16; i++) sr_audio_mixer_push(&mixer, 1, block, 256, 32767, 32767);
    play(3072);
    sr_audio_mixer_push(&mixer, 2, block, 2048, 32767, 32767);
    check("a restarted sound is not a dropout",
          sr_audio_mixer_extra_lead(&mixer, 2048), SR_AUDIO_LEAD_STEP);

    play(4096);
    sr_audio_mixer_push(&mixer, 1, block, 256, 32767, 32767);
    check("a dropout is seen whichever channel refills first",
          sr_audio_mixer_extra_lead(&mixer, 2048), 2 * SR_AUDIO_LEAD_STEP);
    sr_audio_mixer_push(&mixer, 2, block, 2048, 32767, 32767);
    check("one dropout is counted once",
          sr_audio_mixer_extra_lead(&mixer, 2048), 2 * SR_AUDIO_LEAD_STEP);

    for (int i = 0; i < 10; i++) {
        play(4096);
        sr_audio_mixer_push(&mixer, 2, block, 2048, 32767, 32767);
    }
    check("growth is limited", sr_audio_mixer_extra_lead(&mixer, 2048), SR_AUDIO_LEAD_MAX);
    check("the ring has room", SR_AUDIO_LEAD_MAX + 4 * 4111 < SR_AUDIO_RING_FRAMES, 1);
    if (!failures) puts("audio buffer tests passed");
    return failures != 0;
}
