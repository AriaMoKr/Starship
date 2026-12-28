// @lan: playing together in the home network (CoopNet.h): what the menu shows, and what it can do
#pragma once

#include <string>
#include <vector>

namespace Net {

enum class State { Off, Hosting, Looking, Joining, Joined, Playing };

struct Found {
    std::string name, address;
    int players = 1;
    std::string why; // why one can't join it, or empty
};

// What the menu shows
struct View {
    State state = State::Off;
    std::string note; // what happened last, or what's being waited for
    std::vector<std::string> players;
    std::vector<Found> found;
    std::vector<std::string> own; // this device's addresses
    int me = 0;
    double takes = 0.0;  // milliseconds that a message is on its way
    int stepsLate = 0;   // see Lockstep.h, "ahead"
    double waited = 0.0; // percent of the time in the last seconds
    double looksFor = 0.0; // seconds since the search for a game began
};

View Look();

// Everything that the menu can do. They come back at once
void Host();
void Search();
void Join(const std::string& address);
void Begin(); // the host, once somebody has joined
void Leave();

} // namespace Net
