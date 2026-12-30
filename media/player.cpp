#include "media/player.hpp"
#include "core/provider.hpp"
#include "core/text.hpp"
#include "media/tonemap.hpp"
#include <SDL.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <mutex>
#include <thread>
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavfilter/avfilter.h>
#include <libavfilter/buffersink.h>
#include <libavfilter/buffersrc.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/imgutils.h>
#include <libavutil/opt.h>
#include <libavutil/pixdesc.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}

namespace ui4 {
namespace {
constexpr int RATE = 48000, PICTURES = 8;
constexpr double NONE = -1e18;
const char* AGENT = "UltimateIPTV/1.0 (PlayStation 5)";
double seconds() { return (double)SDL_GetPerformanceCounter() / (double)SDL_GetPerformanceFrequency(); }
std::string err(int e) { char b[AV_ERROR_MAX_STRING_SIZE] = ""; av_strerror(e, b, sizeof b); return b; }
int httpStatusOf(int e) {
    if (e == AVERROR_HTTP_BAD_REQUEST) return 400;
    if (e == AVERROR_HTTP_UNAUTHORIZED) return 401;
    if (e == AVERROR_HTTP_FORBIDDEN) return 403;
    if (e == AVERROR_HTTP_NOT_FOUND) return 404;
    if (e == AVERROR_HTTP_TOO_MANY_REQUESTS) return 429;
    if (e == AVERROR_HTTP_OTHER_4XX) return 499;
    if (e == AVERROR_HTTP_SERVER_ERROR) return 500;
    return 0;
}
std::string shortLang(std::string l) {
    static const char* MAP[][2] = { { "dut", "nl" }, { "nld", "nl" }, { "eng", "en" }, { "ger", "de" }, { "deu", "de" }, { "fre", "fr" }, { "fra", "fr" }, { "spa", "es" }, { "ita", "it" }, { "tur", "tr" }, { "por", "pt" }, { "pol", "pl" },
        { "ara", "ar" }, { "rus", "ru" }, { "swe", "sv" }, { "nor", "no" }, { "nob", "no" }, { "dan", "da" }, { "fin", "fi" }, { "ron", "ro" }, { "rum", "ro" }, { "gre", "el" }, { "ell", "el" }, { "hun", "hu" }, { "cze", "cs" }, { "ces", "cs" },
        { "jpn", "ja" }, { "kor", "ko" }, { "chi", "zh" }, { "zho", "zh" }, { "ukr", "uk" }, { "hrv", "hr" }, { "srp", "sr" }, { "bul", "bg" }, { "heb", "he" }, { "hin", "hi" } };
    l = lower(l); for (auto& m : MAP) if (l == m[0]) return m[1];
    return l == "und" || l == "mul" || l == "mis" || l == "zxx" ? "" : l.substr(0, l.find_first_of("-_"));
}
std::string tag(AVDictionary* d, const char* k) { auto* e = av_dict_get(d, k, nullptr, 0); return e ? e->value : ""; }
struct PacketFree { void operator()(AVPacket* p) const { av_packet_free(&p); } };
struct FrameFree { void operator()(AVFrame* f) const { av_frame_free(&f); } };
using Packet = std::unique_ptr<AVPacket, PacketFree>;
using Frame = std::unique_ptr<AVFrame, FrameFree>;
struct Decoder { AVCodecContext* c = nullptr; ~Decoder() { avcodec_free_context(&c); } };

struct Queue {
    struct Item { Packet p; int serial; };                          // p empty: end of the file
    std::deque<Item> items; size_t bytes = 0;
};
struct Sample { double pts; std::vector<int16_t> pcm; size_t used = 0; double left() const { return (double)(pcm.size() - used) / 2 / RATE; } };
struct Cue2 { double from, to; std::string text; std::vector<std::shared_ptr<SubtitleImage>> images; };
}

std::string plainSubtitle(std::string s) {
    for (int commas = 0; commas < 8; commas++) { size_t p = s.find(','); if (p == std::string::npos) return ""; s.erase(0, p + 1); }
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '{') { size_t e = s.find('}', i); if (e != std::string::npos) { if (s.compare(i, e - i, "{\\p1") == 0) return ""; i = e; continue; } }
        if (s[i] == '\\' && i + 1 < s.size() && (s[i + 1] == 'N' || s[i + 1] == 'n')) { o += '\n'; i++; continue; }
        if (s[i] == '\\' && i + 1 < s.size() && s[i + 1] == 'h') { o += ' '; i++; continue; }
        if (s[i] == '<') { size_t e = s.find('>', i); if (e != std::string::npos && e - i < 40) { i = e; continue; } }
        if (s[i] != '\r') o += s[i];
    }
    return trim(o);
}

struct Player::Session {
    // what to play
    std::string url, ownLang; double from = 0; bool live = false, blueFirst = false; Wish wish; std::function<void(const std::string&)> log;
    std::thread worker, before; std::atomic<bool> stop{ false };

    mutable std::mutex m; std::condition_variable cv;               // everything below
    State st = Opening; bool paused = false, waiting = true, eof = false, videoDone = false, audioDone = false; int status = 0;
    int serial = 0; double seekTo = NONE, target = 0, dur = 0;
    Queue video, audio; std::deque<Sample> pcm; double pcmLeft = 0; std::deque<std::shared_ptr<Picture>> pics; std::vector<std::shared_ptr<Picture>> pool;
    bool still = true; double lastRead = NONE, need = 0.8, lastShown = 0, waitSince = 0;
    double clockAt = NONE, clockTime = 0;                           // position clockAt was heard at clockTime
    int vs = -1, as = -1, ss = -1, wantA = -2, wantS = -2, pickA = -2, pickS = -2; std::vector<Track> at, sbt; std::deque<Cue2> cues; std::string what; long shown = 0, dropped = 0; bool hadPicture = false;

    double clock() const {                                          // m held
        if (clockAt == NONE) return target;
        return st == Playing && !waiting && !paused ? clockAt + std::min(seconds() - clockTime, as >= 0 && !(audioDone && pcm.empty()) ? 0.12 : 1e9) : clockAt;
    }
    void setClock(double at) { clockAt = at; clockTime = seconds(); }
    /** Enough to play without stopping again at once? m held. */
    void tryStart() {
        if (!waiting || (vs < 0 && as < 0)) return;
        bool end = eof, late = seconds() - waitSince > 6;
        if (vs >= 0 && pics.empty() && !videoDone && !(as >= 0 && late && pcmLeft > 1)) return;
        if (vs >= 0 && !pics.empty() && as >= 0) while (!pcm.empty() && pcm.front().pts + pcm.front().left() < pics.front()->pts && pics.front()->pts - pcm.front().pts < 10) { pcmLeft -= pcm.front().left(); pcm.pop_front(); cv.notify_all(); }
        if (as >= 0 && pcm.empty() && !audioDone && !late) return;
        double first = as >= 0 && !pcm.empty() ? pcm.front().pts : !pics.empty() ? pics.front()->pts : target;
        bool full = video.bytes + audio.bytes > (40u << 20) || (as >= 0 && pcmLeft > 1.8 && lastRead - first > 5);
        bool anyway = late && (!pcm.empty() || !pics.empty());            // a silent sound track, or a very slow server
        if (!end && !full && !anyway && lastRead - first < need) return;
        if (as >= 0 && pcm.empty()) audioDone = true;
        waiting = false; if (st != Ended && st != Failed) st = Playing;
        setClock(first);
    }
    void starve() { if (waiting || eof) return; waiting = true; waitSince = seconds(); need = std::min(need * 1.6, live ? 5.0 : 6.0); if (st == Playing) st = Buffering; }      // m held
    void clear() {                                                  // m held: after a jump
        serial++; video = {}; audio = {}; pcm.clear(); pcmLeft = 0; recycleAll(); cues.clear(); eof = videoDone = audioDone = false; waiting = still = true; waitSince = seconds(); lastRead = clockAt = NONE; if (st != Failed) st = Buffering; cv.notify_all();
    }
    void recycleAll() { for (auto& p : pics) pool.push_back(p); pics.clear(); }
    std::shared_ptr<Picture> blank() {
        { std::lock_guard l(m); for (size_t i = 0; i < pool.size(); i++) if (pool[i].use_count() == 1) { auto p = pool[i]; pool.erase(pool.begin() + i); return p; } }
        auto p = std::make_shared<Picture>(); p->px.resize((size_t)W * H + 256); return p;
    }

    void hear(int16_t* out, int frames) {
        std::lock_guard l(m); int done = 0;
        if (!waiting && !paused && st == Playing) {
            double at = NONE;
            while (done < frames && !pcm.empty()) {
                auto& s = pcm.front(); int have = (int)(s.pcm.size() - s.used) / 2, n = std::min(have, frames - done);
                if (at == NONE) at = s.pts + (double)s.used / 2 / RATE;
                std::memcpy(out + done * 2, s.pcm.data() + s.used, (size_t)n * 4); s.used += (size_t)n * 2; done += n; pcmLeft -= (double)n / RATE;
                if (s.used >= s.pcm.size()) pcm.pop_front();
            }
            if (at != NONE) setClock(at - (double)frames / RATE);    // the device still plays the buffer before this one
            if (done < frames && as >= 0 && !audioDone) starve();
            cv.notify_all();
        }
        std::memset(out + done * 2, 0, (size_t)(frames - done) * 4);
    }

    // ---- threads
    static int interrupted(void* o) { return ((Session*)o)->stop; }
    bool push(Queue& q, Packet p) {                                 // waits while there is plenty
        std::unique_lock l(m);
        if (p) q.bytes += (size_t)p->size;
        q.items.push_back({ std::move(p), serial }); cv.notify_all(); return true;
    }
    bool take(Queue& q, Queue::Item& it) { std::unique_lock l(m); cv.wait(l, [&] { return stop || quit || !q.items.empty(); }); if (stop || quit) return false; it = std::move(q.items.front()); q.items.pop_front(); if (it.p) q.bytes -= (size_t)it.p->size; cv.notify_all(); return true; }
    bool opened = false; bool quit = false;                                              // ends the decoders of one connection

    void videoThread(AVCodecContext* c, AVRational tb, double start, AVRational rate) {
        SwsContext* sws = nullptr; int sw = 0, sh = 0, sf = -1, scs = -1, srange = -1; int bx = 0, by = 0, bw = W, bh = H;
        AVFilterGraph* graph = nullptr; AVFilterContext *in = nullptr, *out = nullptr;
        Frame f(av_frame_alloc()), g(av_frame_alloc()); int mine = -1; std::unique_ptr<ToneMap> tone; std::unique_ptr<Crew> crew; std::vector<uint8_t> flat; int strc = -1;
        double last = NONE, step = rate.num && rate.den ? av_q2d(av_inv_q(rate)) : 0.04; bool behind = false;
        auto show = [&](AVFrame* v, double pts) {
            {
                std::unique_lock l(m); cv.wait(l, [&] { return stop || quit || serial != mine || (int)pics.size() < PICTURES; });
                if (stop || quit || serial != mine) return;
                double now = clock(); behind = clockAt != NONE && !waiting && pts < now - 0.25;
                if (clockAt != NONE && !waiting && pts < now - 0.06 && pts > now - 10 && dropped % 8 != 7) { dropped++; return; }
            }
            AVRational sar = v->sample_aspect_ratio.num > 0 ? v->sample_aspect_ratio : c->sample_aspect_ratio.num > 0 ? c->sample_aspect_ratio : AVRational{ 1, 1 };
            int cs = v->colorspace == AVCOL_SPC_UNSPECIFIED ? (v->height > 576 ? AVCOL_SPC_BT709 : AVCOL_SPC_SMPTE170M) : v->colorspace, range = v->color_range == AVCOL_RANGE_JPEG || v->format == AV_PIX_FMT_YUVJ420P, trc = v->color_trc == AVCOL_TRC_SMPTE2084 || v->color_trc == AVCOL_TRC_ARIB_STD_B67 ? v->color_trc : 0;
            if (!sws || sw != v->width || sh != v->height || sf != v->format || scs != cs || srange != range || strc != trc) {
                if (trc && strc != trc) { tone = std::make_unique<ToneMap>(trc == AVCOL_TRC_SMPTE2084 ? ToneMap::PQ : ToneMap::HLG); if (!crew) crew = std::make_unique<Crew>(4); log(trc == AVCOL_TRC_SMPTE2084 ? "HDR10 to normal colours" : "HLG to normal colours"); }
                double ratio = (double)v->width * sar.num / sar.den / v->height; bw = W; bh = (int)std::lround(W / ratio) & ~1; if (bh > H) { bh = H; bw = (int)std::lround(H * ratio) & ~31; }
                if (std::abs(bh - H) < 12) bh = H;
                if (std::abs(bw - W) < 12) bw = W;
                bx = (W - bw) / 2 & ~15; by = (H - bh) / 2;
                sws_freeContext(sws); sws = sws_alloc_context();
                av_opt_set_int(sws, "srcw", v->width, 0); av_opt_set_int(sws, "srch", v->height, 0); av_opt_set_int(sws, "src_format", v->format, 0);
                av_opt_set_int(sws, "dstw", bw, 0); av_opt_set_int(sws, "dsth", bh, 0); av_opt_set_int(sws, "dst_format", trc ? AV_PIX_FMT_YUV444P10LE : blueFirst ? AV_PIX_FMT_BGRA : AV_PIX_FMT_RGBA, 0);
                av_opt_set_int(sws, "sws_flags", v->width == bw && v->height == bh ? SWS_POINT : SWS_BILINEAR, 0); av_opt_set_int(sws, "threads", 4, 0);
                if (trc) { auto* k = sws_getCoefficients(SWS_CS_BT2020); sws_setColorspaceDetails(sws, k, range, k, 0, 0, 1 << 16, 1 << 16); }
                else sws_setColorspaceDetails(sws, sws_getCoefficients(cs == AVCOL_SPC_BT2020_NCL ? SWS_CS_BT2020 : cs == AVCOL_SPC_BT709 ? SWS_CS_ITU709 : SWS_CS_ITU601), range, sws_getCoefficients(SWS_CS_DEFAULT), 1, 0, 1 << 16, 1 << 16);
                if (sws_init_context(sws, nullptr, nullptr) < 0) { log("picture format not possible"); sws_freeContext(sws); sws = nullptr; return; }
                sw = v->width; sh = v->height; sf = v->format; scs = cs; srange = range; strc = trc;
                std::lock_guard l(m); for (auto& p : pool) if (p.use_count() == 1) std::fill(p->px.begin(), p->px.end(), 0xFF000000u); pool.clear();
            }
            auto p = blank(); if (bw != W || bh != H) std::fill(p->px.begin(), p->px.end(), 0xFF000000u);
            uint8_t* d[4] = { (uint8_t*)(p->px.data() + (size_t)by * W + bx) }; int ls[4] = { W * 4 };
            if (trc) {
                const int row = (bw * 2 + 63) & ~63; const size_t plane = (size_t)row * bh; if (flat.size() != plane * 3 + 64) flat.resize(plane * 3 + 64);
                uint8_t* base = flat.data() + (-(uintptr_t)flat.data() & 31); uint8_t* t[4] = { base, base + plane, base + plane * 2 }; const int ts[4] = { row, row, row };
                sws_scale(sws, v->data, v->linesize, 0, v->height, t, ts);
                crew->run([&](int i, int n) { tone->rows(t, ts, bw, bh * i / n, bh * (i + 1) / n, (uint32_t*)d[0], W, blueFirst); });
            } else sws_scale(sws, v->data, v->linesize, 0, v->height, d, ls);
            p->pts = pts;
            std::lock_guard l(m); if (serial != mine) { pool.push_back(p); return; }
            pics.push_back(p); cv.notify_all();
        };
        auto timeOf = [&](int64_t ts, AVRational b) { double t = ts == AV_NOPTS_VALUE ? (last == NONE ? target : last + step) : (double)ts * av_q2d(b) - start; last = t; return t; };
        auto handle = [&](AVFrame* v) {
            if (v->pts == AV_NOPTS_VALUE) v->pts = v->best_effort_timestamp;
            if ((v->flags & AV_FRAME_FLAG_INTERLACED) && !graph && v->height <= 1088) {                  // TV channels in 1080i / 576i
                char a[200]; std::snprintf(a, sizeof a, "video_size=%dx%d:pix_fmt=%d:time_base=%d/%d:pixel_aspect=%d/%d", v->width, v->height, v->format, tb.num, tb.den, std::max(0, v->sample_aspect_ratio.num), std::max(1, v->sample_aspect_ratio.den));
                AVFilterContext* d = nullptr; graph = avfilter_graph_alloc(); graph->nb_threads = 4;
                if (avfilter_graph_create_filter(&in, avfilter_get_by_name("buffer"), "in", a, nullptr, graph) < 0 || avfilter_graph_create_filter(&d, avfilter_get_by_name("bwdif"), "d", "mode=send_field:deint=interlaced", nullptr, graph) < 0
                    || avfilter_graph_create_filter(&out, avfilter_get_by_name("buffersink"), "out", nullptr, nullptr, graph) < 0 || avfilter_link(in, 0, d, 0) < 0 || avfilter_link(d, 0, out, 0) < 0 || avfilter_graph_config(graph, nullptr) < 0) { avfilter_graph_free(&graph); in = nullptr; log("deinterlacing not possible"); }
                else log("interlaced picture");
            }
            if (graph && in) {
                if (av_buffersrc_add_frame(in, v) < 0) { avfilter_graph_free(&graph); in = nullptr; return; }
                while (av_buffersink_get_frame(out, g.get()) >= 0) { show(g.get(), timeOf(g->pts, av_buffersink_get_time_base(out))); av_frame_unref(g.get()); }
            } else show(v, timeOf(v->pts, tb));
        };
        Queue::Item it;
        while (take(video, it)) {
            if (it.serial != mine) { avcodec_flush_buffers(c); avfilter_graph_free(&graph); in = nullptr; mine = it.serial; last = NONE; behind = false; }
            c->skip_frame = behind ? AVDISCARD_NONREF : AVDISCARD_DEFAULT;
            avcodec_send_packet(c, it.p.get());
            while (avcodec_receive_frame(c, f.get()) >= 0) { handle(f.get()); av_frame_unref(f.get()); }
            if (!it.p) { std::lock_guard l(m); if (serial == mine) videoDone = true; }
        }
        sws_freeContext(sws); avfilter_graph_free(&graph);
    }
    void audioThread(AVCodecContext* c, AVRational tb, double start) {
        SwrContext* swr = nullptr; Frame f(av_frame_alloc()); int mine = -1, rate = 0, fmt = -1, ch = 0; double next = NONE;
        Queue::Item it;
        while (take(audio, it)) {
            if (it.serial != mine) { avcodec_flush_buffers(c); swr_free(&swr); mine = it.serial; next = NONE; }
            avcodec_send_packet(c, it.p.get());
            while (avcodec_receive_frame(c, f.get()) >= 0) {
                if (!swr || rate != f->sample_rate || fmt != f->format || ch != f->ch_layout.nb_channels) {
                    AVChannelLayout two = AV_CHANNEL_LAYOUT_STEREO, from; if (f->ch_layout.order == AV_CHANNEL_ORDER_UNSPEC) av_channel_layout_default(&from, f->ch_layout.nb_channels); else { from = {}; av_channel_layout_copy(&from, &f->ch_layout); }
                    swr_free(&swr); rate = f->sample_rate; fmt = f->format; ch = f->ch_layout.nb_channels;
                    bool ok = swr_alloc_set_opts2(&swr, &two, AV_SAMPLE_FMT_S16, RATE, &from, (AVSampleFormat)fmt, rate, 0, nullptr) >= 0 && swr_init(swr) >= 0; av_channel_layout_uninit(&from);
                    if (!ok) { swr_free(&swr); av_frame_unref(f.get()); continue; }
                }
                Sample s; int max = swr_get_out_samples(swr, f->nb_samples); s.pcm.resize((size_t)std::max(0, max) * 2); uint8_t* o[1] = { (uint8_t*)s.pcm.data() };
                int n = swr_convert(swr, o, max, (const uint8_t**)f->extended_data, f->nb_samples); s.pcm.resize((size_t)std::max(0, n) * 2);
                int64_t ts = f->best_effort_timestamp; double t = ts == AV_NOPTS_VALUE ? (next == NONE ? target : next) : (double)ts * av_q2d(tb) - start;
                if (next != NONE && std::abs(t - next) < 0.05) t = next;                                 // no jitter in the clock
                s.pts = t; next = t + (double)n / RATE; av_frame_unref(f.get());
                if (n <= 0) continue;
                std::unique_lock l(m); cv.wait(l, [&] { return stop || quit || serial != mine || pcmLeft < 2; });
                if (stop || quit) break;
                if (serial != mine) continue;
                pcmLeft += (double)n / RATE; pcm.push_back(std::move(s)); cv.notify_all();
            }
            if (!it.p) { std::lock_guard l(m); if (serial == mine) audioDone = true; }
        }
        swr_free(&swr);
    }
    static bool openDecoder(Decoder& d, AVStream* s, int threads) {
        const AVCodec* k = avcodec_find_decoder(s->codecpar->codec_id); if (!k) return false;
        avcodec_free_context(&d.c); d.c = avcodec_alloc_context3(k); avcodec_parameters_to_context(d.c, s->codecpar); d.c->pkt_timebase = s->time_base; d.c->thread_count = threads;
        return avcodec_open2(d.c, k, nullptr) >= 0;
    }
    void subtitle(AVCodecContext* c, AVStream* s, AVPacket* p, double start) {
        AVSubtitle sub{}; int got = 0; if (avcodec_decode_subtitle2(c, &sub, &got, p) < 0 || !got) return;
        double t = (p->pts == AV_NOPTS_VALUE ? 0 : (double)p->pts * av_q2d(s->time_base)) - start, from = t + sub.start_display_time / 1000.0;
        double to = sub.end_display_time && sub.end_display_time != UINT32_MAX ? t + sub.end_display_time / 1000.0 : p->duration > 0 ? t + (double)p->duration * av_q2d(s->time_base) : t + 30;
        Cue2 q{ from, to, "", {} };
        int cw = c->width > 0 ? c->width : 720, chh = c->height > 0 ? c->height : 576;
        for (unsigned i = 0; i < sub.num_rects; i++) {
            auto* r = sub.rects[i];
            if (r->ass) { std::string x = plainSubtitle(r->ass); if (!x.empty()) q.text += (q.text.empty() ? "" : "\n") + x; }
            else if (r->type == SUBTITLE_BITMAP && r->data[0] && r->data[1] && r->w > 0 && r->h > 0) {
                auto im = std::make_shared<SubtitleImage>(); double kx = (double)W / cw, ky = (double)H / chh; im->x = (int)(r->x * kx); im->y = (int)(r->y * ky); im->w = std::max(1, (int)(r->w * kx)); im->h = std::max(1, (int)(r->h * ky)); im->px.resize((size_t)im->w * im->h);
                auto* pal = (const uint32_t*)r->data[1];
                auto at4 = [&](int x, int y, float* o, float k) { uint32_t v = pal[r->data[0][std::min(y, r->h - 1) * r->linesize[0] + std::min(x, r->w - 1)]]; float a = (v >> 24) / 255.f * k; o[3] += a * 255; o[2] += (v >> 16 & 255) * a; o[1] += (v >> 8 & 255) * a; o[0] += (v & 255) * a; };
                for (int y = 0; y < im->h; y++) for (int x = 0; x < im->w; x++) { float u = (float)(x / kx), v = (float)(y / ky), fu = u - (int)u, fv = v - (int)v, o[4] = {}; at4((int)u, (int)v, o, (1 - fu) * (1 - fv)); at4((int)u + 1, (int)v, o, fu * (1 - fv)); at4((int)u, (int)v + 1, o, (1 - fu) * fv); at4((int)u + 1, (int)v + 1, o, fu * fv); im->px[(size_t)y * im->w + x] = (uint32_t)o[3] << 24 | (uint32_t)o[2] << 16 | (uint32_t)o[1] << 8 | (uint32_t)o[0]; }
                q.images.push_back(im);
            }
        }
        avsubtitle_free(&sub);
        bool pictures = s->codecpar->codec_id == AV_CODEC_ID_DVB_SUBTITLE || s->codecpar->codec_id == AV_CODEC_ID_HDMV_PGS_SUBTITLE;
        std::lock_guard l(m);
        if (pictures) for (auto& o : cues) if (o.from < from) o.to = std::min(o.to, from);                    // the next one, or an empty one, ends the last
        if (!q.text.empty() || !q.images.empty()) cues.push_back(std::move(q));
        while (cues.size() > 400) cues.pop_front();
    }
    enum Result { Done, Lost };
    Result once(double at) {
        AVFormatContext* ic = avformat_alloc_context(); ic->interrupt_callback = { interrupted, this };
        AVDictionary* o = nullptr;
        av_dict_set(&o, "user_agent", provider.agent().c_str(), 0); av_dict_set(&o, "rw_timeout", "15000000", 0); av_dict_set(&o, "timeout", "15000000", 0);
        if (!live) { av_dict_set(&o, "reconnect", "1", 0); av_dict_set(&o, "reconnect_on_network_error", "1", 0); av_dict_set(&o, "reconnect_delay_max", "8", 0); }
        if (live) { av_dict_set(&o, "probesize", "3000000", 0); av_dict_set(&o, "analyzeduration", "2500000", 0); }
        double t0 = seconds(); int e = avformat_open_input(&ic, provider.route(url).c_str(), nullptr, &o); av_dict_free(&o);
        if (e < 0) { if (!stop) { log("open: " + err(e)); std::lock_guard l(m); status = httpStatusOf(e); } return Lost; }
        if ((e = avformat_find_stream_info(ic, nullptr)) < 0) { log("streams: " + err(e)); avformat_close_input(&ic); return Lost; }
        double start = ic->start_time == AV_NOPTS_VALUE ? 0 : (double)ic->start_time / AV_TIME_BASE;

        Decoder vd, ad, sd; int v = av_find_best_stream(ic, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0), a = -1, s = -1;
        if (v >= 0 && (ic->streams[v]->disposition & AV_DISPOSITION_ATTACHED_PIC)) v = -1;
        std::vector<Track> A, S; bool audioOwn = false;
        for (unsigned i = 0; i < ic->nb_streams; i++) {
            auto* t = ic->streams[i]; auto type = t->codecpar->codec_type; if (type != AVMEDIA_TYPE_AUDIO && type != AVMEDIA_TYPE_SUBTITLE) continue;
            if (!avcodec_find_decoder(t->codecpar->codec_id)) continue;
            Track k{ (int)i, shortLang(tag(t->metadata, "language")), tag(t->metadata, "title") }; if (t->disposition & AV_DISPOSITION_FORCED) k.name += k.name.empty() ? "forced" : " (forced)";
            if (type == AVMEDIA_TYPE_AUDIO) { if (t->codecpar->ch_layout.nb_channels > 2) k.name += (k.name.empty() ? "" : " · ") + std::to_string(t->codecpar->ch_layout.nb_channels - 1) + ".1"; A.push_back(k); } else S.push_back(k);
        }
        { std::lock_guard l(m); a = wantA != -2 ? wantA : pickA; s = wantS != -2 ? wantS : pickS; }      // chosen while watching: also after a lost connection
        auto among = [](const std::vector<Track>& l, int i) { return std::any_of(l.begin(), l.end(), [&](auto& t) { return t.index == i; }); };
        if (!among(A, a)) {
            a = -1; if (!wish.audio.empty()) for (auto& t : A) if (t.lang == wish.audio) { a = t.index; break; }
            if (a < 0) a = av_find_best_stream(ic, AVMEDIA_TYPE_AUDIO, -1, v, nullptr, 0);
            if (!among(A, a)) a = A.empty() ? -1 : A[0].index;
        }
        for (auto& t : A) if (t.index == a) audioOwn = t.lang == ownLang;
        if (s == -2 || (s >= 0 && !among(S, s))) {
            s = -1; std::string l = wish.subtitle.empty() ? (audioOwn || live ? "off" : ownLang) : wish.subtitle;
            if (l != "off") for (auto& t : S) if (t.lang == l && lower(t.name).find("forced") == std::string::npos) { s = t.index; break; }
            log("subtitles: " + (l == "off" ? "off" + std::string(audioOwn ? ", sound is in your language" : "") : s >= 0 ? "track " + std::to_string(s) : "none in your language"));
        }
        if (v >= 0 && !openDecoder(vd, ic->streams[v], 6)) { log("no decoder for the picture"); v = -1; }
        if (a >= 0 && !openDecoder(ad, ic->streams[a], 1)) { log("no decoder for the sound"); a = -1; }
        if (s >= 0 && !openDecoder(sd, ic->streams[s], 1)) s = -1;
        if (v < 0 && a < 0) { log("nothing to play in this stream"); avformat_close_input(&ic); return Lost; }
        std::string about; if (v >= 0) { auto* p = ic->streams[v]->codecpar; about = std::to_string(p->width) + "x" + std::to_string(p->height) + " " + avcodec_get_name(p->codec_id); } if (a >= 0) about += (about.empty() ? "" : ", ") + std::string(avcodec_get_name(ic->streams[a]->codecpar->codec_id));
        log("opened in " + std::to_string((int)((seconds() - t0) * 1000)) + " ms: " + about + ", " + std::to_string(A.size()) + " sound, " + std::to_string(S.size()) + " subtitles");
        opened = true; provider.works();
        if (at > 1 && !live) { int64_t ts = (int64_t)((at + start) * AV_TIME_BASE); if (avformat_seek_file(ic, -1, INT64_MIN, ts, ts, 0) < 0) at = 0; }
        {
            std::lock_guard l(m); clear(); quit = false; vs = v; as = a; ss = s; this->at = A; sbt = S; what = about; status = 0; target = live ? 0 : at; dur = live || ic->duration == AV_NOPTS_VALUE ? 0 : (double)ic->duration / AV_TIME_BASE;
        }
        std::thread tv, ta; if (v >= 0) tv = std::thread([&] { videoThread(vd.c, ic->streams[v]->time_base, start, av_guess_frame_rate(ic, ic->streams[v], nullptr)); });
        auto startAudio = [&] { if (a >= 0) ta = std::thread([&] { audioThread(ad.c, ic->streams[a]->time_base, start); }); }; startAudio();
        Result result = Done; int bad = 0; bool ended = false;
        while (!stop) {
            double jump; int na, ns;
            {
                std::unique_lock l(m);
                auto plenty = [&] { double ahead = lastRead == NONE || clockAt == NONE ? 0 : lastRead - clockAt; return video.bytes + audio.bytes > (64u << 20) || (!live && !waiting && ahead > 60 && video.bytes + audio.bytes > (2u << 20)); };
                cv.wait_for(l, std::chrono::milliseconds(300), [&] { return stop || seekTo != NONE || wantA != -2 || wantS != -2 || (!ended && !plenty()); });
                if (stop) break;
                jump = seekTo; seekTo = NONE; na = wantA; ns = wantS; wantA = wantS = -2;
                if (jump == NONE && na == -2 && ns == -2 && (ended || plenty())) continue;
            }
            if (ns != -2 && ns != s) {
                s = ns >= 0 && among(S, ns) && openDecoder(sd, ic->streams[ns], 1) ? ns : -1;
                std::lock_guard l(m); ss = s; cues.clear(); if (s >= 0 && !live && jump == NONE) jump = clock();
            }
            if (na != -2 && na != a && among(A, na)) {
                { std::lock_guard l(m); quit = true; if (!live && jump == NONE) jump = clock(); cv.notify_all(); }
                if (ta.joinable()) ta.join();
                if (tv.joinable()) tv.join();
                if (openDecoder(ad, ic->streams[na], 1)) a = na; else openDecoder(ad, ic->streams[a], 1);
                { std::lock_guard l(m); quit = false; clear(); as = a; }
                if (v >= 0) tv = std::thread([&] { videoThread(vd.c, ic->streams[v]->time_base, start, av_guess_frame_rate(ic, ic->streams[v], nullptr)); });
                startAudio();
            }
            if (jump != NONE && !live) {
                double was; { std::lock_guard l(m); was = clock(); }
                int64_t ts = (int64_t)((std::max(0.0, jump) + start) * AV_TIME_BASE), low = jump > was + 1 ? (int64_t)((was + 0.5 + start) * AV_TIME_BASE) : INT64_MIN;
                e = avformat_seek_file(ic, -1, low, ts, low == INT64_MIN ? ts : INT64_MAX, 0); if (e < 0) e = av_seek_frame(ic, -1, ts, AVSEEK_FLAG_BACKWARD);
                if (e < 0) log("jump: " + err(e));
                std::lock_guard l(m); if (e >= 0 || ended) clear();
                target = std::max(0.0, jump); need = 0.6; ended = false; bad = 0;
            }
            Packet p(av_packet_alloc()); e = av_read_frame(ic, p.get());
            if (stop) break;
            if (e == AVERROR(EAGAIN)) { SDL_Delay(5); continue; }
            if (e < 0) {
                if (e != AVERROR_EOF && ++bad < 20 && !live && e != AVERROR(ETIMEDOUT)) { SDL_Delay(50); continue; }
                log("end of the stream: " + err(e)); if (live) { result = Lost; std::lock_guard l(m); eof = true; } if (v >= 0) push(video, nullptr); if (a >= 0) push(audio, nullptr);
                if (live) { std::unique_lock l(m); cv.wait_for(l, std::chrono::seconds(8), [&] { return stop || (pics.empty() && pcm.empty() && video.items.empty() && audio.items.empty()); }); break; }
                std::lock_guard l(m); eof = ended = true; continue;
            }
            bad = 0; auto* st2 = ic->streams[p->stream_index];
            if (p->stream_index == s && sd.c) subtitle(sd.c, st2, p.get(), start);
            if (p->stream_index != v && p->stream_index != a) continue;
            int64_t ts = p->dts != AV_NOPTS_VALUE ? p->dts : p->pts;
            if (ts != AV_NOPTS_VALUE && p->stream_index == (a >= 0 ? a : v)) { std::lock_guard l(m); lastRead = (double)ts * av_q2d(st2->time_base) - start; }
            Queue& to = p->stream_index == v ? video : audio; push(to, std::move(p));
        }
        { std::lock_guard l(m); quit = true; cv.notify_all(); }
        if (tv.joinable()) tv.join();
        if (ta.joinable()) ta.join();
        avformat_close_input(&ic); return result;
    }
    void run() {
        if (before.joinable()) before.join();                       // one connection at a time: many providers allow no more
        int server = provider.server(), name = provider.name(), servers = 0, names = 0;
        for (int tries = 0; !stop;) {
            double t = seconds(); long had; { std::lock_guard l(m); had = shown; }
            opened = false; Result r = once(from); if (stop || r == Done) break;
            bool played; { std::lock_guard l(m); played = shown > had; if (played) { need = 1.5; } }
            if (opened) { server = provider.server(); name = provider.name(); servers = names = 0; }
            else {                                                                          // the server does not want this app, or is away: another name, another address
                int code; { std::lock_guard l(m); code = status; } bool more = false;
                if (turnedAway(code) && provider.automatic() && ++names < Provider::NAMES) { provider.name(name + names); more = true; }
                else if (code != 404 && code != 429 && ++servers < provider.count()) { provider.name(name); names = 0; provider.server(server + servers); more = true; }
                if (more) { log("trying another way in"); for (int i = 0; i < 3 && !stop; i++) SDL_Delay(150); continue; }
                provider.name(name); provider.server(server);
            }
            tries = played && seconds() - t > 10 ? 1 : tries + 1; bool give; { std::lock_guard l(m); give = tries >= (live ? 5 : 3) || status == 401 || status == 404; if (give) st = Failed; else if (hadPicture) st = Buffering; }
            if (give) { log("gave up after " + std::to_string(tries)); break; }
            for (int i = 0; i < 5 * tries && !stop; i++) SDL_Delay(150);
        }
        if (!opened && (names || servers)) { provider.name(name); provider.server(server); }
        { std::lock_guard l(m); if (st != Failed && stop) st = Idle; log("closed, " + std::to_string(shown) + " pictures shown, " + std::to_string(dropped) + " skipped"); }
    }
};

struct Player::Sound {
    std::atomic<float> level{ 1 }; std::mutex m; std::shared_ptr<Session> s; SDL_AudioDeviceID dev = 0;
    static void more(void* o, Uint8* out, int n) { auto* me = (Sound*)o; std::shared_ptr<Session> s; { std::lock_guard l(me->m); s = me->s; } if (s) { s->hear((int16_t*)out, n / 4); float v = me->level; if (v < .999f) for (int i = 0; i < n / 2; i++) ((int16_t*)out)[i] = (int16_t)((float)((int16_t*)out)[i] * v); } else std::memset(out, 0, (size_t)n); }
};

Player::Player(bool b, std::function<void(const std::string&)> l) : sound(std::make_unique<Sound>()), blueFirst(b), log(std::move(l)) { av_log_set_level(AV_LOG_QUIET); avformat_network_init(); }
Player::~Player() { close(); if (sound->dev) SDL_CloseAudioDevice(sound->dev); if (now && now->worker.joinable()) now->worker.join(); }
void Player::open(const std::string& url, double from, bool live, Wish wish, const std::string& lang) {
    if (!sound->dev) {
        SDL_AudioSpec want{}, got{}; want.freq = RATE; want.format = AUDIO_S16LSB; want.channels = 2; want.samples = 1024; want.callback = Sound::more; want.userdata = sound.get();
        if (!SDL_WasInit(SDL_INIT_AUDIO)) SDL_InitSubSystem(SDL_INIT_AUDIO);
        sound->dev = SDL_OpenAudioDevice(nullptr, 0, &want, &got, 0);
        if (sound->dev) SDL_PauseAudioDevice(sound->dev, 0); else log(std::string("sound: ") + SDL_GetError());
    }
    auto s = std::make_shared<Session>(); s->url = url; s->from = from; s->live = live; s->wish = std::move(wish); s->ownLang = lang; s->blueFirst = blueFirst; s->log = log; s->target = live ? 0 : from; if (live) s->need = 1.0;
    if (now) { now->stop = true; { std::lock_guard l(now->m); now->cv.notify_all(); } if (now->worker.joinable()) s->before = std::move(now->worker); }
    auto old = now; now = s; { std::lock_guard l(sound->m); sound->s = s; }
    s->worker = std::thread([s, old] { s->run(); });
}
void Player::close() { if (!now) return; now->stop = true; { std::lock_guard l(now->m); now->st = Idle; now->cv.notify_all(); } std::lock_guard l(sound->m); sound->s = nullptr; }
void Player::volume(float v) { sound->level = v; }
void Player::pause(bool on) { if (!now) return; std::lock_guard l(now->m); if (on == now->paused) return; double c = now->clock(); now->paused = on; if (now->clockAt != NONE) now->setClock(c); }
void Player::seek(double t) { if (!now) return; std::lock_guard l(now->m); if (now->live) return; if (now->dur > 0) t = std::min(t, now->dur - 2); now->seekTo = std::max(0.0, t); if (now->st == Ended) now->st = Buffering; now->cv.notify_all(); }
void Player::chooseAudio(int i) { if (!now) return; std::lock_guard l(now->m); now->wantA = now->pickA = i; now->cv.notify_all(); }
void Player::chooseSubtitle(int i) { if (!now) return; std::lock_guard l(now->m); now->wantS = now->pickS = i; now->cv.notify_all(); }
std::shared_ptr<Picture> Player::next() {
    if (!now) return nullptr;
    auto& s = *now; std::lock_guard l(s.m); s.tryStart();
    if (s.eof && !s.live && s.st == Playing && s.pics.empty() && s.pcm.empty() && (s.vs < 0 || s.videoDone) && (s.as < 0 || s.audioDone)) { s.st = Ended; return nullptr; }
    if (s.pics.empty()) { if (s.vs >= 0 && s.as < 0 && !s.waiting && !s.paused && s.st == Playing && !s.videoDone && s.clock() - s.lastShown > 0.5) { double c = s.clock(); s.starve(); s.setClock(c); } return nullptr; }
    std::shared_ptr<Picture> p;
    if (s.waiting || s.paused) { if (!s.still) return nullptr; p = s.pics.front(); s.still = false; s.shown++; s.hadPicture = true; if (s.waiting) return p; s.pics.pop_front(); s.pool.push_back(p); s.cv.notify_all(); return p; }     // after opening or a jump: show at once where we are
    double c = s.clock() + 0.008;
    while (s.pics.size() > 1 && s.pics[1]->pts <= c) { s.pool.push_back(s.pics.front()); s.pics.pop_front(); s.dropped++; s.cv.notify_all(); }
    if (s.pics.front()->pts > c && s.pics.front()->pts < c + 10) return nullptr;
    p = s.pics.front(); s.pics.pop_front(); s.pool.push_back(p); while (s.pool.size() > PICTURES + 3) s.pool.erase(s.pool.begin()); s.cv.notify_all();
    s.shown++; s.still = false; s.hadPicture = true; s.lastShown = p->pts; return p;
}
Player::State Player::state() const { if (!now) return Idle; std::lock_guard l(now->m); return now->paused && now->st == Playing ? Paused : now->st; }
double Player::position() const { if (!now) return 0; std::lock_guard l(now->m); return now->seekTo != NONE ? now->seekTo : std::max(0.0, now->clock()); }
double Player::duration() const { if (!now) return 0; std::lock_guard l(now->m); return now->dur; }
int Player::httpStatus() const { if (!now) return 0; std::lock_guard l(now->m); return now->status; }
std::vector<Track> Player::audioTracks() const { if (!now) return {}; std::lock_guard l(now->m); return now->at; }
std::vector<Track> Player::subtitleTracks() const { if (!now) return {}; std::lock_guard l(now->m); return now->sbt; }
int Player::audioTrack() const { if (!now) return -1; std::lock_guard l(now->m); return now->wantA != -2 ? now->wantA : now->as; }
int Player::subtitleTrack() const { if (!now) return -1; std::lock_guard l(now->m); return now->wantS != -2 ? now->wantS : now->ss; }
std::string Player::subtitleText() const { if (!now) return ""; std::lock_guard l(now->m); double c = now->clock(); std::string o; for (auto& q : now->cues) if (q.from <= c && c < q.to && !q.text.empty()) o += (o.empty() ? "" : "\n") + q.text; return o; }
std::vector<std::shared_ptr<SubtitleImage>> Player::subtitleImages() const { if (!now) return {}; std::lock_guard l(now->m); double c = now->clock(); std::vector<std::shared_ptr<SubtitleImage>> o; for (auto& q : now->cues) if (q.from <= c && c < q.to && !q.images.empty()) o = q.images; return o; }
std::string Player::about() const { if (!now) return ""; std::lock_guard l(now->m); return now->what; }

std::shared_ptr<Image> mediaPicture(const std::string& b) {
    const AVCodec* k = avcodec_find_decoder(AV_CODEC_ID_WEBP); if (!k) return nullptr;
    Decoder d; d.c = avcodec_alloc_context3(k); d.c->thread_count = 1; Packet p(av_packet_alloc()); Frame f(av_frame_alloc()); std::shared_ptr<Image> im;
    if (avcodec_open2(d.c, k, nullptr) < 0 || av_new_packet(p.get(), (int)b.size()) < 0) return nullptr;
    std::memcpy(p->data, b.data(), b.size()); if (avcodec_send_packet(d.c, p.get()) < 0 || avcodec_receive_frame(d.c, f.get()) < 0 || f->width > 8192 || f->height > 8192) return nullptr;
    if (SwsContext* s = sws_getContext(f->width, f->height, (AVPixelFormat)f->format, f->width, f->height, AV_PIX_FMT_BGRA, SWS_BILINEAR, nullptr, nullptr, nullptr)) { im = std::make_shared<Image>(); im->w = f->width; im->h = f->height; im->px.resize((size_t)im->w * im->h); int row = (im->w + 63) & ~31;       // the converter writes in blocks: past the end of a line
        std::vector<uint32_t> t((size_t)row * (im->h + 1)); uint8_t* o[4] = { (uint8_t*)t.data() }; int ls[4] = { row * 4 }; sws_scale(s, f->data, f->linesize, 0, f->height, o, ls); sws_freeContext(s);
        for (int y = 0; y < im->h; y++) std::copy_n(t.data() + (size_t)y * row, im->w, im->px.data() + (size_t)y * im->w); }
    return im;
}
HttpAnswer mediaGet(const std::string& url, size_t maxBytes, int timeout, const std::atomic<bool>* stop) { return mediaRequest({ "GET", url, "", { { "User-Agent", provider.agent() } } }, maxBytes, timeout, stop); }
HttpAnswer mediaRequest(const Request& q, size_t maxBytes, int timeout, const std::atomic<bool>* stop) {
    HttpAnswer a; AVIOContext* io = nullptr; AVDictionary* o = nullptr; std::string us = std::to_string((long long)timeout * 1000000), head, agent = AGENT;
    for (auto& h : q.headers) if (h.first == "User-Agent") agent = h.second; else head += h.first + ": " + h.second + "\r\n";
    av_dict_set(&o, "user_agent", agent.c_str(), 0); av_dict_set(&o, "rw_timeout", us.c_str(), 0); if (!head.empty()) av_dict_set(&o, "headers", head.c_str(), 0);
    if (!q.body.empty()) { static const char* H = "0123456789abcdef"; std::string hex; for (unsigned char c : q.body) { hex += H[c >> 4]; hex += H[c & 15]; } av_dict_set(&o, "post_data", hex.c_str(), 0); }
    if (q.method != "GET") av_dict_set(&o, "method", q.method.c_str(), 0);
    AVIOInterruptCB cb{ [](void* p) { return p && *(const std::atomic<bool>*)p ? 1 : 0; }, (void*)stop };
    int e = avio_open2(&io, q.url.c_str(), AVIO_FLAG_READ, &cb, &o); av_dict_free(&o);
    if (e < 0) { a.status = httpStatusOf(e); a.error = a.status ? "the server answered " + std::to_string(a.status) : "no connection: " + err(e); return a; }
    std::vector<unsigned char> b(65536);
    while ((e = avio_read_partial(io, b.data(), (int)b.size())) > 0) { a.body.append((char*)b.data(), (size_t)e); if (a.body.size() > maxBytes) { a.body.clear(); a.error = "too large"; avio_closep(&io); return a; } }
    avio_closep(&io);
    if (e < 0 && e != AVERROR_EOF) { a.body.clear(); a.error = "the answer was cut off"; return a; }
    a.status = 200; return a;
}
}
