#include "../core/engine_internal.hpp"
#include <algorithm>
#include <cmath>
#include <array>

namespace {
constexpr size_t slots=JBS_GUEST_MAX_RECORDS;
constexpr size_t block=JBS_AUDIO_BLOCK;
size_t index_of(jbs_engine* e,jbs_guest_id id) {
    if (!id) return slots;
    for (size_t i=0;i<slots;++i) if(e->guests[i].id==id) return i;
    return slots;
}
bool eligible(const jbs_guest_info& g) { return g.id && g.channel && g.state==JBS_GUEST_ADMITTED; }
bool running(jbs_engine* e) { return e->state.load()==JBS_RUNNING; }
bool unit(float v) { return std::isfinite(v) && v>=0 && v<=1; }
bool valid_config(const jbs_audio_config& c) {
    return c.program_enabled<=1 && c.muted<=1 && c.ifb_enabled<=1 &&
        unit(c.gain) && unit(c.ifb_gain) && unit(c.duck_gain);
}
bool valid_samples(const float* ptr) {
    if(!ptr) return false;
    for(size_t j=0;j<block;++j) if(!std::isfinite(ptr[j]) || std::abs(ptr[j])>1.0f) return false;
    return true;
}
jbs_audio_meter meter(const jbs_audio_meter& m,std::chrono::steady_clock::time_point t) {
    if(!m.fresh || std::chrono::steady_clock::now()-t>=std::chrono::milliseconds(JBS_AUDIO_METER_FRESH_MS)) return {};
    return m;
}
float clip(double x) { return static_cast<float>(std::clamp(x,-1.0,1.0)); }
}
jbs_result jbs_audio_configure(jbs_engine* e,jbs_guest_id id,const jbs_audio_config* c) {
    if(!e || !id || !c || !valid_config(*c)) return JBS_INVALID;
    std::lock_guard lock(e->mutex);
    if(!running(e)) return JBS_STATE;
    const auto i=index_of(e,id);
    if(i==slots) return JBS_NOT_FOUND;
    const auto& g=e->guests[i];
    if(!eligible(g)) return JBS_STATE;
    if((c->program_enabled && !(g.permissions&JBS_GUEST_MIC)) ||
       (c->ifb_enabled && !(g.permissions&JBS_GUEST_IFB))) return JBS_STATE;
    auto& a=e->audio[i];
    a.config=*c; a.meter={}; a.metered={};
    if(!c->ifb_enabled) a.envelope=1.0f;
    return JBS_OK;
}
jbs_result jbs_audio_get(jbs_engine* e,jbs_guest_id id,jbs_audio_config* c,jbs_audio_meter* m) {
    if(!e || !id || !c || !m) return JBS_INVALID;
    std::lock_guard lock(e->mutex);
    if(!running(e)) return JBS_STATE;
    const auto i=index_of(e,id);
    if(i==slots) return JBS_NOT_FOUND;
    if(!eligible(e->guests[i])) return JBS_STATE;
    *c=e->audio[i].config;
    *m=meter(e->audio[i].meter,e->audio[i].metered);
    return JBS_OK;
}
jbs_result jbs_audio_program_meter(jbs_engine* e,jbs_audio_meter* m) {
    if(!e || !m) return JBS_INVALID;
    std::lock_guard lock(e->mutex);
    if(!running(e)) return JBS_STATE;
    *m=meter(e->program_meter,e->program_metered);
    return JBS_OK;
}
jbs_result jbs_audio_process(jbs_engine* e,const jbs_audio_input* inputs,uint32_t ni,
                             const float* talkback,float* program,const jbs_audio_return* returns,uint32_t nr) {
    if (!e) return JBS_INVALID;
    std::lock_guard lock(e->mutex);
    return jbs_audio_process_locked(e,inputs,ni,talkback,program,returns,nr);
}
jbs_result jbs_audio_process_locked(jbs_engine* e,const jbs_audio_input* inputs,uint32_t ni,
                             const float* talkback,float* program,const jbs_audio_return* returns,uint32_t nr) {
    if(!e || !program || ni>slots || nr>slots || (!inputs && ni) || (!returns && nr) ||
       (talkback && !valid_samples(talkback))) return JBS_INVALID;
    if(!running(e)) return JBS_STATE;
    std::array<const float*,slots> src{};
    std::array<float*,slots> dst{};
    for(size_t k=0;k<ni;++k) {
        auto i=index_of(e,inputs[k].id);
        if(i==slots || !eligible(e->guests[i])) return JBS_STATE;
        if(src[i] || !valid_samples(inputs[k].samples)) return JBS_INVALID;
        src[i]=inputs[k].samples;
    }
    for(size_t k=0;k<nr;++k) {
        auto i=index_of(e,returns[k].id);
        if(i==slots || !eligible(e->guests[i])) return JBS_STATE;
        if(dst[i] || !returns[k].samples) return JBS_INVALID;
        dst[i]=returns[k].samples;
    }
    std::array<double,block> sum{};
    std::array<float,slots> contribution{};
    const auto now=std::chrono::steady_clock::now();
    for(size_t i=0;i<slots;++i) {
        auto& a=e->audio[i]; const auto& g=e->guests[i];
        if(!eligible(g)) continue;
        double square=0; float peak=0;
        if(src[i] && !a.config.muted && (g.permissions & JBS_GUEST_MIC)) {
            const float gain=a.config.gain;
            for(size_t j=0;j<block;++j) {
                const float v=src[i][j]*gain;
                peak=std::max(peak,std::abs(v)); square+=double(v)*v;
                if(a.config.program_enabled) sum[j]+=v;
            }
            if(a.config.program_enabled) contribution[i]=gain;
        }
        a.meter={peak,static_cast<float>(std::sqrt(square/block)),0,1};
        a.metered=now;
    }
    double square=0; float peak=0; uint32_t clipped=0;
    for(size_t j=0;j<block;++j) {
        if(std::abs(sum[j])>1.0) ++clipped;
        const float v=clip(sum[j]); program[j]=v;
        peak=std::max(peak,std::abs(v)); square+=double(v)*v;
    }
    e->program_meter={peak,static_cast<float>(std::sqrt(square/block)),clipped,1};
    e->program_metered=now;
    for(size_t i=0;i<slots;++i) {
        auto& a=e->audio[i]; const auto& g=e->guests[i];
        if(!dst[i]) { a.envelope=1.0f; continue; }
        const bool permitted=a.config.ifb_enabled && (g.permissions&JBS_GUEST_IFB);
        const bool active=permitted && talkback;
        const float target=active?a.config.duck_gain:1.0f;
        // One-block linear attack, 25-block time-constant release.
        const float end=active?target:(permitted?a.envelope+(target-a.envelope)/25.0f:1.0f);
        const float start=permitted?a.envelope:1.0f;
        for(size_t j=0;j<block;++j) {
            const double own=src[i]?double(src[i][j]*contribution[i]):0.0;
            const float env=start+(end-start)*static_cast<float>(j+1)/block;
            const double private_voice=active?double(talkback[j])*a.config.ifb_gain:0.0;
            dst[i][j]=clip((sum[j]-own)*env+private_voice);
        }
        a.envelope=end;
    }
    return JBS_OK;
}
