#include "hyxel/net/NetworkSession.hpp"

#include <arpa/inet.h>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

namespace hyxel {

NetworkSession::~NetworkSession() {
    disconnect();
}

bool NetworkSession::setNonBlocking(int fd) {
    const int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0) {
        return false;
    }
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
}

void NetworkSession::closeSocket(int& fd) {
    if (fd >= 0) {
        close(fd);
        fd = -1;
    }
}

bool NetworkSession::startHost(uint16_t port) {
    disconnect();

    listenSocket_ = socket(AF_INET, SOCK_STREAM, 0);
    if (listenSocket_ < 0) {
        status_ = "HOST FAILED";
        return false;
    }

    int yes = 1;
    setsockopt(listenSocket_, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    if (!setNonBlocking(listenSocket_)) {
        status_ = "HOST FAILED";
        disconnect();
        return false;
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(port);

    if (bind(listenSocket_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        status_ = "BIND FAILED";
        disconnect();
        return false;
    }

    if (listen(listenSocket_, 1) != 0) {
        status_ = "LISTEN FAILED";
        disconnect();
        return false;
    }

    state_ = State::Hosting;
    status_ = "WAITING FOR CLIENT";
    return true;
}

bool NetworkSession::startJoin(const std::string& ip, uint16_t port) {
    disconnect();

    peerSocket_ = socket(AF_INET, SOCK_STREAM, 0);
    if (peerSocket_ < 0) {
        status_ = "CONNECT FAILED";
        return false;
    }
    if (!setNonBlocking(peerSocket_)) {
        status_ = "CONNECT FAILED";
        disconnect();
        return false;
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (inet_pton(AF_INET, ip.c_str(), &addr.sin_addr) != 1) {
        status_ = "BAD IP";
        disconnect();
        return false;
    }

    const int rc = connect(peerSocket_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
    if (rc == 0) {
        state_ = State::Connected;
        status_ = "CONNECTED";
        return true;
    }

    if (errno == EINPROGRESS) {
        state_ = State::Joining;
        status_ = "CONNECTING";
        return true;
    }

    status_ = "CONNECT FAILED";
    disconnect();
    return false;
}

void NetworkSession::poll() {
    if (state_ == State::Hosting && listenSocket_ >= 0) {
        sockaddr_in clientAddr{};
        socklen_t len = sizeof(clientAddr);
        const int accepted = accept(listenSocket_, reinterpret_cast<sockaddr*>(&clientAddr), &len);
        if (accepted >= 0) {
            peerSocket_ = accepted;
            setNonBlocking(peerSocket_);
            closeSocket(listenSocket_);
            state_ = State::Connected;
            status_ = "CLIENT CONNECTED";
            return;
        }

        if (accepted < 0 && errno != EAGAIN && errno != EWOULDBLOCK) {
            status_ = "HOST ERROR";
            disconnect();
        }
        return;
    }

    if (state_ == State::Joining && peerSocket_ >= 0) {
        int errorCode = 0;
        socklen_t errorLen = sizeof(errorCode);
        if (getsockopt(peerSocket_, SOL_SOCKET, SO_ERROR, &errorCode, &errorLen) != 0) {
            status_ = "CONNECT FAILED";
            disconnect();
            return;
        }

        if (errorCode == 0) {
            state_ = State::Connected;
            status_ = "CONNECTED";
            return;
        }

        if (errorCode != EINPROGRESS && errorCode != EALREADY) {
            status_ = "CONNECT FAILED";
            disconnect();
        }
    }
}

void NetworkSession::disconnect() {
    closeSocket(peerSocket_);
    closeSocket(listenSocket_);
    state_ = State::Idle;
    if (status_ == "CONNECTED" || status_ == "CLIENT CONNECTED" || status_ == "CONNECTING" || status_ == "WAITING FOR CLIENT") {
        status_ = "OFFLINE";
    }
}

bool NetworkSession::isConnected() const {
    return state_ == State::Connected;
}

bool NetworkSession::isHosting() const {
    return state_ == State::Hosting;
}

bool NetworkSession::isJoining() const {
    return state_ == State::Joining;
}

bool NetworkSession::isActive() const {
    return state_ != State::Idle;
}

const std::string& NetworkSession::status() const {
    return status_;
}

int NetworkSession::sendData(const void* data, std::size_t len) const {
    if (peerSocket_ < 0 || !data || len == 0) {
        return -1;
    }
    const ssize_t sent = send(peerSocket_, data, len, MSG_NOSIGNAL);
    if (sent < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            return 0;
        }
        return -1;
    }
    return static_cast<int>(sent);
}

int NetworkSession::recvData(void* data, std::size_t len) const {
    if (peerSocket_ < 0 || !data || len == 0) {
        return -1;
    }
    const ssize_t recvd = recv(peerSocket_, data, len, 0);
    if (recvd < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            return 0;
        }
        return -1;
    }
    return static_cast<int>(recvd);
}

} // namespace hyxel
