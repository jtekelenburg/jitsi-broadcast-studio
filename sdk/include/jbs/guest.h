#pragma once
#include <jbs/engine.h>
#ifdef __cplusplus
extern "C" {
#endif

#define JBS_GUEST_NAME_CAPACITY 96
#define JBS_GUEST_MAX_RECORDS 512
typedef uint64_t jbs_guest_id;
typedef enum {
    JBS_GUEST_INVITED=0, JBS_GUEST_GREEN_ROOM=1, JBS_GUEST_ADMITTED=2,
    JBS_GUEST_DISCONNECTED=3, JBS_GUEST_REJECTED=4
} jbs_guest_state;
typedef enum {
    JBS_GUEST_ARRIVE=0, JBS_GUEST_ADMIT=1, JBS_GUEST_RETURN_TO_GREEN_ROOM=2,
    JBS_GUEST_DISCONNECT=3, JBS_GUEST_REJECT=4
} jbs_guest_event;
enum {
    JBS_GUEST_MIC=1u, JBS_GUEST_CAMERA=2u, JBS_GUEST_SCREEN_SHARE=4u,
    JBS_GUEST_IFB=8u, JBS_GUEST_TALKBACK=16u, JBS_GUEST_RETURN_VIDEO=32u
};
typedef struct {
    jbs_guest_id id;
    jbs_guest_state state;
    uint32_t channel; /* zero = unassigned; otherwise 1..max_channels */
    uint32_t permissions; /* media policy; enforced by conference adapter, not authentication */
    char display_name[JBS_GUEST_NAME_CAPACITY];
} jbs_guest_info;

/* Trusted operator API. IDs are not authentication credentials.
   All functions require a running engine. Stop clears guest records.
   Display names are NUL-terminated, at most 95 UTF-8 bytes.
   The caller must keep the engine alive during all calls. */
jbs_result jbs_guest_create(jbs_engine*, const char* display_name, jbs_guest_id*);
jbs_result jbs_guest_transition(jbs_engine*, jbs_guest_id, jbs_guest_event);
jbs_result jbs_guest_assign_channel(jbs_engine*, jbs_guest_id, uint32_t channel);
jbs_result jbs_guest_set_permissions(jbs_engine*, jbs_guest_id, uint32_t permissions);
jbs_result jbs_guest_get(jbs_engine*, jbs_guest_id, jbs_guest_info*);
/* If capacity is insufficient, returns JBS_CAPACITY and sets count to required size.
   A null output with capacity zero may be used to query count. */
jbs_result jbs_guest_list(jbs_engine*, jbs_guest_info* out, uint32_t capacity, uint32_t* count);
jbs_result jbs_guest_remove(jbs_engine*, jbs_guest_id);
#ifdef __cplusplus
}
#endif
