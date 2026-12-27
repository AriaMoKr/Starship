// @ar: see LiveLink.h. Only in the app for the headset itself, and in the PC build that imitates it

#ifdef _WIN32
#include <winsock2.h> // (before anything that brings in windows.h)
#include <ws2tcpip.h>
#endif

#include "VRManager.h"

#ifdef VR_STANDALONE

#ifdef _MSC_VER
#pragma comment(lib, "ws2_32.lib")
#endif
#ifndef _WIN32
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include "LiveLink.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <utility>

namespace VR {
namespace {

// The tablet only sends short messages, and reads what it gets. Whoever does something else isn't our app
constexpr size_t kMostIncoming = 4 * 1024, kMostWaiting = 200, kMostViews = 3;
// Marks the packets as video (AF41): Wi-Fi devices let those go first when many want to send
constexpr int kVideoTraffic = 0x88;
constexpr int kWait = 20; // milliseconds: so long it may take until its threads notice that they have to end
constexpr auto kAnnounceEvery = std::chrono::seconds(1);
constexpr auto kGone = std::chrono::seconds(5); // the tablet says something every second

#ifdef _WIN32
void CloseSocket(intptr_t s) {
    closesocket((SOCKET)s);
}
constexpr int kSendFlags = 0, kBothWays = SD_BOTH;
// (the PC build only imitates the headset, for tests: nobody else in the network has to know)
constexpr uint32_t kHere = INADDR_LOOPBACK, kEveryone = INADDR_LOOPBACK;
#else
void CloseSocket(intptr_t s) {
    close((int)s);
}
constexpr int kSendFlags = MSG_NOSIGNAL; // (the other side may be gone)
constexpr int kBothWays = SHUT_RDWR;
constexpr uint32_t kHere = INADDR_ANY, kEveryone = INADDR_BROADCAST;
#endif

void SetOption(intptr_t s, int level, int option, int value) {
#ifdef _WIN32
    setsockopt((SOCKET)s, level, option, (const char*)&value, sizeof(value));
#else
    setsockopt((int)s, level, option, &value, sizeof(value));
#endif
}

// Neither reading nor writing may keep its thread waiting: a tablet that has left without a word never answers
void NeverWait(intptr_t s) {
#ifdef _WIN32
    u_long on = 1;
    ioctlsocket((SOCKET)s, FIONBIO, &on);
#else
    fcntl((int)s, F_SETFL, fcntl((int)s, F_GETFL, 0) | O_NONBLOCK);
#endif
}

// After an error: it's only that there was nothing to read, or no room to write
bool NotNow() {
#ifdef _WIN32
    return WSAGetLastError() == WSAEWOULDBLOCK;
#else
    return (errno == EAGAIN) || (errno == EWOULDBLOCK) || (errno == EINTR);
#endif
}

// Whether there is something to read, or room to write, within so many milliseconds
bool Ready(intptr_t s, bool write, int milliseconds) {
    fd_set set;
    FD_ZERO(&set);
#ifdef _WIN32
    FD_SET((SOCKET)s, &set);
#else
    if (s >= FD_SETSIZE) {
        return false;
    }
    FD_SET((int)s, &set);
#endif
    timeval wait = { milliseconds / 1000, (milliseconds % 1000) * 1000 };
    return select((int)s + 1, write ? nullptr : &set, write ? &set : nullptr, nullptr, &wait) > 0;
}

} // namespace

bool LiveLink::Start(const std::string& newName) {
    if (Running()) {
        return true;
    }
#ifdef _WIN32
    WSADATA data;
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
        return false;
    }
#endif
    name = newName;
    server = (Socket)socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (server == kNone) {
        return false;
    }
#ifndef _WIN32
    SetOption(server, SOL_SOCKET, SO_REUSEADDR, 1); // (the game may have been started anew just now)
#endif
    sockaddr_in here = {};
    here.sin_family = AF_INET;
    here.sin_addr.s_addr = htonl(kHere);
    here.sin_port = htons(kPort);
    if ((bind(server, (const sockaddr*)&here, sizeof(here)) != 0) || (listen(server, 1) != 0)) {
        CloseSocket(server);
        server = kNone;
        return false;
    }
    stop = false;
    listener = std::thread([this] { Listen(); });
    return true;
}

void LiveLink::Stop() {
    if (!Running()) {
        return;
    }
    stop = true;
    news.notify_all();
    listener.join();
    CloseSocket(server);
    server = kNone;
    std::lock_guard<std::mutex> lock(mutex);
    inbox.clear();
    outbox.clear();
}

bool LiveLink::Next(Message& message, uint32_t from) {
    std::lock_guard<std::mutex> lock(mutex);
    if (inbox.empty() || (from != inboxOf)) {
        return false;
    }
    message = std::move(inbox.front());
    inbox.pop_front();
    return true;
}

void LiveLink::Send(const char* type, std::vector<uint8_t>&& data) {
    if (!connected) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (outbox.size() >= kMostWaiting) {
            broken = true;
            return;
        }
        if ((strcmp(type, "VIDE") == 0) && (data.size() > 8)) {
            const bool whole = data[8] != 0;
            pictures.push_back({ Now(), whole, !pictures.empty() && (pictures.back().whole || pictures.back().behind) });
            if (pictures.size() > 1000) { // (this tablet doesn't answer them)
                pictures.pop_front();
            }
        }
        outbox.push_back({ type, std::move(data) });
    }
    news.notify_all();
}

int64_t LiveLink::Now() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

size_t LiveLink::Waiting() {
    std::lock_guard<std::mutex> lock(mutex);
    return outbox.size();
}

LiveLink::Flow LiveLink::HowFar() {
    std::lock_guard<std::mutex> lock(mutex);
    Flow now = std::exchange(flow, Flow{});
    now.under = (int)pictures.size();
    if (!pictures.empty()) {
        now.oldest = (float)(Now() - pictures.front().sent) * 1e-6f;
        now.whole = pictures.front().whole;
    }
    return now;
}

// So many pictures of the video have arrived there by now
void LiveLink::Arrived(uint32_t count) {
    std::lock_guard<std::mutex> lock(mutex);
    const int64_t now = Now();
    for (; ((int32_t)(count - have) > 0) && !pictures.empty(); have++) {
        const Picture& one = pictures.front();
        if (!one.whole && !one.behind) {
            const float took = (float)(now - one.sent) * 1e-6f;
            flow.quickest = (flow.arrived == 0) ? took : (std::min)(flow.quickest, took);
            flow.longest = (std::max)(flow.longest, took);
            flow.sum += took;
            flow.arrived++;
        }
        pictures.pop_front();
    }
}

// "I'm here", to everyone in this network
void LiveLink::Announce(Socket caller) {
    const std::string words = "StarshipLive 1 " + std::to_string(kPort) + " " + name;
    sockaddr_in all = {};
    all.sin_family = AF_INET;
    all.sin_addr.s_addr = htonl(kEveryone);
    all.sin_port = htons(kCallPort);
    sendto(caller, words.data(), (int)words.size(), 0, (const sockaddr*)&all, sizeof(all));
}

void LiveLink::Listen() {
    const Socket caller = (Socket)socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (caller != kNone) {
        SetOption(caller, SOL_SOCKET, SO_BROADCAST, 1);
    }
    auto next = std::chrono::steady_clock::now();
    while (!stop) {
        if ((caller != kNone) && (std::chrono::steady_clock::now() >= next)) {
            next = std::chrono::steady_clock::now() + kAnnounceEvery;
            Announce(caller);
        }
        if (Ready(server, false, kWait)) {
            const Socket other = (Socket)accept(server, nullptr, nullptr);
            if (other != kNone) {
                Talk(other);
                CloseSocket(other);
                next = std::chrono::steady_clock::now();
            }
        }
    }
    if (caller != kNone) {
        CloseSocket(caller);
    }
}

void LiveLink::Talk(Socket other) {
    NeverWait(other);
    SetOption(other, IPPROTO_TCP, TCP_NODELAY, 1);
    SetOption(other, IPPROTO_IP, IP_TOS, kVideoTraffic);
    {
        std::lock_guard<std::mutex> lock(mutex);
        inbox.clear();
        outbox.clear();
        pictures.clear();
        have = 0;
        flow = Flow{};
        inboxOf = ++connection;
    }
    broken = false;
    connected = true;
    std::thread writer([this, other] { Write(other); });

    std::vector<uint8_t> got;
    std::vector<uint8_t> part(16 * 1024);
    auto heard = std::chrono::steady_clock::now();
    while (!stop && !broken) {
        if (!Ready(other, false, kWait)) {
            if (std::chrono::steady_clock::now() - heard > kGone) {
                break; // (it has left the network, without a word. It may be waiting to be let in again)
            }
            continue;
        }
        heard = std::chrono::steady_clock::now();
        const auto length = recv(other, (char*)part.data(), (int)part.size(), 0);
        if ((length < 0) && NotNow()) {
            continue;
        }
        if (length <= 0) {
            break;
        }
        got.insert(got.end(), part.begin(), part.begin() + length);
        size_t at = 0;
        while (got.size() - at >= 8) {
            const uint8_t* head = got.data() + at;
            const size_t size = head[4] | (head[5] << 8) | (head[6] << 16) | ((size_t)head[7] << 24);
            if (size > kMostIncoming) {
                broken = true; // (that isn't our tablet's app)
                break;
            }
            if (got.size() - at < 8 + size) {
                break;
            }
            Message message = { std::string((const char*)head, 4), { head + 8, head + 8 + size } };
            at += 8 + size;
            if (message.type == "PING") {
                // The clocks of both: the tablet's time comes back with this one's, at once
                message.data.resize(8);
                const int64_t now = Now();
                for (int i = 0; i < 8; i++) {
                    message.data.push_back((uint8_t)((uint64_t)now >> (8 * i)));
                }
                Send("TIME", std::move(message.data));
                continue;
            }
            if (message.type == "HAVE") {
                if (size == 4) {
                    Arrived(message.data[0] | (message.data[1] << 8) | (message.data[2] << 16) |
                            ((uint32_t)message.data[3] << 24));
                }
                continue;
            }
            std::lock_guard<std::mutex> lock(mutex);
            // (of the places only the last ones count)
            const auto isView = [](const Message& one) { return one.type == "VIEW"; };
            if (isView(message) && ((size_t)std::count_if(inbox.begin(), inbox.end(), isView) >= kMostViews)) {
                inbox.erase(std::find_if(inbox.begin(), inbox.end(), isView));
            }
            if (inbox.size() < 100) {
                inbox.push_back(std::move(message));
            }
        }
        got.erase(got.begin(), got.begin() + at);
    }
    broken = true;
    connected = false;
    news.notify_all();
    writer.join();
    shutdown(other, kBothWays);
}

void LiveLink::Write(Socket other) {
    while (!stop && !broken) {
        Message message;
        {
            std::unique_lock<std::mutex> lock(mutex);
            news.wait_for(lock, std::chrono::milliseconds(200), [this] { return stop || broken || !outbox.empty(); });
            if (outbox.empty()) {
                continue;
            }
            message = std::move(outbox.front());
            outbox.pop_front();
        }
        const uint32_t size = (uint32_t)message.data.size();
        std::vector<uint8_t> all(8 + message.data.size());
        memcpy(all.data(), message.type.data(), 4);
        for (int i = 0; i < 4; i++) {
            all[4 + i] = (uint8_t)(size >> (8 * i));
        }
        std::copy(message.data.begin(), message.data.end(), all.begin() + 8);
        for (size_t sent = 0; (sent < all.size()) && !stop && !broken;) {
            if (!Ready(other, true, kWait)) {
                continue;
            }
            const auto length = send(other, (const char*)all.data() + sent, (int)(all.size() - sent), kSendFlags);
            if ((length < 0) && NotNow()) {
                continue;
            }
            if (length <= 0) {
                broken = true;
                return;
            }
            sent += (size_t)length;
        }
    }
}

} // namespace VR

#endif // VR_STANDALONE
