// Tiny cross-platform TCP client with reconnect/backoff.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

class TcpClient {
public:
    TcpClient() = default;
    ~TcpClient();

    TcpClient(const TcpClient&) = delete;
    TcpClient& operator=(const TcpClient&) = delete;

    bool connect_to(const std::string& host, uint16_t port, int timeout_ms = 3000);
    void close();

    bool connected() const { return fd_ >= 0; }

    // Returns true only when the whole buffer was written.
    bool send_all(const char* data, size_t len);

private:
    int fd_ = -1;
};
