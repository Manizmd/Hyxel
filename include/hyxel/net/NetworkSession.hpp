#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace hyxel {

class NetworkSession {
  public:
    NetworkSession() = default;
    ~NetworkSession();

    bool startHost(uint16_t port);
    bool startJoin(const std::string& ip, uint16_t port);
    void poll();
    void disconnect();

    bool isConnected() const;
    bool isHosting() const;
    bool isJoining() const;
    bool isActive() const;
    const std::string& status() const;
    int sendData(const void* data, std::size_t len) const;
    int recvData(void* data, std::size_t len) const;

  private:
    enum class State {
        Idle,
        Hosting,
        Joining,
        Connected,
    };

    int listenSocket_ = -1;
    int peerSocket_ = -1;
    State state_ = State::Idle;
    std::string status_ = "OFFLINE";

    static bool setNonBlocking(int fd);
    void closeSocket(int& fd);
};

} // namespace hyxel
