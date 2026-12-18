#pragma once
#include <jbs/guest.h>
#include <array>
#include <atomic>
#include <mutex>

struct jbs_engine {
    explicit jbs_engine(uint32_t channels) : max_channels(channels) {}
    const uint32_t max_channels;
    std::atomic<jbs_state> state{JBS_STOPPED};
    std::mutex mutex;
    std::array<jbs_guest_info, JBS_GUEST_MAX_RECORDS> guests{};
    jbs_guest_id next_guest_id{1};
};
