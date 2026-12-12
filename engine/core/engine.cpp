#include <jbs/engine.h>
#include <atomic>
#include <new>
struct jbs_engine {
    uint32_t max_channels;
    std::atomic<jbs_state> state{JBS_STOPPED};
};
jbs_result jbs_engine_create(const jbs_config* c, jbs_engine** out) {
    if (!out) return JBS_INVALID;
    *out = nullptr;
    if (!c || c->struct_size < sizeof(jbs_config) || !c->max_channels || c->max_channels > 512) return JBS_INVALID;
    auto* e = new (std::nothrow) jbs_engine{c->max_channels};
    if (!e) return JBS_ERROR;
    *out = e;
    return JBS_OK;
}
void jbs_engine_destroy(jbs_engine* e) { delete e; }
jbs_result jbs_engine_start(jbs_engine* e) {
    if (!e) return JBS_INVALID;
    auto expected = JBS_STOPPED;
    return e->state.compare_exchange_strong(expected,JBS_RUNNING) ? JBS_OK : JBS_STATE;
}
jbs_result jbs_engine_stop(jbs_engine* e) {
    if (!e) return JBS_INVALID;
    auto expected = JBS_RUNNING;
    return e->state.compare_exchange_strong(expected,JBS_STOPPED) ? JBS_OK : JBS_STATE;
}
jbs_state jbs_engine_state(const jbs_engine* e) { return e ? e->state.load() : JBS_STOPPED; }
