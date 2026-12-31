#pragma once

#include <cstdint>

/**
 * UDP between a Mac and the phones that act as its speakers. Little endian,
 * like every machine involved.
 *
 *   Hello  phone -> Mac   every 50 ms; broadcast until the Mac answers. Subscribes,
 *                         measures the clocks and keeps the phone's Wi-Fi awake.
 *   Pong   Mac -> phone   answer with the Mac's times.
 *   Audio  Mac -> phone   one block of 16-bit stereo plus the block before it, so a
 *                         single lost packet is not heard.
 *
 * All phones play a sample at captureNs + delayUs on the Mac's clock and are thereby
 * in sync with each other; the slowest phone sets delayUs.
 */
namespace net {

constexpr uint16_t kPort = 47800;
constexpr int kBlock = 128;
constexpr uint32_t kHello = 0x31485854, kPong = 0x31505854, kAudio = 0x31415854;

#pragma pack(push, 1)
struct Hello {
    uint32_t magic;
    uint32_t id;
    int64_t sentNs;     // phone clock
    uint32_t needUs;    // delay this phone needs for gapless sound, 0 = not known yet
    uint32_t outputUs;  // its share: from the audio callback to the speaker
    uint32_t lost;      // blocks lost for good
    uint32_t gaps;      // callbacks that had to play silence
    uint8_t side;       // 0 left, 1 stereo, 2 right
    char name[31];
};
struct Pong {
    uint32_t magic;
    uint32_t receivers;
    int64_t sentNs;      // copied from Hello
    int64_t receivedNs;  // Mac clock
    int64_t repliedNs;
};
struct Audio {
    uint32_t magic;
    uint32_t delayUs;
    int64_t frame;      // number of the first frame of the current block
    int64_t captureNs;  // Mac clock, that frame at the input
    uint32_t rate;
    uint16_t frames;    // per block
    uint16_t previous;  // 1: the block before follows the current one
};
#pragma pack(pop)

constexpr int kAudioBytes = static_cast<int>(sizeof(Audio)) + kBlock * 2 * 2 * 2;
static_assert(kAudioBytes <= 1400, "must fit one Wi-Fi packet");

}  // namespace net
