#pragma once
#include <string_view>
namespace jbs {
enum class Protocol { Srt, Rist, Rtmp, Sip, WebRtc, Ndi, Sdi, St2110, Visca };
enum class AdapterState { Stopped, Connecting, Running, Failed };
class Adapter {
public:
    virtual ~Adapter() = default;
    virtual Protocol protocol() const noexcept = 0;
    virtual std::string_view id() const noexcept = 0;
    virtual bool start() = 0;
    virtual void stop() noexcept = 0;
    virtual AdapterState state() const noexcept = 0;
};
}
