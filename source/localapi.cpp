#include "localapi.hpp"

#include "logger.hpp"
#include "threads.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>

namespace alkuone::localapi {
namespace {

std::mutex gMutex;
std::string gStateJson;
std::function<std::string()> gLaunchHandler;
std::atomic<bool> gEnabled{ false };
std::atomic<bool> gStarted{ false };
int gPort = 8765;

const char* statusText(int code) {
    switch (code) {
        case 200:
            return "OK";
        case 204:
            return "No Content";
        case 400:
            return "Bad Request";
        case 403:
            return "Forbidden";
        case 404:
            return "Not Found";
        case 405:
            return "Method Not Allowed";
        case 500:
            return "Internal Server Error";
        case 503:
            return "Service Unavailable";
        default:
            return "OK";
    }
}

bool sendAll(int fd, const std::string& data) {
    size_t sent = 0;
    while (sent < data.size()) {
        const ssize_t n = send(fd, data.data() + sent, data.size() - sent, 0);
        if (n <= 0) {
            return false;
        }
        sent += static_cast<size_t>(n);
    }
    return true;
}

void sendJson(int fd, int code, const std::string& body, bool headOnly) {
    std::string out = "HTTP/1.1 " + std::to_string(code) + " " + statusText(code) + "\r\n";
    out += "Content-Type: application/json; charset=utf-8\r\n";
    out += "Content-Length: " + std::to_string(body.size()) + "\r\n";
    out += "Access-Control-Allow-Origin: *\r\n";
    out += "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n";
    out += "Access-Control-Allow-Headers: Content-Type\r\n";
    out += "Cache-Control: no-store\r\n";
    out += "Connection: close\r\n\r\n";
    if (!headOnly) {
        out += body;
    }
    sendAll(fd, out);
}

void handleClient(int fd) {
    // Short receive timeout: one request per connection, no keep-alive.
    timeval tv{};
    tv.tv_sec = 2;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    std::string req;
    char buf[1024];
    while (req.size() < 8192) {
        const ssize_t n = recv(fd, buf, sizeof(buf), 0);
        if (n <= 0) {
            break;
        }
        req.append(buf, static_cast<size_t>(n));
        if (req.find("\r\n\r\n") != std::string::npos) {
            break;
        }
    }
    if (req.empty()) {
        return;
    }
    const size_t lineEnd = req.find("\r\n");
    const std::string line = req.substr(0, lineEnd == std::string::npos ? req.size() : lineEnd);
    std::string method;
    std::string target;
    {
        const size_t sp1 = line.find(' ');
        if (sp1 != std::string::npos) {
            method = line.substr(0, sp1);
            const size_t sp2 = line.find(' ', sp1 + 1);
            target = line.substr(sp1 + 1, sp2 == std::string::npos ? std::string::npos : sp2 - sp1 - 1);
        }
    }
    const size_t qm = target.find('?');
    if (qm != std::string::npos) {
        target.resize(qm);
    }
    const bool head = method == "HEAD";

    if (method == "OPTIONS") {
        sendJson(fd, 204, "", true);
        return;
    }
    if (!gEnabled.load(std::memory_order_relaxed)) {
        sendJson(fd, 403,
                 "{\"ok\":false,\"disabled\":true,\"error\":\"Local API is disabled. Turn it on in Alkuone: Settings > Local API.\"}",
                 head);
        return;
    }

    if ((method == "GET" || head) && (target == "/" || target == "/api")) {
        sendJson(fd, 200,
                 "{\"ok\":true,\"name\":\"Alkuone\",\"endpoints\":[\"GET /api/status\",\"POST /api/launch\"]}",
                 head);
        return;
    }
    if ((method == "GET" || head) && target == "/api/status") {
        std::string body;
        {
            std::lock_guard<std::mutex> lock(gMutex);
            body = gStateJson;
        }
        if (body.empty()) {
            body = "{\"ok\":true,\"name\":\"Alkuone\"}";
        }
        sendJson(fd, 200, body, head);
        return;
    }
    if (target == "/api/launch") {
        if (method != "POST") {
            sendJson(fd, 405, "{\"ok\":false,\"error\":\"Use POST /api/launch to start a game.\"}", head);
            return;
        }
        std::function<std::string()> handler;
        {
            std::lock_guard<std::mutex> lock(gMutex);
            handler = gLaunchHandler;
        }
        if (!handler) {
            sendJson(fd, 503, "{\"ok\":false,\"error\":\"Alkuone is not ready to launch yet. Try again in a moment.\"}", head);
            return;
        }
        const std::string body = handler();
        sendJson(fd, 200, body.empty() ? std::string("{\"ok\":true}") : body, head);
        return;
    }
    sendJson(fd, 404,
             "{\"ok\":false,\"error\":\"Unknown route. Use GET /api/status to read the console state or POST /api/launch to start a game.\"}",
             head);
}

void serveLoop(int listenFd) {
    while (true) {
        pollfd pfd{};
        pfd.fd = listenFd;
        pfd.events = POLLIN;
        const int ready = poll(&pfd, 1, 250);
        if (ready <= 0) {
            continue;
        }
        if ((pfd.revents & POLLIN) == 0) {
            continue;
        }
        sockaddr_in peer{};
        socklen_t peerLen = sizeof(peer);
        const int client = accept(listenFd, reinterpret_cast<sockaddr*>(&peer), &peerLen);
        if (client < 0) {
            continue;
        }
        handleClient(client);
        close(client);
    }
}

} // namespace

void start(int port) {
    bool expected = false;
    if (!gStarted.compare_exchange_strong(expected, true)) {
        return;
    }
    gPort = (port >= 1024 && port <= 65535) ? port : 8765;
    const int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        addLog(LogSource::LAUNCHER, "Local API: cannot create socket, local API unavailable");
        return;
    }
    int yes = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(static_cast<unsigned short>(gPort));
    if (bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        addLog(LogSource::LAUNCHER, "Local API: port " + std::to_string(gPort) +
                                        " is busy, local API unavailable (change local_api_port in config.ini)");
        close(fd);
        return;
    }
    if (listen(fd, 4) != 0) {
        addLog(LogSource::LAUNCHER, "Local API: cannot listen on port " + std::to_string(gPort));
        close(fd);
        return;
    }
    addLog(LogSource::LAUNCHER, "Local API: listening on port " + std::to_string(gPort) + " (off until enabled in Settings)");
    runDetached([fd]() { serveLoop(fd); });
}

void setEnabled(bool enabled) {
    gEnabled.store(enabled, std::memory_order_relaxed);
}

void setStateJson(const std::string& json) {
    std::lock_guard<std::mutex> lock(gMutex);
    gStateJson = json;
}

void setLaunchHandler(std::function<std::string()> handler) {
    std::lock_guard<std::mutex> lock(gMutex);
    gLaunchHandler = std::move(handler);
}

} // namespace alkuone::localapi
