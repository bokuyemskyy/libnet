#ifdef __linux__

#include "event_poll.hpp"

#include <cstring>
#include <fcntl.h>
#include <mutex>
#include <stdexcept>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <unistd.h>

struct EventPoll::Impl {
    socket_t                        epoll_fd;
    std::vector<struct epoll_event> kernel_events{};
    std::vector<PollEventEntry>     active_events{};
    std::mutex                      mutex{};

    Impl(int max_events) : epoll_fd(epoll_create1(0)) {
        if (epoll_fd == INVALID_SOCKET_FD)
            throw std::runtime_error(strerror(errno));

        kernel_events.resize(max_events);
    }

    ~Impl() {
        if (epoll_fd != INVALID_SOCKET_FD)
            close(epoll_fd);
    }

    static uint32_t toNative(PollEvent event) {
        uint32_t native = 0;

        if ((event & PollEvent::READ) != PollEvent::NONE)
            native |= EPOLLIN;
        if ((event & PollEvent::WRITE) != PollEvent::NONE)
            native |= EPOLLOUT;
        if ((event & PollEvent::ERR) != PollEvent::NONE)
            native |= (EPOLLERR | EPOLLHUP);
        if ((event & PollEvent::ONESHOT) != PollEvent::NONE)
            native |= EPOLLONESHOT;

        return native;
    }

    static PollEvent fromNative(uint32_t native) {
        PollEvent res = PollEvent::NONE;

        if (native & EPOLLIN)
            res |= PollEvent::READ;
        if (native & EPOLLOUT)
            res |= PollEvent::WRITE;
        if (native & (EPOLLERR | EPOLLHUP))
            res |= PollEvent::ERR;

        return static_cast<PollEvent>(res);
    }
};

EventPoll::EventPoll(int max_events) : m_pimpl(std::make_unique<Impl>(max_events)), m_max_events(max_events) {}
EventPoll::~EventPoll() = default;

void EventPoll::addFd(socket_t fd, PollEvent event) {
    std::unique_lock<std::mutex> lock(m_pimpl->mutex);

    struct epoll_event ev{};

    ev.events  = Impl::toNative(event);
    ev.data.fd = fd;

    if (epoll_ctl(m_pimpl->epoll_fd, EPOLL_CTL_ADD, fd, &ev) == -1) {
        if (errno == EEXIST) {
            if (epoll_ctl(m_pimpl->epoll_fd, EPOLL_CTL_MOD, fd, &ev) == -1)
                throw std::runtime_error(strerror(errno));
        } else {
            throw std::runtime_error(strerror(errno));
        }
    }
}

void EventPoll::modifyFd(socket_t fd, PollEvent event) {
    std::unique_lock<std::mutex> lock(m_pimpl->mutex);

    struct epoll_event ev{};

    ev.events  = Impl::toNative(event);
    ev.data.fd = fd;

    if (epoll_ctl(m_pimpl->epoll_fd, EPOLL_CTL_MOD, fd, &ev) == -1)
        throw std::runtime_error(strerror(errno));
}

void EventPoll::removeFd(socket_t fd) {
    std::unique_lock<std::mutex> lock(m_pimpl->mutex);
    epoll_ctl(m_pimpl->epoll_fd, EPOLL_CTL_DEL, fd, nullptr);
}

void EventPoll::wait(int timeout_ms) {
    int n = epoll_wait(m_pimpl->epoll_fd, m_pimpl->kernel_events.data(), m_max_events, timeout_ms);

    if (n == -1) {
        if (errno == EINTR)
            return;
        throw std::runtime_error(strerror(errno));
    }

    std::unique_lock<std::mutex> lock(m_pimpl->mutex);

    m_pimpl->active_events.clear();
    for (int i = 0; i < n; i++) {
        m_pimpl->active_events.push_back(
            {m_pimpl->kernel_events[i].data.fd, Impl::fromNative(m_pimpl->kernel_events[i].events)});
    }
}

const std::vector<EventPoll::PollEventEntry>& EventPoll::events() const {
    return m_pimpl->active_events;
}

#endif