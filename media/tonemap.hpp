// HDR on a screen without HDR: PQ (HDR10) and HLG pictures brought back to normal brightness and colours.
#pragma once
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace ui4 {
/** A few threads that each do a part of the picture. */
class Crew {
public:
    explicit Crew(int n);
    ~Crew();
    void run(const std::function<void(int part, int parts)>& f);         // returns when every part is done
private:
    std::mutex m; std::condition_variable cv, done; const std::function<void(int, int)>* job = nullptr; int turn = 0, busy = 0; bool stop = false; std::vector<std::thread> threads;
};
class ToneMap {
public:
    enum Kind { PQ, HLG };
    explicit ToneMap(Kind k);
    /** Rows of 10-bit YUV 4:4:4 (BT.2020, limited range) to 8-bit pixels. */
    void rows(const uint8_t* const src[3], const int stride[3], int w, int from, int to, uint32_t* out, int pitch, bool blueFirst) const;
private:
    float light[1024], gain[1024]; uint8_t out8[4097];
};
}
