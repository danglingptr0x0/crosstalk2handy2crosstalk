#ifndef CROSSTALK2HANDY_HAPTIC_H
#define CROSSTALK2HANDY_HAPTIC_H

#include <stdint.h>

#include <dangling/audio/audio.h>
#include <dangling/thread/sync.h>

typedef uint32_t (*crosstalk2handy_haptic_log_cb_t)(void *mod, const char *fmt, ...);

typedef struct crosstalk2handy_haptic
{
    ldg_mut_t mut;
    ldg_audio_dev_t dev;
    ldg_audio_dev_t spkr;
    crosstalk2handy_haptic_log_cb_t log;
    void *mod;
    ldg_audio_dev_info_t *dev_infos;
    double freq;
    double lhs;
    double rhs;
    double phase;
    uint64_t pulls;
    uint64_t pull_frames;
    uint64_t logged_at;
    uint8_t *clip_mem;
    uint8_t *clip_raw;
    const uint8_t *clip_pcm;
    double clip_pos;
    double spkr_pos;
    uint64_t clip_frames;
    uint32_t clip_rate;
    uint16_t clip_channels;
    uint8_t clip_on;
    uint8_t mut_ok;
    uint8_t engaged;
    uint8_t spkr_on;
    uint8_t pudding[6];
} crosstalk2handy_haptic_t;

uint32_t crosstalk2handy_haptic_init(crosstalk2handy_haptic_t *haptic, crosstalk2handy_haptic_log_cb_t log, void *mod);
uint32_t crosstalk2handy_haptic_shutdown(crosstalk2handy_haptic_t *haptic);
uint32_t crosstalk2handy_haptic_set(crosstalk2handy_haptic_t *haptic, uint32_t freq, uint8_t lhs, uint8_t rhs);
uint32_t crosstalk2handy_haptic_tick(crosstalk2handy_haptic_t *haptic);
uint32_t crosstalk2handy_haptic_clip_play(crosstalk2handy_haptic_t *haptic, const char *path, uint8_t lhs, uint8_t rhs);

#endif
