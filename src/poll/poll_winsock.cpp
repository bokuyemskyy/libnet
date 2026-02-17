#ifdef _WIN32

#include "event_poll.hpp"

#include <cstring>
#include <mutex>
#include <stdexcept>
#include <unordered_map>
#include <winsock2.h>
#include <ws2tcpip.h>

struct EventPoll::Impl {
    std::vector<WSAPOLLFD>                  poll_fds{};
    std::unordered_map<socket_t, PollEvent> fd_map{};
    std::vector<PollEventEntry>             active_events{};
    std::mutex                              mutex{};

    Impl(int max_events) { poll_fds.reserve(max_events); }
    ~Impl() = default;

    static short toNative(PollEvent event) {
        short native = 0;
        if ((event & PollEvent::READ) != PollEvent::NONE)
            native |= POLLRDNORM | POLLRDBAND;
        if ((event & PollEvent::WRITE) != PollEvent::NONE)
            native |= POLLWRNORM;
        if ((event & PollEvent::ERR) != PollEvent::NONE)
            native |= POLLERR | POLLHUP;
        return native;
    }

    static PollEvent fromNative(short native) {
        PollEvent res = PollEvent::NONE;
        if (native & (POLLRDNORM | POLLRDBAND))
            res |= PollEvent::READ;
        if (native & POLLWRNORM)
            res |= PollEvent::WRITE;
        if (native & (POLLERR | POLLHUP | POLLNVAL))
            res |= PollEvent::ERR;
        return static_cast<PollEvent>(res);
    }

    void rebuildPollArray() {
        poll_fds.clear();
        for (const auto& entry : fd_map) {
            WSAPOLLFD pfd{};
            pfd.fd      = entry.first;
            pfd.events  = toNative(entry.second);
            pfd.revents = 0;
            poll_fds.push_back(pfd);
        }
    }
};

EventPoll::EventPoll(int max_events) : m_pimpl(std::make_unique<Impl>(max_events)), m_max_events(max_events) {}
EventPoll::~EventPoll() = default;

void EventPoll::addFd(socket_t fd, PollEvent event) {
    std::unique_lock<std::mutex> lock(m_pimpl->mutex);

    if (m_pimpl->fd_map.find(fd) != m_pimpl->fd_map.end()) {
        throw std::runtime_error("File descriptor already exists");
    }

    m_pimpl->fd_map[fd] = event;
    m_pimpl->rebuildPollArray();
}

void EventPoll::modifyFd(socket_t fd, PollEvent event) {
    std::unique_lock<std::mutex> lock(m_pimpl->mutex);

    auto it = m_pimpl->fd_map.find(fd);
    if (it == m_pimpl->fd_map.end()) {
        throw std::runtime_error("File descriptor not found");
    }

    it->second = event;
    m_pimpl->rebuildPollArray();
}

void EventPoll::removeFd(socket_t fd) {
    std::unique_lock<std::mutex> lock(m_pimpl->mutex);

    m_pimpl->fd_map.erase(fd);
    m_pimpl->rebuildPollArray();
}

void EventPoll::wait(int timeout_ms) {
    std::vector<WSAPOLLFD> poll_fds_copy;

    {
        std::unique_lock<std::mutex> lock(m_pimpl->mutex);
        if (m_pimpl->poll_fds.empty()) {
            m_pimpl->active_events.clear();
            return;
        }
        poll_fds_copy = m_pimpl->poll_fds;
    }

    int n = WSAPoll(poll_fds_copy.data(), static_cast<ULONG>(poll_fds_copy.size()), timeout_ms);

    if (n == SOCKET_ERROR) {
        int error = WSAGetLastError();
        if (error == WSAEINTR)
            return;
        throw std::runtime_error("WSAPoll failed: " + std::to_string(error));
    }

    std::unique_lock<std::mutex> lock(m_pimpl->mutex);
    m_pimpl->active_events.clear();

    bool rebuild_needed = false;

    for (const auto& pfd : poll_fds_copy) {
        if (pfd.revents != 0) {

            PollEvent triggered = Impl::fromNative(pfd.revents);

            auto it = m_pimpl->fd_map.find(pfd.fd);
            if (it != m_pimpl->fd_map.end()) {

                bool oneshot = (it->second & PollEvent::ONESHOT) != PollEvent::NONE;

                m_pimpl->active_events.push_back({pfd.fd, triggered});

                if (oneshot) {
                    m_pimpl->fd_map.erase(it);
                    rebuild_needed = true;
                }
            }
        }
    }

    if (rebuild_needed) {
        m_pimpl->rebuildPollArray();
    }
}

const std::vector<EventPoll::PollEventEntry>& EventPoll::events() const {
    return m_pimpl->active_events;
}

#endif