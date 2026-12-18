#include "../core/engine_internal.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace {
constexpr size_t capacity=JBS_GUEST_MAX_RECORDS;
bool running(jbs_engine* e) { return e->state.load()==JBS_RUNNING; }
bool joined(jbs_engine* e,jbs_conference_generation g) {
    return running(e) && g && e->generation==g && e->conference_state==JBS_CONF_JOINED;
}
size_t index_of(jbs_engine* e,jbs_guest_id id) {
    for(size_t i=0;i<capacity;++i) if(id && e->guests[i].id==id) return i;
    return capacity;
}
bool eligible(const jbs_guest_info& g) { return g.id && g.channel && g.state==JBS_GUEST_ADMITTED; }
uint32_t permission(jbs_track_kind k) {
    switch(k) {
        case JBS_TRACK_AUDIO: return JBS_GUEST_MIC;
        case JBS_TRACK_CAMERA: return JBS_GUEST_CAMERA;
        case JBS_TRACK_SCREEN: return JBS_GUEST_SCREEN_SHARE;
        default: return 0;
    }
}
bool valid_id(const char* s) {
    if(!s || !*s) return false;
    for(size_t i=1;i<JBS_CONFERENCE_ID_CAPACITY;++i) if(!s[i]) return true;
    return false;
}
void clear_video(jbs_engine* e,jbs_guest_id id) {
    for(auto* slot : {&e->program,&e->preview}) {
        if(id && slot->id==id) {
            slot->frame.clear(); slot->format={}; slot->received={};
        }
    }
}
size_t track_index(jbs_engine* e,jbs_track_handle h,bool audio) {
    if(!h) return capacity;
    for(size_t i=0;i<capacity;++i) {
        auto& s=e->conference[i];
        if((audio?s.audio.handle:s.video.handle)==h) return i;
    }
    return capacity;
}
}
void jbs_conference_clear_guest_locked(jbs_engine* e,size_t i,uint32_t mask) {
    auto& s=e->conference[i];
    if(s.audio.handle && (mask&JBS_GUEST_MIC)) {
        s.audio={}; s.pcm.fill(0); s.pending=false; s.received={};
        e->audio[i].meter={}; e->audio[i].metered={};
    }
    if(s.video.handle && (mask&permission(s.video.kind))) {
        clear_video(e,e->guests[i].id); s.video={};
    }
    if(!s.audio.handle && !s.video.handle) s.endpoint={};
}
void jbs_conference_clear_locked(jbs_engine* e) {
    for(size_t i=0;i<capacity;++i)
        jbs_conference_clear_guest_locked(e,i,JBS_GUEST_MIC|JBS_GUEST_CAMERA|JBS_GUEST_SCREEN_SHARE);
    e->program_meter={}; e->program_metered={};
}
jbs_result jbs_conference_begin(jbs_engine* e,jbs_conference_generation* out) {
    if(!out) return JBS_INVALID;
    *out=0;
    if(!e) return JBS_INVALID;
    std::lock_guard lock(e->mutex);
    if(!running(e) || e->conference_state==JBS_CONF_JOINED || e->conference_state==JBS_CONF_CONNECTING) return JBS_STATE;
    if(e->generation==std::numeric_limits<jbs_conference_generation>::max()) return JBS_CAPACITY;
    jbs_conference_clear_locked(e);
    e->conference_state=JBS_CONF_CONNECTING;
    *out=++e->generation;
    return JBS_OK;
}
jbs_result jbs_conference_notify(jbs_engine* e,jbs_conference_generation g,jbs_conference_event event) {
    if(!e || !g) return JBS_INVALID;
    std::lock_guard lock(e->mutex);
    if(!running(e) || e->generation!=g ||
        (e->conference_state!=JBS_CONF_CONNECTING && e->conference_state!=JBS_CONF_JOINED)) return JBS_STATE;
    switch(event) {
        case JBS_CONF_CONNECTED:
            if(e->conference_state!=JBS_CONF_CONNECTING) return JBS_STATE;
            e->conference_state=JBS_CONF_JOINED; break;
        case JBS_CONF_LEFT:
        case JBS_CONF_TRANSPORT_FAILED:
            jbs_conference_clear_locked(e);
            e->conference_state=event==JBS_CONF_LEFT?JBS_CONF_IDLE:JBS_CONF_FAILED;
            break;
        default: return JBS_INVALID;
    }
    return JBS_OK;
}
jbs_result jbs_conference_get(jbs_engine* e,jbs_conference_status* out) {
    if(!e || !out) return JBS_INVALID;
    std::lock_guard lock(e->mutex);
    if(!running(e)) return JBS_STATE;
    *out={e->generation,e->conference_state,0,0};
    for(auto& s:e->conference) {
        if(s.audio.handle) ++out->audio_tracks;
        if(s.video.handle) ++out->video_tracks;
    }
    return JBS_OK;
}
jbs_result jbs_conference_bind(jbs_engine* e,jbs_conference_generation g,jbs_guest_id id,
                               const char* endpoint,const char* track_id,jbs_track_kind kind,jbs_track_handle* out) {
    if(!out) return JBS_INVALID;
    *out=0;
    if(!e || !id || !valid_id(endpoint) || !valid_id(track_id) || !permission(kind)) return JBS_INVALID;
    std::lock_guard lock(e->mutex);
    if(!joined(e,g)) return JBS_STATE;
    auto i=index_of(e,id);
    if(i==capacity) return JBS_NOT_FOUND;
    if(!eligible(e->guests[i]) || !(e->guests[i].permissions&permission(kind))) return JBS_STATE;
    auto& slot=e->conference[i];
    auto& target=kind==JBS_TRACK_AUDIO?slot.audio:slot.video;
    if(target.handle || (slot.endpoint[0] && std::strcmp(slot.endpoint.data(),endpoint))) return JBS_CONFLICT;
    auto& other=kind==JBS_TRACK_AUDIO?slot.video:slot.audio;
    if(other.handle && !std::strcmp(other.id.data(),track_id)) return JBS_CONFLICT;
    for(size_t k=0;k<capacity;++k) {
        if(k!=i && !std::strcmp(e->conference[k].endpoint.data(),endpoint)) return JBS_CONFLICT;
    }
    if(e->next_track==std::numeric_limits<jbs_track_handle>::max()) return JBS_CAPACITY;
    std::strcpy(slot.endpoint.data(),endpoint);
    if(kind!=JBS_TRACK_AUDIO) clear_video(e,id);
    target.kind=kind;
    std::strcpy(target.id.data(),track_id);
    *out=target.handle=e->next_track++;
    return JBS_OK;
}
jbs_result jbs_conference_unbind(jbs_engine* e,jbs_conference_generation g,jbs_track_handle h) {
    if(!e || !h) return JBS_INVALID;
    std::lock_guard lock(e->mutex);
    if(!joined(e,g)) return JBS_STATE;
    auto i=track_index(e,h,true);
    if(i!=capacity) { jbs_conference_clear_guest_locked(e,i,JBS_GUEST_MIC); return JBS_OK; }
    i=track_index(e,h,false);
    if(i==capacity) return JBS_NOT_FOUND;
    jbs_conference_clear_guest_locked(e,i,permission(e->conference[i].video.kind));
    return JBS_OK;
}
jbs_result jbs_conference_submit_rgba(jbs_engine* e,jbs_conference_generation g,jbs_track_handle h,
                                      const jbs_rgba_frame* fmt,const uint8_t* data,uint32_t bytes) {
    if(!e || !h) return JBS_INVALID;
    std::lock_guard lock(e->mutex);
    if(!joined(e,g)) return JBS_STATE;
    auto i=track_index(e,h,false);
    if(i==capacity) return JBS_NOT_FOUND;
    const auto& guest=e->guests[i];
    if(!eligible(guest) || !(guest.permissions&permission(e->conference[i].video.kind))) return JBS_STATE;
    return jbs_production_submit_rgba_locked(e,guest.id,fmt,data,bytes);
}
jbs_result jbs_conference_submit_pcm(jbs_engine* e,jbs_conference_generation g,jbs_track_handle h,
                                    const float* data,uint32_t count) {
    if(!e || !h || !data || count!=JBS_AUDIO_BLOCK) return JBS_INVALID;
    for(uint32_t j=0;j<count;++j) if(!std::isfinite(data[j]) || std::abs(data[j])>1.0f) return JBS_INVALID;
    std::lock_guard lock(e->mutex);
    if(!joined(e,g)) return JBS_STATE;
    auto i=track_index(e,h,true);
    if(i==capacity) return JBS_NOT_FOUND;
    if(!eligible(e->guests[i]) || !(e->guests[i].permissions&JBS_GUEST_MIC)) return JBS_STATE;
    auto& s=e->conference[i];
    std::copy_n(data,count,s.pcm.begin());
    s.pending=true; s.received=std::chrono::steady_clock::now();
    return JBS_OK;
}
jbs_result jbs_conference_mix(jbs_engine* e,jbs_conference_generation g,const float* talkback,
                             float* program,const jbs_audio_return* returns,uint32_t count) {
    if(!e || !program || count>capacity || (!returns && count)) return JBS_INVALID;
    std::lock_guard lock(e->mutex);
    if(!joined(e,g)) return JBS_STATE;
    for(uint32_t k=0;k<count;++k) {
        auto i=index_of(e,returns[k].id);
        if(i==capacity || !eligible(e->guests[i]) || !e->conference[i].endpoint[0] ||
           !(e->guests[i].permissions&JBS_GUEST_IFB)) return JBS_STATE;
    }
    std::array<jbs_audio_input,capacity> inputs{};
    uint32_t n=0;
    auto now=std::chrono::steady_clock::now();
    for(size_t i=0;i<capacity;++i) {
        auto& s=e->conference[i];
        if(s.pending && s.audio.handle && eligible(e->guests[i]) &&
           (e->guests[i].permissions&JBS_GUEST_MIC) &&
           now-s.received<std::chrono::milliseconds(JBS_CONFERENCE_PCM_FRESH_MS))
            inputs[n++]={e->guests[i].id,s.pcm.data()};
    }
    auto result=jbs_audio_process_locked(e,inputs.data(),n,talkback,program,returns,count);
    if(result==JBS_OK) for(auto& s:e->conference) s.pending=false;
    return result;
}
