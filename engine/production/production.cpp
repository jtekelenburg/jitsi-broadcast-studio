#include "../core/engine_internal.hpp"
#include <algorithm>
#include <cstring>
#include <utility>

namespace {
bool running(jbs_engine* e) { return e->state.load()==JBS_RUNNING; }
bool selectable(jbs_engine* e,jbs_guest_id id) {
    return id && std::any_of(e->guests.begin(),e->guests.end(),[id](const auto& g){
        return g.id==id && g.state==JBS_GUEST_ADMITTED && g.channel;
    });
}
bool fresh(const jbs_video_slot& s) {
    return s.id && !s.frame.empty() &&
        std::chrono::steady_clock::now()-s.received <
        std::chrono::milliseconds(JBS_VIDEO_FRESHNESS_MS);
}
}

jbs_result jbs_production_get(jbs_engine* e,jbs_production_state* out) {
    if (!e || !out) return JBS_INVALID;
    std::lock_guard lock(e->mutex);
    if (!running(e)) return JBS_STATE;
    *out={e->program.id,e->preview.id,uint32_t(fresh(e->program)),uint32_t(fresh(e->preview))};
    return JBS_OK;
}
jbs_result jbs_production_select_preview(jbs_engine* e,jbs_guest_id id) {
    if (!e) return JBS_INVALID;
    std::lock_guard lock(e->mutex);
    if (!running(e)) return JBS_STATE;
    if (!id) { e->preview={}; return JBS_OK; }
    if (!selectable(e,id)) return JBS_STATE;
    if (e->program.id==id) return JBS_CONFLICT;
    if (e->preview.id!=id) { e->preview={}; e->preview.id=id; }
    return JBS_OK;
}
jbs_result jbs_production_cut(jbs_engine* e) {
    if (!e) return JBS_INVALID;
    std::lock_guard lock(e->mutex);
    if (!running(e) || !selectable(e,e->preview.id) || !fresh(e->preview)) return JBS_STATE;
    std::swap(e->program,e->preview);
    return JBS_OK;
}
jbs_result jbs_production_clear_program(jbs_engine* e) {
    if (!e) return JBS_INVALID;
    std::lock_guard lock(e->mutex);
    if (!running(e)) return JBS_STATE;
    e->program={};
    return JBS_OK;
}
jbs_result jbs_production_submit_rgba(jbs_engine* e,jbs_guest_id id,
                                    const jbs_rgba_frame* fmt,const uint8_t* data,uint32_t bytes) {
    if (!e) return JBS_INVALID;
    std::lock_guard lock(e->mutex);
    return jbs_production_submit_rgba_locked(e,id,fmt,data,bytes);
}
jbs_result jbs_production_submit_rgba_locked(jbs_engine* e,jbs_guest_id id,
                                    const jbs_rgba_frame* fmt,const uint8_t* data,uint32_t bytes) {
    if (!e || !id || !fmt || !data || !fmt->width || !fmt->height ||
        fmt->width>JBS_VIDEO_MAX_WIDTH || fmt->height>JBS_VIDEO_MAX_HEIGHT ||
        fmt->stride!=fmt->width*4u || bytes!=fmt->stride*fmt->height) return JBS_INVALID;
    if (!running(e) || !selectable(e,id)) return JBS_STATE;
    auto* slot=e->program.id==id? &e->program:e->preview.id==id? &e->preview:nullptr;
    if (!slot) return JBS_STATE;
    try {
        slot->frame.assign(data,data+bytes);
    } catch (...) {
        return JBS_ERROR;
    }
    slot->format=*fmt;
    slot->received=std::chrono::steady_clock::now();
    return JBS_OK;
}
jbs_result jbs_production_read_rgba(jbs_engine* e,jbs_video_bus bus,jbs_rgba_frame* fmt,
                                  uint8_t* buffer,uint32_t capacity,uint32_t* required) {
    if (!e || !fmt || !required || (!buffer && capacity) ||
        (bus!=JBS_PROGRAM && bus!=JBS_PREVIEW)) return JBS_INVALID;
    *required=0; *fmt={};
    std::lock_guard lock(e->mutex);
    if (!running(e)) return JBS_STATE;
    const auto& slot=bus==JBS_PROGRAM?e->program:e->preview;
    if (!fresh(slot)) return JBS_STATE;
    *required=static_cast<uint32_t>(slot.frame.size());
    *fmt=slot.format;
    if (!buffer && !capacity) return JBS_OK;
    if (capacity<*required) return JBS_CAPACITY;
    std::memcpy(buffer,slot.frame.data(),*required);
    return JBS_OK;
}
