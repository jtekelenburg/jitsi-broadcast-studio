#pragma once
#include <jbs/guest.h>
#ifdef __cplusplus
extern "C" {
#endif
#define JBS_VIDEO_MAX_WIDTH 3840u
#define JBS_VIDEO_MAX_HEIGHT 2160u
#define JBS_VIDEO_FRESHNESS_MS 2000u
typedef enum { JBS_PROGRAM=0, JBS_PREVIEW=1 } jbs_video_bus;
typedef struct {
    jbs_guest_id program_id;
    jbs_guest_id preview_id;
    uint32_t program_has_frame;
    uint32_t preview_has_frame;
} jbs_production_state;
typedef struct {
    uint32_t width;
    uint32_t height;
    uint32_t stride; /* tightly packed RGBA8: width * 4 */
} jbs_rgba_frame;

/* CPU frame-routing foundation, not a physical output or Jitsi receiver.
   Only admitted guests with nonzero TX channels are selectable. ID zero
   clears preview. Cut requires a fresh preview frame and swaps the buses.
   Clear explicitly removes program output (no generated black frame). */
jbs_result jbs_production_get(jbs_engine*, jbs_production_state*);
jbs_result jbs_production_select_preview(jbs_engine*, jbs_guest_id);
jbs_result jbs_production_cut(jbs_engine*);
jbs_result jbs_production_clear_program(jbs_engine*);
/* Trusted source adapter supplies decoded RGBA8 frames. Only the two selected
   sources retain frames. Unselected sources return JBS_STATE. Caller owns data.
   Frame bytes must equal width*height*4. */
jbs_result jbs_production_submit_rgba(jbs_engine*, jbs_guest_id,
                                    const jbs_rgba_frame*, const uint8_t*, uint32_t bytes);
/* Copy the latest fresh frame. A null buffer with capacity zero queries size;
   if too small, return JBS_CAPACITY and required bytes. Frame may change
   between calls. A missing/stale frame yields JBS_STATE (no stale output).
   All API calls require a running engine. */
jbs_result jbs_production_read_rgba(jbs_engine*, jbs_video_bus, jbs_rgba_frame*,
                                  uint8_t* buffer, uint32_t capacity, uint32_t* required);
#ifdef __cplusplus
}
#endif
