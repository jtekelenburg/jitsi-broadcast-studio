#pragma once
#include <jbs/guest.h>
#ifdef __cplusplus
extern "C" {
#endif
#define JBS_AUDIO_RATE 48000u
#define JBS_AUDIO_BLOCK 480u
#define JBS_AUDIO_METER_FRESH_MS 250u
typedef struct {
    uint32_t program_enabled;
    uint32_t muted;
    float gain;           /* linear 0..1 */
    uint32_t ifb_enabled; /* destination selection, not a microphone trigger */
    float ifb_gain;       /* linear 0..1 */
    float duck_gain;      /* 0 interrupts, 1 overlays */
} jbs_audio_config;
typedef struct {
    float peak;
    float rms;
    uint32_t clipped_samples;
    uint32_t fresh;
} jbs_audio_meter;
typedef struct { jbs_guest_id id; const float* samples; } jbs_audio_input;
typedef struct { jbs_guest_id id; float* samples; } jbs_audio_return;
/* Admitted, TX-assigned guests only; config is reset on channel/lifecycle change.
   Default program routing is off. MIC and IFB permission bits gate processing.
   This API is trusted local control; permissions are not transport credentials. */
jbs_result jbs_audio_configure(jbs_engine*, jbs_guest_id, const jbs_audio_config*);
jbs_result jbs_audio_get(jbs_engine*, jbs_guest_id, jbs_audio_config*, jbs_audio_meter*);
jbs_result jbs_audio_program_meter(jbs_engine*, jbs_audio_meter*);
/* Process one synchronous 10 ms mono float PCM block at 48 kHz. All provided
   arrays contain exactly JBS_AUDIO_BLOCK samples per buffer; all output buffers
   must be disjoint from inputs, talkback and each other. Inputs are normalized
   finite [-1,1]. Absent sources are silent. Each ID appears at most once per
   list. Optional talkback pointer supplies a trusted, momentary operator block;
   it is never mixed into program, only enabled/permitted returns.
   Return is the unclipped program sum minus the guest's own post-fader
   contribution, with private IFB ducking and hard clipping at the final output.
   No samples/transport are retained. Not a hard real-time callback API. */
jbs_result jbs_audio_process(jbs_engine*, const jbs_audio_input*, uint32_t input_count,
                             const float* talkback, float* program,
                             const jbs_audio_return*, uint32_t return_count);
#ifdef __cplusplus
}
#endif
