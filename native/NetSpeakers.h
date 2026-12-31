#pragma once

#include <dispatch/dispatch.h>
#include <netinet/in.h>

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "NetProtocol.h"

/** Mac side of the phone speakers: takes the capture thread's audio, sends it by UDP. */
class NetSpeakers {
public:
    struct Phone {
        uint32_t id = 0;
        std::string name;
        int side = 1;
        double needMs = 0, outputMs = 0;
        uint32_t lost = 0, gaps = 0;
    };

    ~NetSpeakers() { stop(); }

    // App thread.
    bool start(int rate, uint16_t port = net::kPort);
    void stop();
    bool running() const { return mSocket >= 0; }
    std::vector<Phone> phones();
    // From the input to the ear at the phones, 0 while there is none.
    double delaySeconds() const { return mDelayUs.load(std::memory_order_relaxed) * 1e-6; }
    // macOS refuses to send while the local network permission is missing.
    bool blocked() const { return mRefused.load(std::memory_order_relaxed) > 20; }

    // Capture thread; never blocks. seconds = capture time of the first frame.
    void write(const float* left, const float* right, int frames, int64_t frame, double seconds);

private:
    struct Peer {
        Phone phone;
        sockaddr_in address{};
        double seen = 0;
    };
    static constexpr int kRing = 1 << 14;

    void sendLoop();
    void receiveLoop();
    void updateDelay(double now);

    int mSocket = -1;
    int mRate = 44100;
    std::thread mSender, mReceiver;
    std::atomic<bool> mStop{false};
    dispatch_semaphore_t mReady = nullptr;

    std::vector<float> mRing;  // stereo, by frame number
    std::atomic<int64_t> mWritten{0};
    std::atomic<uint32_t> mClockSeq{0};
    std::atomic<int64_t> mClockFrame{0};
    std::atomic<double> mClockSeconds{0};

    std::mutex mMutex;  // peers; never taken by the capture thread
    std::vector<Peer> mPeers;
    std::atomic<uint32_t> mDelayUs{0};
    std::atomic<int> mRefused{0};
};
