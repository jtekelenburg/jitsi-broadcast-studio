#pragma once
#include <jbs/guest.h>
#include <jbs/production.h>
#include <jbs/audio.h>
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
};
