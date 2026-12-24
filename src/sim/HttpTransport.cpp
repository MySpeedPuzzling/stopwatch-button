#include <netdb.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <cstdlib>
#include <utility>

#include "SimTransports.h"
#include "msp/SyncProtocol.h"

HttpTransport::HttpTransport(std::string url, std::string token, std::string deviceId, std::string firmware)
    : url_(std::move(url)),
      token_(std::move(token)),
      deviceId_(std::move(deviceId)),
      firmware_(std::move(firmware)) {}

HttpTransport::~HttpTransport() {
    if (worker_.joinable()) {
        worker_.join();
    }
}

bool HttpTransport::begin(const std::vector<msp::Result>& batch) {
    if (worker_.joinable()) {
        return false;
    }
    done_ = false;
    worker_ = std::thread([this, batch] {
        outcome_ = msp::SyncOutcome{};
        if (batch.empty()) {
            outcome_.status = msp::SyncStatus::Ok;
        } else {
            std::string response;
            const int status = post(msp::encodeSyncRequest(deviceId_, firmware_, batch), response);
            outcome_ = msp::decodeSyncResponse(status, response);
        }
        done_ = true;
    });
    return true;
}

std::optional<msp::SyncOutcome> HttpTransport::poll() {
    if (!done_) {
        return std::nullopt;
    }
    worker_.join();
    done_ = false;
    return outcome_;
}

int HttpTransport::post(const std::string& body, std::string& response) const {
    const std::string scheme = "http://";
    if (url_.rfind(scheme, 0) != 0) {
        return 0;
    }
    const size_t slash = url_.find('/', scheme.size());
    const std::string authority =
        url_.substr(scheme.size(), slash == std::string::npos ? slash : slash - scheme.size());
    const std::string path = slash == std::string::npos ? "/" : url_.substr(slash);
    const size_t colon = authority.find(':');
    const std::string host = authority.substr(0, colon);
    const std::string port = colon == std::string::npos ? "80" : authority.substr(colon + 1);

    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* addresses = nullptr;
    if (getaddrinfo(host.c_str(), port.c_str(), &hints, &addresses) != 0) {
        return 0;
    }
    int fd = -1;
    for (const addrinfo* a = addresses; a != nullptr && fd < 0; a = a->ai_next) {
        fd = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
        if (fd >= 0 && connect(fd, a->ai_addr, a->ai_addrlen) != 0) {
            close(fd);
            fd = -1;
        }
    }
    freeaddrinfo(addresses);
    if (fd < 0) {
        return 0;
    }
    const timeval timeout{5, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

    const std::string request =
        "POST " + path + " HTTP/1.1\r\nHost: " + authority +
        "\r\nConnection: close\r\nContent-Type: application/json\r\nAuthorization: Bearer " + token_ +
        "\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body;
    size_t sent = 0;
    while (sent < request.size()) {
        const ssize_t n = send(fd, request.data() + sent, request.size() - sent, 0);
        if (n <= 0) {
            close(fd);
            return 0;
        }
        sent += static_cast<size_t>(n);
    }
    std::string answer;
    char buffer[1024];
    ssize_t n;
    while ((n = recv(fd, buffer, sizeof(buffer), 0)) > 0) {
        answer.append(buffer, static_cast<size_t>(n));
    }
    close(fd);

    const size_t headerEnd = answer.find("\r\n\r\n");
    const size_t space = answer.find(' ');
    if (headerEnd == std::string::npos || space == std::string::npos) {
        return 0;
    }
    response = answer.substr(headerEnd + 4);
    return atoi(answer.c_str() + space + 1);
}
