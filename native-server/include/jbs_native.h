#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef _WIN32
#define JBS_API __declspec(dllexport)
#else
#define JBS_API __attribute__((visibility("default")))
#endif
#ifdef __cplusplus
extern "C" {
#endif
typedef void* jbs_engine;
enum { JBS_OK=0,JBS_INVALID=-1,JBS_NOT_FOUND=-2,JBS_OFFLINE=-3,JBS_CONFLICT=-4 };
/* Fixed format: RGB24, 30 fps, PCM signed 16-bit stereo at 48000 Hz.
 * Receiver adapter may rescale/resample before callbacks. All calls thread-safe
 * except destruction, which requires that receiver callbacks have stopped. */
JBS_API jbs_engine jbs_create(int width,int height);
JBS_API void jbs_destroy(jbs_engine e);
JBS_API int jbs_add(jbs_engine e,const char* id);
JBS_API int jbs_remove(jbs_engine e,const char* id);
JBS_API int jbs_video(jbs_engine e,const char* id,const uint8_t* rgb,size_t bytes);
JBS_API int jbs_audio(jbs_engine e,const char* id,const int16_t* pcm,size_t stereo_frames);
JBS_API int jbs_preview(jbs_engine e,const char* id);
JBS_API int jbs_cut(jbs_engine e);
JBS_API int jbs_mix(jbs_engine e,const char* id,float gain,int muted);
JBS_API int jbs_live(jbs_engine e,const char* id);
JBS_API int jbs_clear_preview(jbs_engine e);
/* Tab-free identifier list with newline separators; returns bytes required including NUL. */
JBS_API size_t jbs_sources(jbs_engine e,char* buffer,size_t capacity);
/* A 30Hz clock calls tick once. Source selectors: "program", "preview", or source ID.
 * reads are non-consuming, allowing independent sinks and monitoring. */
JBS_API int jbs_tick(jbs_engine e);
JBS_API int jbs_read_video(jbs_engine e,const char* selector,uint8_t* rgb,size_t bytes);
JBS_API int jbs_read_audio(jbs_engine e,const char* selector,int16_t* pcm,size_t stereo_frames);
/* Receiver plugin ABI (implemented by native Jitsi/XMPP/Jingle/WebRTC adapter,
 * NOT shipped here). Library exports jbs_receiver_start_v1 and jbs_receiver_stop_v1.
 * The engine is supplied with the exact function pointers below; no global symbol
 * lookup is required. Stop must synchronously join every callback thread. */
typedef struct jbs_receiver_host_v1 {
 uint32_t abi_version; jbs_engine engine; int width,height;
 int (*add)(jbs_engine,const char*);
 int (*remove)(jbs_engine,const char*);
 int (*video)(jbs_engine,const char*,const uint8_t*,size_t);
 int (*audio)(jbs_engine,const char*,const int16_t*,size_t);
} jbs_receiver_host_v1;
typedef void* (*jbs_receiver_start_fn)(const jbs_receiver_host_v1*,const char* config_json);
typedef void (*jbs_receiver_stop_fn)(void* receiver);
#ifdef __cplusplus
}
#endif
