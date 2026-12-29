// @lan: see NetSocket.h
#ifdef _WIN32
#include <winsock2.h> // (before anything that brings in windows.h)
#include <ws2tcpip.h>
#include <mstcpip.h>
#ifdef _MSC_VER
#pragma comment(lib, "ws2_32.lib")
#endif
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#endif
#ifdef __ANDROID__
#include <SDL2/SDL_system.h>
#include <jni.h>
#include <sys/system_properties.h>
#endif

#include "NetSocket.h"

#include <algorithm>
#include <cstdio>

namespace Net {
namespace {

#ifdef _WIN32
using Handle = SOCKET;
#ifndef SIO_UDP_CONNRESET
#define SIO_UDP_CONNRESET _WSAIOW(IOC_VENDOR, 12)
#endif

bool StartUp() {
    static const bool sReady = [] {
        WSADATA data;
        return WSAStartup(MAKEWORD(2, 2), &data) == 0;
    }();
    return sReady;
}
#else
using Handle = int;

bool StartUp() {
    return true;
}
#endif

void SetOption(intptr_t s, int option, int value) {
    setsockopt(static_cast<Handle>(s), SOL_SOCKET, option, reinterpret_cast<const char*>(&value), sizeof(value));
}

struct Network {
    uint32_t own, mask;
};

std::vector<Network> Networks() {
    std::vector<Network> found;
    auto add = [&](uint32_t own, uint32_t mask) {
        if (((own >> 24) != 127) && (own != 0) && (mask != 0)) {
            found.push_back({ own, mask });
        }
    };
#ifdef _WIN32
    if (!StartUp()) {
        return found;
    }
    const SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s != INVALID_SOCKET) {
        INTERFACE_INFO list[32];
        DWORD size = 0;
        if (WSAIoctl(s, SIO_GET_INTERFACE_LIST, nullptr, 0, list, sizeof(list), &size, nullptr, nullptr) == 0) {
            for (size_t i = 0; i < size / sizeof(INTERFACE_INFO); i++) {
                if (list[i].iiFlags & IFF_UP) {
                    add(ntohl(list[i].iiAddress.AddressIn.sin_addr.s_addr),
                        ntohl(list[i].iiNetmask.AddressIn.sin_addr.s_addr));
                }
            }
        }
        closesocket(s);
    }
#else
    ifaddrs* list = nullptr;
    if (getifaddrs(&list) == 0) {
        for (const ifaddrs* one = list; one != nullptr; one = one->ifa_next) {
            if ((one->ifa_addr != nullptr) && (one->ifa_netmask != nullptr) && (one->ifa_flags & IFF_UP) &&
                (one->ifa_addr->sa_family == AF_INET)) {
                add(ntohl(reinterpret_cast<const sockaddr_in*>(one->ifa_addr)->sin_addr.s_addr),
                    ntohl(reinterpret_cast<const sockaddr_in*>(one->ifa_netmask)->sin_addr.s_addr));
            }
        }
        freeifaddrs(list);
    }
#endif
    return found;
}

} // namespace

std::string Address::Text() const {
    char text[32];
    snprintf(text, sizeof(text), "%u.%u.%u.%u", ip >> 24, (ip >> 16) & 255, (ip >> 8) & 255, ip & 255);
    return (port == kUsualPort) ? text : std::string(text) + ":" + std::to_string(port);
}

bool ReadAddress(const std::string& text, Address& address) {
    unsigned a, b, c, d, port = kUsualPort;
    char rest;
    const int count = sscanf(text.c_str(), " %3u.%3u.%3u.%3u:%5u %c", &a, &b, &c, &d, &port, &rest);
    if (((count != 5) && ((count != 4) || (text.find(':') != std::string::npos))) || (a > 255) || (b > 255) ||
        (c > 255) || (d > 255) || (a == 0) || (port == 0) || (port > 65535)) {
        return false;
    }
    address = { (a << 24) | (b << 16) | (c << 8) | d, static_cast<uint16_t>(port) };
    return true;
}

bool Socket::Open(uint16_t port, bool onlyHere) {
    Close();
    if (!StartUp()) {
        return false;
    }
    handle = static_cast<intptr_t>(socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP));
    if (handle == kNone) {
        return false;
    }
    sockaddr_in here = {};
    here.sin_family = AF_INET;
    here.sin_addr.s_addr = htonl(onlyHere ? INADDR_LOOPBACK : INADDR_ANY);
    here.sin_port = htons(port);
    if (bind(static_cast<Handle>(handle), reinterpret_cast<const sockaddr*>(&here), sizeof(here)) != 0) {
        Close();
        return false;
    }
    SetOption(handle, SO_BROADCAST, 1);
#ifdef _WIN32
    u_long on = 1;
    ioctlsocket(static_cast<SOCKET>(handle), FIONBIO, &on);
    // Windows reports a message that nobody took as an error of the next Receive. That says nothing about the others
    BOOL off = FALSE;
    DWORD size = 0;
    WSAIoctl(static_cast<SOCKET>(handle), SIO_UDP_CONNRESET, &off, sizeof(off), nullptr, 0, &size, nullptr, nullptr);
#else
    fcntl(static_cast<int>(handle), F_SETFL, fcntl(static_cast<int>(handle), F_GETFL, 0) | O_NONBLOCK);
    // Wi-Fi devices let this go first when many want to send (as for a telephone call)
    const int kind = 0xB8;
    setsockopt(static_cast<int>(handle), IPPROTO_IP, IP_TOS, &kind, sizeof(kind));
#endif
    return true;
}

void Socket::Close() {
    if (handle != kNone) {
#ifdef _WIN32
        closesocket(static_cast<SOCKET>(handle));
#else
        close(static_cast<int>(handle));
#endif
        handle = kNone;
    }
}

void Socket::Send(const Address& to, const void* data, size_t size) {
    sockaddr_in there = {};
    there.sin_family = AF_INET;
    there.sin_addr.s_addr = htonl(to.ip);
    there.sin_port = htons(to.port);
    // (what doesn't get through is sent again anyway)
    (void)sendto(static_cast<Handle>(handle), static_cast<const char*>(data), static_cast<int>(size), 0,
                 reinterpret_cast<const sockaddr*>(&there), sizeof(there));
}

int Socket::Receive(Address& from, void* data, size_t most) {
    sockaddr_in there = {};
    socklen_t length = sizeof(there);
    const auto size = recvfrom(static_cast<Handle>(handle), static_cast<char*>(data), static_cast<int>(most), 0,
                               reinterpret_cast<sockaddr*>(&there), &length);
    if (size < 0) {
        return -1;
    }
    from = { ntohl(there.sin_addr.s_addr), ntohs(there.sin_port) };
    return static_cast<int>(size);
}

void Socket::Wait(int milliseconds) const {
    fd_set set;
    FD_ZERO(&set);
#ifndef _WIN32
    if (handle >= FD_SETSIZE) {
        usleep(1000);
        return;
    }
#endif
    FD_SET(static_cast<Handle>(handle), &set);
    timeval wait = { milliseconds / 1000, (milliseconds % 1000) * 1000 };
    select(static_cast<int>(handle) + 1, &set, nullptr, nullptr, &wait);
}

std::vector<uint32_t> Socket::Everybody() {
    std::vector<uint32_t> all = { kThisDevice, 0xFFFFFFFF };
    for (const Network& network : Networks()) {
        all.push_back(network.own | ~network.mask);
    }
    std::sort(all.begin(), all.end());
    all.erase(std::unique(all.begin(), all.end()), all.end());
    return all;
}

// The address of the usual connection: the one that the system would take for the internet. (A UDP socket only notes the other
// side's address, 198.51.100.1, which belongs to nobody. Nothing is sent)
static uint32_t UsualOwn() {
    uint32_t own = 0;
    if (!StartUp()) {
        return own;
    }
    const auto s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (static_cast<intptr_t>(s) == -1) {
        return own;
    }
    sockaddr_in there = {};
    there.sin_family = AF_INET;
    there.sin_addr.s_addr = htonl((198u << 24) | (51u << 16) | (100u << 8) | 1u);
    there.sin_port = htons(kUsualPort);
    sockaddr_in here = {};
    socklen_t length = sizeof(here);
    if ((connect(s, reinterpret_cast<const sockaddr*>(&there), sizeof(there)) == 0) &&
        (getsockname(s, reinterpret_cast<sockaddr*>(&here), &length) == 0)) {
        own = ntohl(here.sin_addr.s_addr);
    }
#ifdef _WIN32
    closesocket(s);
#else
    close(s);
#endif
    return own;
}

std::vector<uint32_t> Socket::Own() {
    std::vector<uint32_t> all;
    for (const Network& network : Networks()) {
        all.push_back(network.own);
    }
    // The likeliest first: the usual connection's, then those of home networks (192.168.x.x)
    const uint32_t usual = UsualOwn();
    auto place = [usual](uint32_t ip) { return (ip == usual) ? 0 : ((ip >> 16) == 0xC0A8) ? 1 : 2; };
    std::stable_sort(all.begin(), all.end(), [&](uint32_t a, uint32_t b) { return place(a) < place(b); });
    return all;
}

void KeepWiFiAwake(bool on) {
#ifdef __ANDROID__
    // (GameActivity.java, in both apps)
    JNIEnv* env = (JNIEnv*)SDL_AndroidGetJNIEnv();
    jobject activity = (jobject)SDL_AndroidGetActivity();
    if ((env != nullptr) && (activity != nullptr)) {
        jclass kind = env->GetObjectClass(activity);
        jmethodID keep = env->GetMethodID(kind, "keepWiFiAwake", "(Z)V");
        if (keep != nullptr) {
            env->CallVoidMethod(activity, keep, (jboolean)on);
        }
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
        }
        env->DeleteLocalRef(kind);
        env->DeleteLocalRef(activity);
    }
#else
    (void)on;
#endif
}

std::string DeviceName() {
    char name[128] = {};
#ifdef __ANDROID__
    __system_property_get("ro.product.model", name);
#else
    StartUp();
    if (gethostname(name, sizeof(name) - 1) != 0) {
        name[0] = '\0';
    }
#endif
    return (name[0] != '\0') ? name : "A friend";
}

} // namespace Net
