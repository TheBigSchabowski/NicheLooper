#include "NetSpeakers.h"

#include <arpa/inet.h>
#include <fcntl.h>
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <mach/thread_policy.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstring>

namespace {

constexpr double kForgetAfter = 2.0;  // seconds without a Hello

double macSeconds() {
    static const double scale = [] {
        mach_timebase_info_data_t info;
        mach_timebase_info(&info);
        return 1e-9 * info.numer / info.denom;
    }();
    return static_cast<double>(mach_absolute_time()) * scale;
}

int64_t ns(double seconds) { return static_cast<int64_t>(std::llround(seconds * 1e9)); }

// Same scheduling class as CoreAudio's own threads.
void makeRealtime(double periodSeconds) {
    mach_timebase_info_data_t info;
    mach_timebase_info(&info);
    const double ticks = 1e9 * info.denom / info.numer;
    thread_time_constraint_policy_data_t policy{};
    policy.period = static_cast<uint32_t>(periodSeconds * ticks);
    policy.computation = static_cast<uint32_t>(0.0003 * ticks);
    policy.constraint = static_cast<uint32_t>(0.001 * ticks);
    policy.preemptible = 1;
    thread_policy_set(pthread_mach_thread_np(pthread_self()), THREAD_TIME_CONSTRAINT_POLICY,
                      reinterpret_cast<thread_policy_t>(&policy), THREAD_TIME_CONSTRAINT_POLICY_COUNT);
}

}  // namespace

bool NetSpeakers::start(int rate, uint16_t port) {
    stop();
    const int s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) {
        return false;
    }
    // No SO_REUSEADDR: a second sender would silently take the phones away.
    // Voice queue on the Wi-Fi, ahead of downloads.
    const int voice = NET_SERVICE_TYPE_VO;
    setsockopt(s, SOL_SOCKET, SO_NET_SERVICE_TYPE, &voice, sizeof voice);
    const int tos = 0xB8;
    setsockopt(s, IPPROTO_IP, IP_TOS, &tos, sizeof tos);
    fcntl(s, F_SETFL, O_NONBLOCK);
    sockaddr_in here{};
    here.sin_family = AF_INET;
    here.sin_port = htons(port);
    here.sin_addr.s_addr = INADDR_ANY;
    if (bind(s, reinterpret_cast<sockaddr*>(&here), sizeof here) != 0) {
        close(s);
        return false;
    }
    mRate = rate;
    mRing.assign(kRing * 2, 0.0f);
    mWritten.store(0);
    mClockSeq.store(0);
    mDelayUs.store(0);
    mRefused.store(0);
    mStop.store(false);
    mReady = dispatch_semaphore_create(0);
    mSocket = s;
    mSender = std::thread([this] { sendLoop(); });
    mReceiver = std::thread([this] { receiveLoop(); });
    return true;
}

void NetSpeakers::stop() {
    if (mSocket < 0) {
        return;
    }
    mStop.store(true);
    dispatch_semaphore_signal(mReady);
    mSender.join();
    mReceiver.join();
    close(mSocket);
    mSocket = -1;
    mPeers.clear();
    mDelayUs.store(0);
}

std::vector<NetSpeakers::Phone> NetSpeakers::phones() {
    const std::lock_guard<std::mutex> lock(mMutex);
    std::vector<Phone> list;
    for (const Peer& peer : mPeers) {
        list.push_back(peer.phone);
    }
    return list;
}

void NetSpeakers::write(const float* left, const float* right, int frames, int64_t frame, double seconds) {
    for (int i = 0; i < frames; ++i) {
        const auto at = static_cast<size_t>((frame + i) & (kRing - 1)) * 2;
        mRing[at] = left[i];
        mRing[at + 1] = right[i];
    }
    const uint32_t seq = mClockSeq.load(std::memory_order_relaxed);
    mClockSeq.store(seq + 1);
    mClockFrame.store(frame);
    mClockSeconds.store(seconds);
    mClockSeq.store(seq + 2);
    mWritten.store(frame + frames, std::memory_order_release);
    dispatch_semaphore_signal(mReady);
}

void NetSpeakers::sendLoop() {
    pthread_setname_np("NicheLooper net send");
    makeRealtime(static_cast<double>(net::kBlock) / mRate);
    std::vector<uint8_t> packet(net::kAudioBytes, 0);
    auto* head = reinterpret_cast<net::Audio*>(packet.data());
    auto* current = reinterpret_cast<int16_t*>(packet.data() + sizeof(net::Audio));
    int16_t* previous = current + net::kBlock * 2;
    int64_t next = -1;  // first frame of the next packet
    bool chained = false;
    float envelope = 0.0f;
    const float release = static_cast<float>(std::exp(-1.0 / (0.12 * mRate)));
    std::vector<sockaddr_in> targets;
    while (!mStop.load()) {
        dispatch_semaphore_wait(mReady, dispatch_time(DISPATCH_TIME_NOW, 100 * NSEC_PER_MSEC));
        const int64_t written = mWritten.load(std::memory_order_acquire);
        if (next < 0 || written - next > kRing / 2 || written < next) {
            next = written;
            chained = false;
        }
        while (written - next >= net::kBlock) {
            uint32_t seq;
            int64_t clockFrame;
            double clockSeconds;
            do {
                seq = mClockSeq.load();
                clockFrame = mClockFrame.load();
                clockSeconds = mClockSeconds.load();
            } while ((seq & 1u) != 0 || mClockSeq.load() != seq);

            std::copy_n(current, net::kBlock * 2, previous);
            // Limiter linked over both channels, so the stereo image stays put.
            for (int i = 0; i < net::kBlock; ++i) {
                const auto at = static_cast<size_t>((next + i) & (kRing - 1)) * 2;
                const float l = mRing[at], r = mRing[at + 1];
                envelope = std::max({std::fabs(l), std::fabs(r), envelope * release});
                const float gain = 32767.0f * (envelope > 0.94f ? 0.94f / envelope : 1.0f);
                current[2 * i] = static_cast<int16_t>(std::lrintf(l * gain));
                current[2 * i + 1] = static_cast<int16_t>(std::lrintf(r * gain));
            }
            *head = {net::kAudio, mDelayUs.load(std::memory_order_relaxed), next,
                     ns(clockSeconds + static_cast<double>(next - clockFrame) / mRate),
                     static_cast<uint32_t>(mRate), net::kBlock, static_cast<uint16_t>(chained)};
            chained = true;
            next += net::kBlock;
            targets.clear();
            {
                const std::lock_guard<std::mutex> lock(mMutex);
                for (const Peer& peer : mPeers) {
                    targets.push_back(peer.address);
                }
            }
            for (const sockaddr_in& to : targets) {
                if (sendto(mSocket, packet.data(), packet.size(), 0, reinterpret_cast<const sockaddr*>(&to),
                           sizeof to) >= 0) {
                    mRefused.store(0, std::memory_order_relaxed);
                } else if (errno == EHOSTUNREACH || errno == EPERM) {
                    mRefused.fetch_add(1, std::memory_order_relaxed);
                }
            }
        }
    }
}

void NetSpeakers::receiveLoop() {
    pthread_setname_np("NicheLooper net receive");
    pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
    while (!mStop.load()) {
        pollfd waiting{mSocket, POLLIN, 0};
        poll(&waiting, 1, 100);
        for (;;) {
            net::Hello hello;
            sockaddr_in from{};
            socklen_t size = sizeof from;
            const ssize_t got = recvfrom(mSocket, &hello, sizeof hello, 0, reinterpret_cast<sockaddr*>(&from), &size);
            const double now = macSeconds();
            if (got < 0) {
                break;
            }
            if (got != sizeof hello || hello.magic != net::kHello) {
                continue;
            }
            hello.name[sizeof hello.name - 1] = 0;
            uint32_t count = 0;
            {
                const std::lock_guard<std::mutex> lock(mMutex);
                auto peer = std::find_if(mPeers.begin(), mPeers.end(),
                                         [&](const Peer& p) { return p.phone.id == hello.id; });
                if (peer == mPeers.end()) {
                    if (mPeers.size() >= 8) {
                        continue;
                    }
                    peer = mPeers.insert(mPeers.end(), Peer{});
                }
                peer->phone = {hello.id, hello.name, std::min<int>(hello.side, 2), hello.needUs / 1000.0,
                               hello.outputUs / 1000.0, hello.lost, hello.gaps};
                peer->address = from;
                peer->seen = now;
                count = static_cast<uint32_t>(mPeers.size());
            }
            const net::Pong pong{net::kPong, count, hello.sentNs, ns(now), ns(macSeconds())};
            sendto(mSocket, &pong, sizeof pong, 0, reinterpret_cast<sockaddr*>(&from), size);
        }
        updateDelay(macSeconds());
    }
}

void NetSpeakers::updateDelay(double now) {
    const std::lock_guard<std::mutex> lock(mMutex);
    mPeers.erase(std::remove_if(mPeers.begin(), mPeers.end(),
                                [&](const Peer& p) { return now - p.seen > kForgetAfter; }),
                 mPeers.end());
    double need = 0;
    for (const Peer& peer : mPeers) {
        // A phone that is still measuring starts out with a generous guess.
        need = std::max(need, peer.phone.needMs > 0 ? peer.phone.needMs : 80.0);
    }
    mDelayUs.store(static_cast<uint32_t>(std::min(need, 250.0) * 1000.0), std::memory_order_relaxed);
}
