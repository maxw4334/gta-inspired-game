#pragma once
#include "miniaudio.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <mutex>
#include <string>
#include <random>
#include <thread>
#include <vector>

// Single producer (decoder) and consumer (device). Positions count stereo frames.
class CarRadio {
    using Path = std::filesystem::path;
    static constexpr unsigned capacity = 16384;
    std::vector<float> pcm = std::vector<float>(capacity * 2);
    std::atomic<unsigned> head{0}, tail{0};
    std::atomic<bool> quit{false}, active{false};
    std::thread worker;
    float gain = 0;
    std::mutex naming; std::string name; // of the song that plays

    void stream(Path folder, unsigned rate) {
        using namespace std::chrono_literals;
        std::mt19937 rng(static_cast<unsigned>(std::chrono::steady_clock::now().time_since_epoch().count()));
        std::error_code ec;
        std::filesystem::create_directories(folder, ec);
        Path last;
        while (!quit) {
            if (!active) { std::this_thread::sleep_for(50ms); continue; }
            std::vector<Path> tracks;
            for (std::filesystem::recursive_directory_iterator it(folder, std::filesystem::directory_options::skip_permission_denied, ec), end; !ec && it != end && !quit; it.increment(ec)) {
                std::error_code err;
                if (!it->is_regular_file(err)) continue;
                auto ext = it->path().extension().u8string();
                for (auto& c : ext) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
                if (ext == u8".mp3" || ext == u8".flac" || ext == u8".wav") tracks.push_back(it->path());
            }
            std::shuffle(tracks.begin(), tracks.end(), rng);
            if (tracks.size() > 1 && tracks.front() == last) std::swap(tracks.front(), tracks.back());
            bool played = false;
            for (const auto& file : tracks) {
                if (quit) return;
                auto cfg = ma_decoder_config_init(ma_format_f32, 2, rate);
                ma_decoder decoder{};
#ifdef _WIN32
                if (ma_decoder_init_file_w(file.c_str(), &cfg, &decoder) != MA_SUCCESS) continue;
#else
                if (ma_decoder_init_file(file.c_str(), &cfg, &decoder) != MA_SUCCESS) continue;
#endif
                bool fresh = true;
                while (!quit) {
                    unsigned h = head.load(std::memory_order_relaxed), pos = h % capacity;
                    unsigned freeFrames = capacity - (h - tail.load(std::memory_order_acquire));
                    if (!active || freeFrames < 1024) { std::this_thread::sleep_for(active ? 10ms : 50ms); continue; }
                    ma_uint64 count = 0;
                    auto result = ma_decoder_read_pcm_frames(&decoder, pcm.data() + pos * 2,
                        std::min({freeFrames, capacity - pos, 2048u}), &count);
                    if (count) {
                        head.store(h + unsigned(count), std::memory_order_release);
                        if (last != file) last = file;
                        if (!played) status = Playing;
                        if (fresh) { fresh = false; auto n = file.stem().u8string(); std::lock_guard<std::mutex> l(naming); name.assign(reinterpret_cast<const char*>(n.data()), n.size()); }
                        played = true;
                    }
                    if (!count || result != MA_SUCCESS) break;
                }
                ma_decoder_uninit(&decoder);
            }
            if (!played) status = ec ? Unavailable : tracks.empty() ? Empty : Invalid;
            if (!played) for (int i = 0; i < 40 && !quit; ++i) std::this_thread::sleep_for(50ms);
        }
    }
public:
    enum Status { Scanning, Empty, Unavailable, Invalid, Playing };
    std::atomic<Status> status{Scanning};
    void start(Path folder, unsigned rate) {
        worker = std::thread([this, folder, rate] { stream(folder, rate); });
    }
    ~CarRadio() { quit = true; if (worker.joinable()) worker.join(); }
    void enable(bool on) { active = on; }
    bool on() const { return active; }
    std::string title() { std::lock_guard<std::mutex> l(naming); return name; }
    void read(float* dst, unsigned frames) {
        unsigned t = tail.load(std::memory_order_relaxed);
        unsigned available = head.load(std::memory_order_acquire) - t;
        bool on = active.load();
        for (unsigned i = 0; i < frames; ++i) {
            gain = on && available ? std::min(0.65f, gain + 0.0002f) : std::max(0.f, gain - 0.0002f);
            if (gain > 0 && available) {
                unsigned pos = (t++ % capacity) * 2;
                dst[2*i] = pcm[pos] * gain;
                dst[2*i+1] = pcm[pos+1] * gain;
                --available;
            } else dst[2*i] = dst[2*i+1] = 0;
        }
        tail.store(t, std::memory_order_release);
    }
};

