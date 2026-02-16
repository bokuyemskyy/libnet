#pragma once

#include <cstdint>
#include <string>

#ifdef _WIN32
#include <BaseTsd.h>
#include <winsock2.h>
using socket_size_t                  = SSIZE_T;
using socket_t                       = SOCKET;
constexpr socket_t INVALID_SOCKET_FD = INVALID_SOCKET;
#else
#include <sys/socket.h>
#include <sys/types.h>
using socket_size_t                  = ssize_t;
using socket_t                       = int;
constexpr socket_t INVALID_SOCKET_FD = -1;
#endif

enum class IoStatus {
    DATA,
    WOULD_BLOCK,
    CLOSED
};

struct IoResult {
    IoStatus      status;
    socket_size_t bytes;
};

class Socket {
  public:
    Socket();
    explicit Socket(socket_t fd);
    ~Socket();

    Socket(Socket&&) noexcept;
    Socket& operator=(Socket&&) noexcept;

    Socket(const Socket&)            = delete;
    Socket& operator=(const Socket&) = delete;

    void     create();
    void     close();
    bool     valid() const;
    socket_t fd() const;
    socket_t release();

    void setReuseAddr(bool enable = true);
    void setNonBlocking(bool enable = true);

    void   bind(const std::string& host, uint16_t port);
    void   listen(int backlog = SOMAXCONN);
    Socket accept();
    void   connect(const std::string& host, uint16_t port);

    IoResult recv(void* buffer, size_t size);
    IoResult recv(std::string& out, size_t max_size = 4096);
    IoResult send(const void* data, size_t size);
    IoResult send(const std::string& data);

  private:
    socket_t m_fd;
};
