#pragma once
#include <jbs/guest.h>
#include <array>
#include <atomic>
#include <mutex>
#include <chrono>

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
    jbs_guest_id next_guest_id{1};
};
