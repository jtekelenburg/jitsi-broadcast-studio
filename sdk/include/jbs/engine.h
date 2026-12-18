#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct jbs_engine jbs_engine;
typedef enum { JBS_OK=0, JBS_INVALID=1, JBS_STATE=2, JBS_ERROR=3, JBS_NOT_FOUND=4, JBS_CAPACITY=5, JBS_CONFLICT=6 } jbs_result;
typedef enum { JBS_STOPPED=0, JBS_RUNNING=1 } jbs_state;
typedef struct { uint32_t struct_size; uint32_t max_channels; } jbs_config;
jbs_result jbs_engine_create(const jbs_config*, jbs_engine**);
void jbs_engine_destroy(jbs_engine*);
jbs_result jbs_engine_start(jbs_engine*);
jbs_result jbs_engine_stop(jbs_engine*);
jbs_state jbs_engine_state(const jbs_engine*);
#ifdef __cplusplus
}
#endif
