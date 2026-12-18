#include "engine_internal.hpp"
#include <new>
jbs_result jbs_engine_create(const jbs_config* c, jbs_engine** out) {
    if (!out) return JBS_INVALID;
    *out = nullptr;
    if (!c || c->struct_size < sizeof(jbs_config) || !c->max_channels || c->max_channels > 512) return JBS_INVALID;
    auto* e = new (std::nothrow) jbs_engine(c->max_channels);
    if (!e) return JBS_ERROR;
    *out = e;
    return JBS_OK;
}
void jbs_engine_destroy(jbs_engine* e) { delete e; }
jbs_result jbs_engine_start(jbs_engine* e) {
    if (!e) return JBS_INVALID;
    std::lock_guard lock(e->mutex);
    if (e->state.load() != JBS_STOPPED) return JBS_STATE;
    e->state.store(JBS_RUNNING);
    return JBS_OK;
}
jbs_result jbs_engine_stop(jbs_engine* e) {
    if (!e) return JBS_INVALID;
    std::lock_guard lock(e->mutex);
    if (e->state.load() != JBS_RUNNING) return JBS_STATE;
    jbs_conference_clear_locked(e);
    e->conference_state=JBS_CONF_IDLE;
    e->guests.fill({});
    e->invitations.fill({});
    e->program={};
    e->preview={};
    e->audio.fill({});
    e->program_meter={};
    e->program_metered={};
    e->state.store(JBS_STOPPED);
    return JBS_OK;
}
jbs_state jbs_engine_state(const jbs_engine* e) { return e ? e->state.load() : JBS_STOPPED; }
