// @lan: short messages (UDP) between games in the home network, on every system the game runs on
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace Net {

struct Address {
    uint32_t ip = 0; // 192.168.0.1 is 0xC0A80001
    uint16_t port = 0;
    bool operator==(const Address& other) const {
        return (ip == other.ip) && (port == other.port);
    }
    std::string Text() const; // "192.168.0.1", and the port if it isn't the usual one
};

constexpr uint16_t kUsualPort = 47300;
constexpr uint32_t kThisDevice = 0x7F000001; // 127.0.0.1

// Reads "192.168.0.1" or "192.168.0.1:47300". Returns false if it's something else
bool ReadAddress(const std::string& text, Address& address);

class Socket {
  public:
    Socket() = default;
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;
    ~Socket() {
        Close();
    }
    // port 0: any that is free. onlyHere: other devices can't reach it (for tests; no firewall asks about it then)
    bool Open(uint16_t port, bool onlyHere);
    void Close();
    bool IsOpen() const {
        return handle != kNone;
    }
    void Send(const Address& to, const void* data, size_t size);
    // Returns the size of the next message, or -1 if there is none
    int Receive(Address& from, void* data, size_t most);
    // Waits until there is a message, but no longer than so many milliseconds
    void Wait(int milliseconds) const;

    // Where everybody in the home network hears a message: one address for each network that this device is in
    static std::vector<uint32_t> Everybody();
    // This device's own addresses, for people who want to type one in at the other device
    static std::vector<uint32_t> Own();

  private:
    static constexpr intptr_t kNone = -1;
    intptr_t handle = kNone;
};

std::string DeviceName();

// Android, while there's a game together or somebody waits for one: the Wi-Fi passes on what others say to everybody, and
// doesn't nap between two messages
void KeepWiFiAwake(bool on);

} // namespace Net
