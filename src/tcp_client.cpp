#include "tcp_client.h"

#include "logger.h"

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#ifdef _MSC_VER
#pragma comment(lib, "ws2_32.lib")
#endif
using socklen_t = int;
#define CLOSE_SOCKET closesocket
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#define CLOSE_SOCKET close
#endif

namespace {
#ifdef _WIN32
struct WinsockInit {
    WinsockInit() {
        WSADATA data;
        WSAStartup(MAKEWORD(2, 2), &data);
    }
    ~WinsockInit() { WSACleanup(); }
};
WinsockInit g_winsock;
#endif

void set_blocking(int fd, bool blocking) {
#ifdef _WIN32
    u_long mode = blocking ? 0 : 1;
    ioctlsocket(fd, FIONBIO, &mode);
#else
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0) return;
    fcntl(fd, F_SETFL, blocking ? (flags & ~O_NONBLOCK) : (flags | O_NONBLOCK));
#endif
}

// Non-blocking connect + select, so a dead peer cannot hang the uploader.
bool connect_with_timeout(int fd, const sockaddr* addr, socklen_t len, int timeout_ms) {
    set_blocking(fd, false);
    int rc = ::connect(fd, addr, len);
    if (rc != 0) {
        fd_set wfds;
        fd_set efds;
        FD_ZERO(&wfds);
        FD_ZERO(&efds);
        FD_SET(fd, &wfds);
        FD_SET(fd, &efds);
        timeval tv{};
        tv.tv_sec = timeout_ms / 1000;
        tv.tv_usec = (timeout_ms % 1000) * 1000;
        int selected = ::select(fd + 1, nullptr, &wfds, &efds, &tv);
        if (selected <= 0) return false;
        int err = 0;
        socklen_t elen = sizeof(err);
        if (getsockopt(fd, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&err), &elen) != 0 || err != 0) {
            return false;
        }
    }
    set_blocking(fd, true);
    return true;
}
}  // namespace

TcpClient::~TcpClient() { close(); }

bool TcpClient::connect_to(const std::string& host, uint16_t port, int timeout_ms) {
    close();

    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    addrinfo* result = nullptr;
    char port_str[8];
    std::snprintf(port_str, sizeof(port_str), "%u", static_cast<unsigned>(port));
    if (getaddrinfo(host.c_str(), port_str, &hints, &result) != 0) {
        Logger::instance().warn("dns resolve failed: %s", host.c_str());
        return false;
    }

    for (addrinfo* it = result; it != nullptr; it = it->ai_next) {
        int fd = static_cast<int>(socket(it->ai_family, it->ai_socktype, it->ai_protocol));
        if (fd < 0) continue;
        if (connect_with_timeout(fd, it->ai_addr, static_cast<socklen_t>(it->ai_addrlen), timeout_ms)) {
            int one = 1;
            setsockopt(fd, IPPROTO_TCP, TCP_NODELAY,
                       reinterpret_cast<const char*>(&one), sizeof(one));
            fd_ = fd;
            break;
        }
        CLOSE_SOCKET(fd);
    }
    freeaddrinfo(result);
    return fd_ >= 0;
}

void TcpClient::close() {
    if (fd_ >= 0) {
        CLOSE_SOCKET(fd_);
        fd_ = -1;
    }
}

bool TcpClient::send_all(const char* data, size_t len) {
    if (fd_ < 0) return false;
    size_t sent = 0;
    while (sent < len) {
#ifdef _WIN32
        int n = ::send(fd_, data + sent, static_cast<int>(len - sent), 0);
#else
        ssize_t n = ::send(fd_, data + sent, len - sent, MSG_NOSIGNAL);
#endif
        if (n <= 0) {
            Logger::instance().warn("send failed, closing connection");
            close();
            return false;
        }
        sent += static_cast<size_t>(n);
    }
    return true;
}
