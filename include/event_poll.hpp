#pragma once

#include "socket.hpp"

#include <cstdint>
#include <memory>
#include <vector>

enum class PollEvent : uint8_t {
    NONE    = 0,
    READ    = 1 << 0,
    WRITE   = 1 << 1,
    ERR     = 1 << 2,
    ONESHOT = 1 << 3
};

inline PollEvent operator|(PollEvent a, PollEvent b) {
    return static_cast<PollEvent>(static_cast<uint8_t>(a) | static_cast<uint8_t>(b));
}

inline PollEvent operator&(PollEvent a, PollEvent b) {
    return static_cast<PollEvent>(static_cast<uint8_t>(a) & static_cast<uint8_t>(b));
}

inline PollEvent& operator|=(PollEvent& a, PollEvent b) {
    a = a | b;
    return a;
}

inline PollEvent& operator&=(PollEvent& a, PollEvent b) {
    a = a & b;
    return a;
}

class EventPoll {
  public:
    struct PollEventEntry {
        socket_t  fd;
        PollEvent events;
    };

    EventPoll(int max_events = 256);
    ~EventPoll();

    EventPoll(const EventPoll&)            = delete;
    EventPoll& operator=(const EventPoll&) = delete;

    EventPoll(EventPoll&&)            = delete;
    EventPoll& operator=(EventPoll&&) = delete;

    void addFd(socket_t fd, PollEvent event);
    void modifyFd(socket_t fd, PollEvent event);
    void removeFd(socket_t fd);
    void wait(int timeout_ms = -1);

    [[nodiscard]] const std::vector<PollEventEntry>& events() const;

  private:
    int m_max_events;

    struct Impl;
    std::unique_ptr<Impl> m_pimpl;
};