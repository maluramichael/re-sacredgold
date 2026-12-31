// Movie playback on macOS (and Linux) through the FFmpeg libraries installed on the system (libavformat, libavcodec,
// libswscale, libswresample), the counterpart of movie_player.cpp (DirectShow). The movies are WMV3 in ASF with WMA 2
// or WMA Pro sound; macOS has no decoder for any of them. Nothing of FFmpeg is in this repository or in the program
// file: engine/CMakeLists.txt links the libraries weakly, without them the game starts and skips the movies with a line
// in the log (docs/macos.md, "Filme").
//
// A worker thread reads the file and fills two queues, decoded pictures and 16-bit stereo sound. The sound device pulls
// the sound and is the clock, as the audio renderer is in the DirectShow graph; without sound the system clock runs.
// Pictures wait in the queue in the format of the decoder and only those that are shown get converted.
#include "video/movie_player.h"

#include <dlfcn.h>

#include <algorithm>
#include <cmath>
#include <condition_variable>
#include <cstdlib>
#include <deque>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

#include "core/file.h"
#include "core/log.h"
#include "platform/clock.h"
#include "re/sdl/audio_output.h"
#include "video/wmv_file.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/log.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}

namespace sacred {
namespace {

constexpr size_t kQueuedFrames = 12;    // pictures decoded ahead, about half a second
constexpr double kQueuedSound = 0.5;    // seconds of sound decoded ahead
constexpr double kSoundGap = 0.1;       // time stamps of the file may jitter by less than this
constexpr double kMaxSilence = 10;      // longest gap in the sound that gets filled
constexpr double kFrameEpsilon = 1e-3;  // the file counts in milliseconds

struct FormatClose {
    void operator()(AVFormatContext* p) const { avformat_close_input(&p); }
};
struct CodecFree {
    void operator()(AVCodecContext* p) const { avcodec_free_context(&p); }
};
struct FrameFree {
    void operator()(AVFrame* p) const { av_frame_free(&p); }
};
struct PacketFree {
    void operator()(AVPacket* p) const { av_packet_free(&p); }
};
struct SwrFree {
    void operator()(SwrContext* p) const { swr_free(&p); }
};
struct SwsFree {
    void operator()(SwsContext* p) const { sws_freeContext(p); }
};
using FormatPtr = std::unique_ptr<AVFormatContext, FormatClose>;
using CodecPtr = std::unique_ptr<AVCodecContext, CodecFree>;
using FramePtr = std::unique_ptr<AVFrame, FrameFree>;
using PacketPtr = std::unique_ptr<AVPacket, PacketFree>;

struct TimedFrame {
    FramePtr picture;
    double time = 0;
};

std::string av_error(int code) {
    char buf[AV_ERROR_MAX_STRING_SIZE] = {};
    av_strerror(code, buf, sizeof(buf));
    return buf;
}

// Opens the best stream of a type with its decoder. Returns the stream index, or -1 with the reason in why.
int open_stream(AVFormatContext* fmt, AVMediaType type, CodecPtr& out, std::string& why) {
    const int index = av_find_best_stream(fmt, type, -1, -1, nullptr, 0);
    if (index < 0) {
        why = "Strom fehlt in der Datei";
        return -1;
    }
    const AVCodecParameters* par = fmt->streams[index]->codecpar;
    const AVCodec* codec = avcodec_find_decoder(par->codec_id);
    if (!codec) {
        why = std::string("kein Decoder für ") + avcodec_get_name(par->codec_id);
        return -1;
    }
    CodecPtr ctx(avcodec_alloc_context3(codec));
    int rc = ctx ? avcodec_parameters_to_context(ctx.get(), par) : AVERROR(ENOMEM);
    if (rc >= 0) {
        ctx->pkt_timebase = fmt->streams[index]->time_base;
        rc = avcodec_open2(ctx.get(), codec, nullptr);
    }
    if (rc < 0) {
        why = std::string("Decoder ") + codec->name + ": " + av_error(rc);
        return -1;
    }
    out = std::move(ctx);
    return index;
}

// Time of a decoded frame in seconds, fallback if the file gives none.
double frame_time(const AVFrame& f, const AVStream& stream, double fallback) {
    if (f.best_effort_timestamp == AV_NOPTS_VALUE) return fallback;
    return double(f.best_effort_timestamp) * av_q2d(stream.time_base);
}

}  // namespace

struct MoviePlayer::Impl {
    MovieInfo info;
    std::string error;
    MovieOpenOptions opt;

    // Used by the worker while it runs, by the caller otherwise.
    FormatPtr fmt;
    CodecPtr video, sound;
    std::unique_ptr<SwrContext, SwrFree> swr;
    PacketPtr packet;
    int video_index = -1, sound_index = -1;
    double frame_length = 0.04;
    double skip_to = 0;       // pictures before this time are dropped after seeking
    TimedFrame held;          // the last dropped one: still visible if the next picture comes later than skip_to
    bool sound_first = true;  // the next piece of sound is the first one after opening or seeking
    std::vector<int16_t> pcm_piece;

    // Used by the caller only.
    std::unique_ptr<SwsContext, SwsFree> sws;
    std::unique_ptr<re::sdl::AudioOutput> device;
    std::thread worker;

    // Shared by worker, caller and sound device, guarded by lock.
    mutable std::mutex lock;
    std::condition_variable space;
    std::deque<TimedFrame> frames;
    std::deque<int16_t> pcm;  // interleaved left and right
    std::string read_error;
    bool stop = false;
    bool eof = false;
    bool playing = false;
    double decoded_end = 0;  // end of the last decoded picture
    double pcm_end = 0;      // movie time at the end of pcm
    double clock_time = 0;   // movie time at clock_wall
    double clock_wall = 0;
    double clock_span = 0;             // with sound: length of the last piece the device pulled
    mutable double last_position = 0;  // the clock never runs backwards
    uint64_t sound_pulled = 0;         // frames of sound the device has pulled
    int sound_peak = 0;

    ~Impl() { close(); }

    bool plays_sound() const { return sound && opt.audio == MovieAudio::Device; }

    void close();
    bool open_file(const std::string& path, std::string& why);
    void open_sound();
    void start_worker();
    void stop_worker();
    void work();
    bool step();
    void drain(AVCodecContext* codec, bool is_video);
    void push_picture(FramePtr picture);
    void push_sound(const AVFrame& frame);
    void render_sound(int16_t* out, size_t count);
    bool rewind_to(double seconds);
    double position_locked() const;
    bool next_picture(TimedFrame& out);
    bool convert(const AVFrame& picture, Image& out);
};

void MoviePlayer::Impl::close() {
    stop_worker();
    device.reset();  // waits for the callback, so not under the lock
    frames.clear();
    pcm.clear();
    held = TimedFrame();
    sws.reset();
    swr.reset();
    video.reset();
    sound.reset();
    packet.reset();
    fmt.reset();
    video_index = sound_index = -1;
    playing = eof = false;
    read_error.clear();
}

bool MoviePlayer::Impl::open_file(const std::string& path, std::string& why) {
    AVFormatContext* raw = nullptr;
    int rc = avformat_open_input(&raw, ("file:" + re::native_path(path)).c_str(), nullptr, nullptr);
    if (rc < 0) {
        why = "Datei nicht lesbar: " + av_error(rc);
        return false;
    }
    fmt.reset(raw);
    rc = avformat_find_stream_info(raw, nullptr);
    if (rc < 0) {
        why = "Ströme nicht lesbar: " + av_error(rc);
        return false;
    }
    packet.reset(av_packet_alloc());
    video_index = open_stream(raw, AVMEDIA_TYPE_VIDEO, video, why);
    if (video_index < 0 || !packet) return false;

    const AVStream& stream = *raw->streams[video_index];
    info.width = video->width;
    info.height = video->height;
    info.fps = av_q2d(stream.r_frame_rate);
    if (info.fps > 0) frame_length = 1 / info.fps;
    if (raw->duration != AV_NOPTS_VALUE) info.duration = double(raw->duration) / AV_TIME_BASE;
    return true;
}

// Missing sound does not stop the movie, the reason goes to audio_note.
void MoviePlayer::Impl::open_sound() {
    sound_index = open_stream(fmt.get(), AVMEDIA_TYPE_AUDIO, sound, info.audio_note);
    if (sound_index < 0) return;
    AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO;
    SwrContext* raw = nullptr;
    int rc = swr_alloc_set_opts2(&raw, &stereo, AV_SAMPLE_FMT_S16, sound->sample_rate, &sound->ch_layout,
                                 sound->sample_fmt, sound->sample_rate, 0, nullptr);
    swr.reset(raw);
    if (rc >= 0) rc = swr_init(raw);
    if (rc < 0) {
        info.audio_note = "Ton nicht umwandelbar: " + av_error(rc);
        sound.reset();
        sound_index = -1;
        return;
    }
    info.audio = true;
    info.audio_rate = sound->sample_rate;
    info.audio_channels = 2;
    if (opt.audio != MovieAudio::Device || !opt.realtime) return;
    device = std::make_unique<re::sdl::AudioOutput>(
        uint32_t(sound->sample_rate), [this](int16_t* out, size_t count) { render_sound(out, count); },
        "SACRED_BACKGROUND");
}

void MoviePlayer::Impl::start_worker() {
    if (worker.joinable()) return;
    stop = false;
    worker = std::thread([this] { work(); });
}

void MoviePlayer::Impl::stop_worker() {
    {
        const std::lock_guard<std::mutex> guard(lock);
        stop = true;
    }
    space.notify_all();
    if (worker.joinable()) worker.join();
}

void MoviePlayer::Impl::work() {
    while (true) {
        {
            std::unique_lock<std::mutex> guard(lock);
            // Go on while either queue runs low: the file may hold one stream seconds ahead of the other.
            space.wait(guard, [this] {
                return stop || frames.size() < kQueuedFrames ||
                       (device && double(pcm.size()) < kQueuedSound * 2 * info.audio_rate);
            });
            if (stop) return;
        }
        if (!step()) return;
    }
}

// Reads and decodes one packet. false at the end of the file or after a read error.
bool MoviePlayer::Impl::step() {
    const int rc = av_read_frame(fmt.get(), packet.get());
    if (rc < 0) {
        avcodec_send_packet(video.get(), nullptr);
        drain(video.get(), true);
        if (sound) {
            avcodec_send_packet(sound.get(), nullptr);
            drain(sound.get(), false);
        }
        if (held.picture) push_picture(nullptr);
        const std::lock_guard<std::mutex> guard(lock);
        if (rc != AVERROR_EOF) read_error = "Lesefehler: " + av_error(rc);
        eof = true;
        return false;
    }
    // A damaged packet costs its picture, not the movie.
    if (packet->stream_index == video_index) {
        if (avcodec_send_packet(video.get(), packet.get()) >= 0) drain(video.get(), true);
    } else if (sound && packet->stream_index == sound_index) {
        if (avcodec_send_packet(sound.get(), packet.get()) >= 0) drain(sound.get(), false);
    }
    av_packet_unref(packet.get());
    return true;
}

void MoviePlayer::Impl::drain(AVCodecContext* codec, bool is_video) {
    while (true) {
        FramePtr f(av_frame_alloc());
        if (!f || avcodec_receive_frame(codec, f.get()) < 0) return;
        if (is_video)
            push_picture(std::move(f));
        else if (device)
            push_sound(*f);
    }
}

// nullptr: only release the held picture (end of the file).
void MoviePlayer::Impl::push_picture(FramePtr picture) {
    TimedFrame next;
    if (picture) {
        next.time = frame_time(*picture, *fmt->streams[video_index], decoded_end);
        next.picture = std::move(picture);
        if (next.time < skip_to - kFrameEpsilon) {
            held = std::move(next);
            return;
        }
    }
    const bool show_held = held.picture && (!next.picture || next.time > skip_to + kFrameEpsilon);
    const std::lock_guard<std::mutex> guard(lock);
    if (show_held) frames.push_back(std::move(held));
    held = TimedFrame();
    if (!next.picture) return;
    decoded_end = next.time + frame_length;
    frames.push_back(std::move(next));
}

void MoviePlayer::Impl::push_sound(const AVFrame& frame) {
    pcm_piece.resize(size_t(frame.nb_samples) * 2);
    auto* out = reinterpret_cast<uint8_t*>(pcm_piece.data());
    // FFmpeg 6 (Ubuntu 24.04) wants const uint8_t**, FFmpeg 7 const uint8_t* const*: this cast suits both.
    auto** in = const_cast<const uint8_t**>(frame.extended_data);
    const int count = swr_convert(swr.get(), &out, frame.nb_samples, in, frame.nb_samples);
    if (count <= 0) return;

    const double rate = info.audio_rate;
    const std::lock_guard<std::mutex> guard(lock);
    // The first piece is put exactly at its time, later ones follow each other unless the file leaves a real gap.
    const double gap = frame_time(frame, *fmt->streams[sound_index], pcm_end) - pcm_end;
    size_t drop = 0;
    if (sound_first ? gap > 0 : gap > kSoundGap) {
        const size_t silence = size_t((std::min)(gap, kMaxSilence) * rate);
        pcm.insert(pcm.end(), silence * 2, int16_t(0));
        pcm_end += double(silence) / rate;
    } else if (sound_first ? gap < 0 : gap < -kSoundGap) {
        drop = (std::min)(size_t(-gap * rate), size_t(count));
    }
    if (drop == size_t(count)) return;
    sound_first = false;
    pcm.insert(pcm.end(), pcm_piece.begin() + ptrdiff_t(drop * 2), pcm_piece.begin() + ptrdiff_t(count) * 2);
    pcm_end += double(size_t(count) - drop) / rate;
}

// Called by the sound device. If decoding falls behind, the clock waits with the sound; after the last sound it goes
// on.
void MoviePlayer::Impl::render_sound(int16_t* out, size_t count) {
    size_t have = 0;
    {
        const std::lock_guard<std::mutex> guard(lock);
        if (playing) {
            have = (std::min)(count, pcm.size() / 2);
            const auto end = pcm.begin() + ptrdiff_t(have * 2);
            std::copy(pcm.begin(), end, out);
            for (size_t i = 0; i < have * 2; ++i) sound_peak = (std::max)(sound_peak, std::abs(int(out[i])));
            sound_pulled += have;
            pcm.erase(pcm.begin(), end);
            clock_span = double(eof ? count : have) / info.audio_rate;
            clock_time += clock_span;
            clock_wall = now_seconds();
        }
    }
    space.notify_one();
    std::fill(out + have * 2, out + count * 2, int16_t(0));
}

double MoviePlayer::Impl::position_locked() const {
    double t = clock_time;
    if (playing) {
        const double since = now_seconds() - clock_wall;
        // A device plays the piece after the one before it, so what is heard now lies two buffers back.
        t += device ? (std::min)(since, clock_span) - 2 * device->latency_seconds() : since;
    }
    last_position = (std::max)(last_position, t);
    return last_position;
}

// Puts file, decoders, queues and clock to a time. The worker must not run.
bool MoviePlayer::Impl::rewind_to(double seconds) {
    const auto target = int64_t(std::llround(seconds * AV_TIME_BASE));
    if (av_seek_frame(fmt.get(), -1, target, AVSEEK_FLAG_BACKWARD) < 0 &&
        av_seek_frame(fmt.get(), -1, 0, AVSEEK_FLAG_BACKWARD) < 0)
        return false;
    avcodec_flush_buffers(video.get());
    if (sound) avcodec_flush_buffers(sound.get());
    skip_to = seconds;
    held = TimedFrame();
    sound_first = true;
    const std::lock_guard<std::mutex> guard(lock);
    frames.clear();
    pcm.clear();
    eof = false;
    decoded_end = pcm_end = clock_time = last_position = seconds;
    clock_span = 0;
    clock_wall = now_seconds();
    return true;
}

// Without a clock: decodes until there is a picture. false at the end of the movie.
bool MoviePlayer::Impl::next_picture(TimedFrame& out) {
    while (frames.empty() && !eof) step();
    if (frames.empty()) return false;
    out = std::move(frames.front());
    frames.pop_front();
    return true;
}

bool MoviePlayer::Impl::convert(const AVFrame& picture, Image& out) {
    const int w = picture.width, h = picture.height;
    sws.reset(sws_getCachedContext(sws.release(), w, h, AVPixelFormat(picture.format), w, h, AV_PIX_FMT_BGRA,
                                   SWS_BILINEAR | SWS_ACCURATE_RND, nullptr, nullptr, nullptr));
    if (!sws) return false;
    if (out.width != w || out.height != h) out = Image(w, h);
    uint8_t* const planes[] = {reinterpret_cast<uint8_t*>(out.pixels.data())};
    const int strides[] = {w * 4};
    return sws_scale(sws.get(), picture.data, picture.linesize, 0, h, planes, strides) == h;
}

MoviePlayer::MoviePlayer() : impl_(new Impl) {}
MoviePlayer::~MoviePlayer() = default;

bool MoviePlayer::open(const std::string& path, const MovieOpenOptions& opt, std::string* error) {
    impl_ = std::make_unique<Impl>();
    impl_->opt = opt;
    std::string why;
    if (movies_available(&why)) why = wmv_fault(path);
    if (!why.empty() || !impl_->open_file(path, why)) {
        impl_->close();
        impl_->error = why;
        if (error) *error = why;
        return false;
    }
    if (opt.audio != MovieAudio::Off) impl_->open_sound();
    return true;
}

void MoviePlayer::close() {
    impl_->close();
}

bool MoviePlayer::is_open() const {
    return impl_->fmt != nullptr;
}

const MovieInfo& MoviePlayer::info() const {
    return impl_->info;
}

MovieSoundStats MoviePlayer::sound_stats() const {
    MovieSoundStats s;
    if (!impl_->device) return s;
    const std::lock_guard<std::mutex> guard(impl_->lock);
    s.measured = true;
    s.seconds = double(impl_->sound_pulled) / impl_->info.audio_rate;
    s.peak = impl_->sound_peak;
    return s;
}

bool MoviePlayer::play() {
    if (!is_open()) return false;
    if (impl_->opt.realtime) impl_->start_worker();
    const std::lock_guard<std::mutex> guard(impl_->lock);
    if (!impl_->playing) impl_->clock_wall = now_seconds();
    impl_->playing = true;
    return true;
}

bool MoviePlayer::pause() {
    if (!is_open()) return false;
    const std::lock_guard<std::mutex> guard(impl_->lock);
    const double t = impl_->position_locked();
    // With sound clock_time counts the pulled sound and already stands still.
    if (!impl_->device) impl_->clock_time = t;
    impl_->clock_span = 0;
    impl_->playing = false;
    return true;
}

bool MoviePlayer::seek(double seconds) {
    if (!is_open()) return false;
    const bool running = impl_->worker.joinable();
    impl_->stop_worker();
    const bool ok = impl_->rewind_to((std::max)(0.0, seconds));
    if (running) impl_->start_worker();
    return ok;
}

double MoviePlayer::position() const {
    const std::lock_guard<std::mutex> guard(impl_->lock);
    return impl_->position_locked();
}

bool MoviePlayer::finished() {
    if (!is_open()) return true;
    const std::lock_guard<std::mutex> guard(impl_->lock);
    if (!impl_->eof || !impl_->frames.empty()) return false;
    if (!impl_->read_error.empty()) impl_->error = impl_->read_error;
    if (!impl_->opt.realtime) return true;
    return impl_->position_locked() >= (std::max)(impl_->decoded_end, impl_->pcm_end);
}

const std::string& MoviePlayer::error() const {
    return impl_->error;
}

bool MoviePlayer::take_frame(Image& out, double* time) {
    if (!is_open()) return false;
    TimedFrame best;
    if (!impl_->opt.realtime) {
        if (!impl_->next_picture(best)) return false;
    } else {
        const std::lock_guard<std::mutex> guard(impl_->lock);
        const double now = impl_->position_locked();
        while (!impl_->frames.empty() && impl_->frames.front().time <= now) {
            best = std::move(impl_->frames.front());
            impl_->frames.pop_front();
        }
    }
    if (!best.picture) return false;
    impl_->space.notify_one();
    if (time) *time = best.time;
    return impl_->convert(*best.picture, out);
}

bool MoviePlayer::grab_frame_at(double seconds, Image& out, double* frame_time, std::string* error, int timeout_ms) {
    const auto fail = [&](const char* why) {
        if (error) *error = why;
        return false;
    };
    if (!is_open() || impl_->opt.realtime) return fail("nur ohne Uhr möglich");
    if (!impl_->rewind_to((std::max)(0.0, seconds - impl_->frame_length / 2))) return fail("Spulen gescheitert");
    const double deadline = now_seconds() + timeout_ms / 1000.0;
    TimedFrame f;
    while (impl_->next_picture(f)) {
        if (f.time >= impl_->skip_to - kFrameEpsilon) {
            if (frame_time) *frame_time = f.time;
            return impl_->convert(*f.picture, out) || fail("Bild nicht umwandelbar");
        }
        if (now_seconds() > deadline) return fail("Zeitgrenze überschritten");
    }
    return fail("kein Bild mehr an dieser Stelle");
}

bool movies_available(std::string* why) {
    // Weakly linked: a library that is not installed leaves its functions empty, one call each decides.
    for (const char* name : {"av_strerror", "avformat_open_input", "avcodec_open2", "swr_init", "sws_scale"}) {
        if (dlsym(RTLD_DEFAULT, name)) continue;
        if (why) *why = std::string("FFmpeg fehlt (brew install ffmpeg), Funktion ") + name;
        return false;
    }
    av_log_set_level(AV_LOG_QUIET);  // errors come back as codes and go to the game's own log
    return true;
}

}  // namespace sacred
