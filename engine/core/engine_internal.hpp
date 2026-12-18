#pragma once
#include <jbs/guest.h>
#include <jbs/production.h>
#include <jbs/audio.h>
#include <jbs/conference.h>
#include <array>
#include <atomic>
#include <mutex>
#include <chrono>
#include <vector>

struct jbs_video_slot {
    jbs_guest_id id{};
    jbs_rgba_frame format{};
    std::vector<uint8_t> frame;
    std::chrono::steady_clock::time_point received{};
};

struct jbs_audio_slot {
    jbs_audio_config config{0,0,1.0f,0,1.0f,0.12589254f};
    jbs_audio_meter meter{};
    std::chrono::steady_clock::time_point metered{};
    float envelope{1.0f};
};

struct jbs_invitation_record {
    std::array<unsigned char,32> digest{};
    std::chrono::steady_clock::time_point expires{};
    bool active{};
};

struct jbs_bound_track {
    jbs_track_handle handle{};
    jbs_track_kind kind{};
    std::array<char,JBS_CONFERENCE_ID_CAPACITY> id{};
};
struct jbs_conference_slot {
    std::array<char,JBS_CONFERENCE_ID_CAPACITY> endpoint{};
    jbs_bound_track audio{}, video{};
    std::array<float,JBS_AUDIO_BLOCK> pcm{};
    bool pending{};
    std::chrono::steady_clock::time_point received{};
};

struct jbs_engine {
    explicit jbs_engine(uint32_t channels) : max_channels(channels) {}
    const uint32_t max_channels;
    std::atomic<jbs_state> state{JBS_STOPPED};
    std::mutex mutex;
    std::array<jbs_guest_info, JBS_GUEST_MAX_RECORDS> guests{};
    std::array<jbs_invitation_record, JBS_GUEST_MAX_RECORDS> invitations{};
    jbs_video_slot program;
    jbs_video_slot preview;
    std::array<jbs_audio_slot,JBS_GUEST_MAX_RECORDS> audio{};
    jbs_audio_meter program_meter{};
    std::chrono::steady_clock::time_point program_metered{};
    jbs_guest_id next_guest_id{1};
    jbs_conference_generation generation{};
    jbs_conference_state conference_state{JBS_CONF_IDLE};
    jbs_track_handle next_track{1};
    std::array<jbs_conference_slot,JBS_GUEST_MAX_RECORDS> conference{};
};

// Internal helpers: caller holds engine mutex.
void jbs_conference_clear_locked(jbs_engine*);
void jbs_conference_clear_guest_locked(jbs_engine*, size_t, uint32_t permission_mask);
jbs_result jbs_production_submit_rgba_locked(jbs_engine*, jbs_guest_id, const jbs_rgba_frame*, const uint8_t*, uint32_t);
jbs_result jbs_audio_process_locked(jbs_engine*, const jbs_audio_input*, uint32_t, const float*, float*, const jbs_audio_return*, uint32_t);
