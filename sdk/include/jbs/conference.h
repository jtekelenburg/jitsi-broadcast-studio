#pragma once
#include <jbs/audio.h>
#include <jbs/production.h>
#ifdef __cplusplus
extern "C" {
#endif

#define JBS_CONFERENCE_ID_CAPACITY 128u
#define JBS_CONFERENCE_PCM_FRESH_MS 100u
typedef uint64_t jbs_conference_generation;
typedef uint64_t jbs_track_handle;
typedef enum { JBS_CONF_IDLE=0, JBS_CONF_CONNECTING=1, JBS_CONF_JOINED=2, JBS_CONF_FAILED=3 } jbs_conference_state;
typedef enum { JBS_CONF_CONNECTED=0, JBS_CONF_LEFT=1, JBS_CONF_TRANSPORT_FAILED=2 } jbs_conference_event;
typedef enum { JBS_TRACK_AUDIO=0, JBS_TRACK_CAMERA=1, JBS_TRACK_SCREEN=2 } jbs_track_kind;
typedef struct {
    jbs_conference_generation generation;
    jbs_conference_state state;
    uint32_t audio_tracks;
    uint32_t video_tracks;
} jbs_conference_status;

/* Trusted transport adapter API, not network signaling or authentication.
   One conference per engine. A new generation is allocated at each begin.
   Stop, leave and failure invalidate all handles; stale callbacks are rejected.
   The transport must stop callbacks before destroying the engine. */
jbs_result jbs_conference_begin(jbs_engine*, jbs_conference_generation*);
jbs_result jbs_conference_notify(jbs_engine*, jbs_conference_generation, jbs_conference_event);
jbs_result jbs_conference_get(jbs_engine*, jbs_conference_status*);
/* The caller must verify endpoint identity and associate it with a guest.
   One endpoint, one audio and one selected video track per admitted TX guest.
   Endpoint/track IDs are opaque NUL-terminated strings, 1..127 bytes.
   Neither IDs nor handles authorize network clients. */
jbs_result jbs_conference_bind(jbs_engine*, jbs_conference_generation, jbs_guest_id,
                               const char* endpoint, const char* track_id, jbs_track_kind,
                               jbs_track_handle*);
jbs_result jbs_conference_unbind(jbs_engine*, jbs_conference_generation, jbs_track_handle);
jbs_result jbs_conference_submit_rgba(jbs_engine*, jbs_conference_generation, jbs_track_handle,
                                      const jbs_rgba_frame*, const uint8_t*, uint32_t bytes);
/* Latest-block mailbox: exactly 480 normalized mono samples, 48 kHz.
   Overwrites an unconsumed block, expires after 100 ms, consumed once.
   Adapter is responsible for jitter buffering, downmixing and resampling. */
jbs_result jbs_conference_submit_pcm(jbs_engine*, jbs_conference_generation, jbs_track_handle,
                                    const float*, uint32_t samples);
/* Call on the adapter's 10 ms clock. Return destinations must be currently
   bound and IFB-permitted. Buffers obey jbs_audio_process's disjointness contract.
   Returns are local PCM only: adapter must transmit each privately. */
jbs_result jbs_conference_mix(jbs_engine*, jbs_conference_generation,
                             const float* talkback, float* program,
                             const jbs_audio_return*, uint32_t return_count);
#ifdef __cplusplus
}
#endif
