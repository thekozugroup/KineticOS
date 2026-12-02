// SPDX-License-Identifier: GPL-3.0-only
// KineticOS Signal Lock: sonic screwdriver audio. Clean-room implementation.
//
// A fast FM warble on the piezo: a carrier around 2.1-2.95 kHz whose pitch is
// swept by an 18 Hz wobble plus a lighter 37 Hz shimmer. Signal strength raises
// the centre pitch. A three-note rising chime marks a lock or a decode, and a
// short full-strength burst confirms Sound on and accompanies transmission.
// The speaker is held only while sound plays and released the moment it stops.
#include "kinetic_rf.h"

#define KRF_SONIC_STACK        1024
#define KRF_SONIC_STEP_MS      4
#define KRF_SONIC_VOLUME       0.5f
#define KRF_SONIC_ACQUIRE_MS   20
#define KRF_SONIC_CENTER_HZ    2350.0f
#define KRF_SONIC_RISE_HZ      250.0f
#define KRF_SONIC_WOBBLE_HZ    220.0f
#define KRF_SONIC_SHIMMER_HZ   60.0f
#define KRF_SONIC_WOBBLE_RATE  18U
#define KRF_SONIC_SHIMMER_RATE 37U
#define KRF_CHIME_STEP_MS      70U
#define KRF_CHIME_STEPS        3U

/* A major triad an octave above the warble's floor: A6, C#7, E7. */
static const float krf_chime_hz[KRF_CHIME_STEPS] = {1760.0f, 2217.5f, 2637.0f};

/* Sine of one cycle, phase 0..1, by the parabola 4x(1 - |x|). libm sinf is not
 * part of the firmware API, and a piezo cannot tell the difference. */
static float krf_wave(uint32_t now_ms, uint32_t rate_hz) {
    const float phase = (float)((now_ms * rate_hz) % 1000U) / 1000.0f;
    const float x = phase * 2.0f - 1.0f;
    const float ax = x < 0.0f ? -x : x;
    return 4.0f * x * (1.0f - ax);
}

static bool krf_sonic_allowed(const KrfSonic* sonic) {
    /* Stealth mode is the system-wide mute. */
    return sonic->enabled && !furi_hal_rtc_is_flag_set(FuriHalRtcFlagStealthMode);
}

static int32_t krf_sonic_thread(void* context) {
    KrfSonic* sonic = context;
    bool owned = false;
    float smooth = 0.0f;
    uint32_t chime_seen = sonic->chime_request;
    uint32_t chime_start = 0;
    bool chiming = false;

    while(!sonic->quit) {
        const uint32_t now = furi_get_tick();
        float frequency = 0.0f;

        if(sonic->chime_request != chime_seen) {
            chime_seen = sonic->chime_request;
            chime_start = now;
            chiming = true;
        }

        if(krf_sonic_allowed(sonic)) {
            int32_t level = sonic->level;
            /* Signed difference so the comparison survives tick wrap. */
            if((int32_t)(sonic->burst_until - now) > 0) level = 1000;
            if(chiming) {
                const uint32_t step = (now - chime_start) / KRF_CHIME_STEP_MS;
                if(step < KRF_CHIME_STEPS) {
                    frequency = krf_chime_hz[step];
                } else {
                    chiming = false;
                }
            }
            if(!chiming && level >= 0) {
                const float target = (float)(level > 1000 ? 1000 : level) / 1000.0f;
                /* Glide toward the target so pitch rises smoothly with RSSI. */
                smooth += (target - smooth) * 0.06f;
                frequency = KRF_SONIC_CENTER_HZ + KRF_SONIC_RISE_HZ * smooth +
                            KRF_SONIC_WOBBLE_HZ * krf_wave(now, KRF_SONIC_WOBBLE_RATE) +
                            KRF_SONIC_SHIMMER_HZ * krf_wave(now, KRF_SONIC_SHIMMER_RATE);
            } else if(!chiming) {
                smooth = 0.0f;
            }
        } else {
            chiming = false;
            smooth = 0.0f;
        }

        if(frequency > 0.0f) {
            if(!owned) {
                owned = furi_hal_speaker_acquire(KRF_SONIC_ACQUIRE_MS);
            }
            if(owned && furi_hal_speaker_is_mine()) {
                furi_hal_speaker_start(frequency, KRF_SONIC_VOLUME);
            }
        } else if(owned) {
            if(furi_hal_speaker_is_mine()) {
                furi_hal_speaker_stop();
                furi_hal_speaker_release();
            }
            owned = false;
        }

        furi_delay_ms(KRF_SONIC_STEP_MS);
    }

    if(owned && furi_hal_speaker_is_mine()) {
        furi_hal_speaker_stop();
        furi_hal_speaker_release();
    }
    return 0;
}

void kinetic_rf_sonic_start(KrfSonic* sonic) {
    sonic->quit = false;
    sonic->level = -1;
    sonic->thread = furi_thread_alloc_ex("KrfSonic", KRF_SONIC_STACK, krf_sonic_thread, sonic);
    furi_thread_start(sonic->thread);
}

void kinetic_rf_sonic_stop(KrfSonic* sonic) {
    if(!sonic->thread) return;
    sonic->quit = true;
    furi_thread_join(sonic->thread);
    furi_thread_free(sonic->thread);
    sonic->thread = NULL;
}

void kinetic_rf_sonic_chime(KrfSonic* sonic) {
    sonic->chime_request++;
}

void kinetic_rf_sonic_burst(KrfSonic* sonic, uint32_t ms) {
    sonic->burst_until = furi_get_tick() + ms;
}
