#include "../core/engine_internal.hpp"
#include <algorithm>
#include <cstring>
#include <limits>

namespace {
constexpr uint32_t allowed_permissions = JBS_GUEST_MIC | JBS_GUEST_CAMERA |
    JBS_GUEST_SCREEN_SHARE | JBS_GUEST_IFB | JBS_GUEST_TALKBACK | JBS_GUEST_RETURN_VIDEO;
jbs_guest_info* find(jbs_engine* e, jbs_guest_id id) {
    if (!id) return nullptr;
    auto it = std::find_if(e->guests.begin(), e->guests.end(), [id](auto& g){ return g.id == id; });
    return it == e->guests.end() ? nullptr : &*it;
}
bool running(jbs_engine* e) { return e->state.load() == JBS_RUNNING; }
}

jbs_result jbs_guest_create(jbs_engine* e, const char* name, jbs_guest_id* out) {
    if (!out) return JBS_INVALID;
    *out = 0;
    if (!e || !name) return JBS_INVALID;
    size_t len=0;
    while (len < JBS_GUEST_NAME_CAPACITY && name[len]) ++len;
    if (!len || len == JBS_GUEST_NAME_CAPACITY) return JBS_INVALID;
    std::lock_guard lock(e->mutex);
    if (!running(e)) return JBS_STATE;
    auto it = std::find_if(e->guests.begin(), e->guests.end(), [](auto& g){ return !g.id; });
    if (it == e->guests.end() || e->next_guest_id == std::numeric_limits<jbs_guest_id>::max()) return JBS_CAPACITY;
    *it = {};
    e->audio[static_cast<size_t>(it-e->guests.begin())]={};
    it->id = e->next_guest_id++;
    it->state = JBS_GUEST_INVITED;
    std::memcpy(it->display_name, name, len);
    *out = it->id;
    return JBS_OK;
}

jbs_result jbs_guest_transition(jbs_engine* e, jbs_guest_id id, jbs_guest_event event) {
    if (!e || !id) return JBS_INVALID;
    std::lock_guard lock(e->mutex);
    if (!running(e)) return JBS_STATE;
    auto* g = find(e,id);
    if (!g) return JBS_NOT_FOUND;
    // Deliberate on-program changes require an explicit cut or clear first.
    if (e->program.id==id && (event==JBS_GUEST_RETURN_TO_GREEN_ROOM || event==JBS_GUEST_REJECT)) return JBS_CONFLICT;
    switch (event) {
        case JBS_GUEST_ARRIVE:
            if (g->state != JBS_GUEST_INVITED && g->state != JBS_GUEST_DISCONNECTED) return JBS_STATE;
            g->state = JBS_GUEST_GREEN_ROOM; break;
        case JBS_GUEST_ADMIT:
            if (g->state != JBS_GUEST_GREEN_ROOM) return JBS_STATE;
            g->state = JBS_GUEST_ADMITTED; break;
        case JBS_GUEST_RETURN_TO_GREEN_ROOM:
            if (g->state != JBS_GUEST_ADMITTED) return JBS_STATE;
            g->state = JBS_GUEST_GREEN_ROOM; break;
        case JBS_GUEST_DISCONNECT:
            if (g->state != JBS_GUEST_GREEN_ROOM && g->state != JBS_GUEST_ADMITTED) return JBS_STATE;
            g->state = JBS_GUEST_DISCONNECTED; break;
        case JBS_GUEST_REJECT:
            if (g->state == JBS_GUEST_REJECTED) return JBS_STATE;
            g->state = JBS_GUEST_REJECTED; break;
        default: return JBS_INVALID;
    }
    if (g->state != JBS_GUEST_ADMITTED) {
        jbs_conference_clear_guest_locked(e,static_cast<size_t>(g-e->guests.data()),JBS_GUEST_MIC|JBS_GUEST_CAMERA|JBS_GUEST_SCREEN_SHARE);
        g->channel=0;
        e->audio[static_cast<size_t>(g-e->guests.data())]={};
        if (e->program.id==id) e->program={};
        if (e->preview.id==id) e->preview={};
    }
    e->invitations[static_cast<size_t>(g - e->guests.data())] = {};
    return JBS_OK;
}

jbs_result jbs_guest_assign_channel(jbs_engine* e, jbs_guest_id id, uint32_t channel) {
    if (!e || !id || channel > e->max_channels) return JBS_INVALID;
    std::lock_guard lock(e->mutex);
    if (!running(e)) return JBS_STATE;
    auto* g = find(e,id);
    if (!g) return JBS_NOT_FOUND;
    if (g->state != JBS_GUEST_ADMITTED) return JBS_STATE;
    if (channel && std::any_of(e->guests.begin(), e->guests.end(), [=](auto& other){
        return other.id && other.id != id && other.channel == channel;
    })) return JBS_CONFLICT;
    if (g->channel!=channel) {
        if (e->program.id==id) return JBS_CONFLICT;
        jbs_conference_clear_guest_locked(e,static_cast<size_t>(g-e->guests.data()),JBS_GUEST_MIC|JBS_GUEST_CAMERA|JBS_GUEST_SCREEN_SHARE);
        if (e->preview.id==id) e->preview={};
        e->audio[static_cast<size_t>(g-e->guests.data())]={};
    }
    g->channel = channel;
    return JBS_OK;
}

jbs_result jbs_guest_set_permissions(jbs_engine* e, jbs_guest_id id, uint32_t permissions) {
    if (!e || !id || (permissions & ~allowed_permissions)) return JBS_INVALID;
    std::lock_guard lock(e->mutex);
    if (!running(e)) return JBS_STATE;
    auto* g = find(e,id);
    if (!g) return JBS_NOT_FOUND;
    if (g->state == JBS_GUEST_REJECTED) return JBS_STATE;
    if (g->permissions != permissions) {
        auto& a=e->audio[static_cast<size_t>(g-e->guests.data())];
        if (!(permissions & JBS_GUEST_MIC)) { a.config.program_enabled=0; a.meter={}; a.metered={}; }
        if (!(permissions & JBS_GUEST_IFB)) { a.config.ifb_enabled=0; a.envelope=1.0f; }
    }
    jbs_conference_clear_guest_locked(e,static_cast<size_t>(g-e->guests.data()),g->permissions & ~permissions);
    g->permissions = permissions;
    return JBS_OK;
}
jbs_result jbs_guest_get(jbs_engine* e, jbs_guest_id id, jbs_guest_info* out) {
    if (!e || !id || !out) return JBS_INVALID;
    std::lock_guard lock(e->mutex);
    if (!running(e)) return JBS_STATE;
    auto* g = find(e,id);
    if (!g) return JBS_NOT_FOUND;
    *out = *g;
    return JBS_OK;
}
jbs_result jbs_guest_list(jbs_engine* e, jbs_guest_info* out, uint32_t capacity, uint32_t* count) {
    if (!e || !count || (!out && capacity)) return JBS_INVALID;
    *count = 0;
    std::lock_guard lock(e->mutex);
    if (!running(e)) return JBS_STATE;
    for (auto& g : e->guests) if (g.id) ++*count;
    if (!out && !capacity) return JBS_OK;
    if (capacity < *count) return JBS_CAPACITY;
    for (auto& g : e->guests) if (g.id) *out++ = g;
    return JBS_OK;
}
jbs_result jbs_guest_remove(jbs_engine* e, jbs_guest_id id) {
    if (!e || !id) return JBS_INVALID;
    std::lock_guard lock(e->mutex);
    if (!running(e)) return JBS_STATE;
    auto* g = find(e,id);
    if (!g) return JBS_NOT_FOUND;
    if (e->program.id==id) return JBS_CONFLICT;
    e->invitations[static_cast<size_t>(g - e->guests.data())] = {};
    if (e->preview.id==id) e->preview={};
    e->audio[static_cast<size_t>(g-e->guests.data())]={};
    jbs_conference_clear_guest_locked(e,static_cast<size_t>(g-e->guests.data()),JBS_GUEST_MIC|JBS_GUEST_CAMERA|JBS_GUEST_SCREEN_SHARE);
    *g = {};
    return JBS_OK;
}
