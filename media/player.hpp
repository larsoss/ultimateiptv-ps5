// Plays a channel, movie or episode: FFmpeg reads and decodes, sound goes to SDL, pictures come out ready for the screen.
#pragma once
#include "core/http.hpp"
#include "ui/canvas.hpp"
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace ui4 {
struct Track { int index = -1; std::string lang, name; };           // lang: "nl", "en"… or empty
struct Picture { std::vector<uint32_t> px; double pts = 0; };       // 1920x1080, in the pixel order of the screen
struct SubtitleImage { int x = 0, y = 0, w = 0, h = 0; std::vector<uint32_t> px; };          // 0xAARRGGBB, colour already multiplied by alpha

class Player {
public:
    static constexpr int W = 1920, H = 1080;
    enum State { Idle, Opening, Buffering, Playing, Paused, Ended, Failed };
    struct Wish { std::string audio, subtitle; };                   // language; subtitle "off" = none, "" = decide yourself
    Player(bool blueFirst, std::function<void(const std::string&)> log);
    ~Player();
    void open(const std::string& url, double from, bool live, Wish wish, const std::string& ownLanguage);
    void close();                                                   // does not wait
    void volume(float v);                                           // 0..1, for falling asleep
    void pause(bool on);
    void seek(double seconds);
    void chooseAudio(int index);
    void chooseSubtitle(int index);                                 // -1: off
    /** The picture to show now, if it is another one than last time. */
    std::shared_ptr<Picture> next();
    State state() const;
    double position() const, duration() const;
    int httpStatus() const;                                         // why it failed; 0: something else
    std::vector<Track> audioTracks() const, subtitleTracks() const;
    int audioTrack() const, subtitleTrack() const;
    std::string subtitleText() const;
    std::vector<std::shared_ptr<SubtitleImage>> subtitleImages() const;
    std::string about() const;                                      // "1920x1080 h264, aac": for the log and the info bar
private:
    struct Session; struct Sound;
    std::shared_ptr<Session> now; std::unique_ptr<Sound> sound;
    bool blueFirst; std::function<void(const std::string&)> log;
};
std::shared_ptr<Image> mediaPicture(const std::string& bytes);        // WebP
/** https over FFmpeg; the core gets it as ui4::secureGet. */
HttpAnswer mediaGet(const std::string& url, size_t maxBytes, int timeoutSec, const std::atomic<bool>* stop);
HttpAnswer mediaRequest(const Request& r, size_t maxBytes, int timeoutSec, const std::atomic<bool>* stop);       // http and https, with headers
std::string plainSubtitle(std::string assEvent);                    // the text of an ASS event without its codes
}
