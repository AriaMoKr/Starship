#pragma once

// @ar: The game's sound, for the videos that a tablet records of the live view (VRLive.h). In each of its steps the game
// draws its picture first, and then makes the sound for it: so many frames, 32000 of them a second, with one sample for each
// ear. They are counted from the game's start on. With each part of the sound the tablet hears which of its pictures was
// drawn last, and how far the count was then. So it knows what belongs together.
// Of each sample only the difference to the one before it is sent, in 4 bits (IMA ADPCM): that's 0.26 Mbit/s in all.

#include <algorithm>
#include <cstdint>
#include <vector>

namespace VR {
namespace {

class LiveSound {
  public:
    // The message (SOUN in LiveLink.h). channels: how many samples the game makes of each frame, for so many loudspeakers.
    // first: the count at the first frame. id: the tablet's picture that was drawn last, and at: the count then
    std::vector<uint8_t> Pack(const int16_t* samples, int frames, int channels, int64_t first, int64_t id, int64_t at) {
        std::vector<uint8_t> all;
        all.reserve(32 + frames);
        for (const int64_t number : { first, id, at }) {
            for (int i = 0; i < 8; i++) {
                all.push_back((uint8_t)((uint64_t)number >> (8 * i)));
            }
        }
        for (const Ear& ear : ears) {
            all.insert(all.end(), { (uint8_t)ear.last, (uint8_t)(ear.last >> 8), (uint8_t)ear.step, 0 });
        }
        for (const int16_t* frame = samples; frame < samples + (size_t)frames * channels; frame += channels) {
            int left = frame[0], right = frame[(channels > 1) ? 1 : 0];
            if (channels == 6) { // (front left and right, middle, bass, back left and right)
                left += (frame[2] + frame[4]) * 7 / 10;
                right += (frame[2] + frame[5]) * 7 / 10;
            }
            all.push_back((uint8_t)(ears[0].Code(left) | (ears[1].Code(right) << 4)));
        }
        return all;
    }

    void Reset() {
        ears[0] = ears[1] = Ear{};
    }

  private:
    struct Ear {
        int last = 0, step = 0; // the last sample, as the tablet gets it, and how large the differences are now

        int Code(int sample) {
            static constexpr int kSteps[89] = {
                7,     8,     9,     10,    11,    12,    13,    14,    16,    17,    19,    21,    23,    25,    28,
                31,    34,    37,    41,    45,    50,    55,    60,    66,    73,    80,    88,    97,    107,   118,
                130,   143,   157,   173,   190,   209,   230,   253,   279,   307,   337,   371,   408,   449,   494,
                544,   598,   658,   724,   796,   876,   963,   1060,  1166,  1282,  1411,  1552,  1707,  1878,  2066,
                2272,  2499,  2749,  3024,  3327,  3660,  4026,  4428,  4871,  5358,  5894,  6484,  7132,  7845,  8630,
                9493,  10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
            };
            static constexpr int kNext[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };
            const int size = kSteps[step];
            int rest = (std::clamp)(sample, -32768, 32767) - last, code = (rest < 0) ? 8 : 0, change = size >> 3;
            rest = (rest < 0) ? -rest : rest;
            for (int bit = 4, part = size; bit != 0; bit >>= 1, part >>= 1) {
                if (rest >= part) {
                    code |= bit;
                    rest -= part;
                    change += part;
                }
            }
            last = (std::clamp)(last + ((code & 8) ? -change : change), -32768, 32767);
            step = (std::clamp)(step + kNext[code & 7], 0, 88);
            return code;
        }
    };
    Ear ears[2];
};

} // namespace
} // namespace VR
