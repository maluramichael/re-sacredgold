#include "audio/audio_device.h"

#include "core/background.h"

// NOLINTNEXTLINE(cppcoreguidelines-macro-usage): dsound.h reads this macro
#define DIRECTSOUND_VERSION 0x0800  // Schnittstellen von DirectX 8: auf XP SP3 immer da
#include <mmsystem.h>
#include <dsound.h>
#include <process.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <vector>

#include "core/log.h"

namespace sacred {

uint64_t AudioDevice::frames_written() const {
    return frames_written_;
}

namespace {

constexpr uint32_t kBufferMs = 500;  // Ringpuffer
constexpr uint32_t kAheadMs = 100;   // so weit vor dem Abspielzeiger wird gemischt
constexpr DWORD kServiceMs = 10;

std::string hr_text(const char* what, HRESULT hr) {
    char buf[128];
    std::snprintf(buf, sizeof(buf), "%s fehlgeschlagen (HRESULT 0x%08lX)", what, static_cast<unsigned long>(hr));
    return buf;
}

void check_hr(HRESULT hr, const char* what) {
    if (FAILED(hr)) throw std::runtime_error("DirectSound: " + hr_text(what, hr));
}

}  // namespace

AudioDevice::AudioDevice(HWND window, uint32_t rate, bool silent, bool pumped) : mixer_(rate) {
    QueryPerformanceFrequency(&qpc_freq_);
    if (pumped) {
        log_line("Ton: ohne Gerät, im Takt der Aufnahme");
        return;
    }
    if (silent || background_mode()) {
        log_line(silent ? "Ton: ohne Gerät (still)" : "Ton: ohne Gerät (Hintergrundmodus, core/background.h)");
    } else {
        try {
            open_direct_sound(window);
            output_ = true;
            log_line("Ton: DirectSound %u Hz 16 Bit Stereo, Puffer %u ms, Vorlauf %u ms", mixer_.rate(), kBufferMs,
                     kAheadMs);
        } catch (const std::exception& e) {
            buffer_.reset();
            primary_.reset();
            ds_.reset();
            log_line("Ton aus (läuft still weiter): %s", e.what());
        }
    }
    stop_event_ = CreateEventA(nullptr, TRUE, FALSE, nullptr);
    if (!stop_event_) throw std::runtime_error("Ton: CreateEvent fehlgeschlagen");
    start_thread();
}

void AudioDevice::open_direct_sound(HWND window) {
    check_hr(DirectSoundCreate8(nullptr, ds_.put(), nullptr), "DirectSoundCreate8");
    // PRIORITY erlaubt, das Format des primären Puffers zu setzen; sonst bliebe er bei 22 kHz 8 Bit.
    check_hr(ds_->SetCooperativeLevel(window ? window : GetDesktopWindow(), DSSCL_PRIORITY), "SetCooperativeLevel");

    const uint32_t rate = mixer_.rate();
    WAVEFORMATEX fmt = {};
    fmt.wFormatTag = WAVE_FORMAT_PCM;
    fmt.nChannels = 2;
    fmt.nSamplesPerSec = rate;
    fmt.wBitsPerSample = 16;
    fmt.nBlockAlign = 4;
    fmt.nAvgBytesPerSec = rate * 4;

    DSBUFFERDESC primary = {};
    primary.dwSize = sizeof(primary);
    primary.dwFlags = DSBCAPS_PRIMARYBUFFER;
    if (SUCCEEDED(ds_->CreateSoundBuffer(&primary, primary_.put(), nullptr))) {
        const HRESULT hr = primary_->SetFormat(&fmt);
        if (FAILED(hr)) log_line("Ton: %s, Ausgabe läuft trotzdem", hr_text("Format des primären Puffers", hr).c_str());
    }

    buffer_bytes_ = (rate * kBufferMs / 1000) * 4;
    ahead_bytes_ = (rate * kAheadMs / 1000) * 4;
    DSBUFFERDESC desc = {};
    desc.dwSize = sizeof(desc);
    desc.dwFlags = DSBCAPS_GETCURRENTPOSITION2 | DSBCAPS_GLOBALFOCUS;
    desc.dwBufferBytes = buffer_bytes_;
    desc.lpwfxFormat = &fmt;
    check_hr(ds_->CreateSoundBuffer(&desc, buffer_.put(), nullptr), "CreateSoundBuffer");

    void* p1 = nullptr;
    DWORD n1 = 0;
    check_hr(buffer_->Lock(0, buffer_bytes_, &p1, &n1, nullptr, nullptr, DSBLOCK_ENTIREBUFFER), "Lock");
    std::memset(p1, 0, n1);
    buffer_->Unlock(p1, n1, nullptr, 0);
    check_hr(buffer_->Play(0, 0, DSBPLAY_LOOPING), "Play");
    DWORD play = 0, write = 0;
    check_hr(buffer_->GetCurrentPosition(&play, &write), "GetCurrentPosition");
    write_pos_ = write;
}

void AudioDevice::start_thread() {
    QueryPerformanceCounter(&silent_start_);
    thread_ = reinterpret_cast<HANDLE>(_beginthreadex(nullptr, 0, &AudioDevice::thread_main, this, 0, nullptr));
    if (!thread_) {
        CloseHandle(stop_event_);
        stop_event_ = nullptr;
        throw std::runtime_error("Ton: Faden nicht startbar");
    }
    // Der Mischfaden darf das Bild nicht ausbremsen, aber auch nicht verhungern.
    SetThreadPriority(thread_, THREAD_PRIORITY_ABOVE_NORMAL);
}

AudioDevice::~AudioDevice() {
    if (thread_) {
        SetEvent(stop_event_);
        WaitForSingleObject(thread_, INFINITE);
        CloseHandle(thread_);
    }
    if (stop_event_) CloseHandle(stop_event_);
    if (buffer_) buffer_->Stop();
    mixer_.stop_all();
    log_line("Ton: %.1f s ausgegeben, %u Aussetzer", double(frames_written_) / mixer_.rate(), unsigned(underruns_));
}

unsigned __stdcall AudioDevice::thread_main(void* self) {
    static_cast<AudioDevice*>(self)->run();
    return 0;
}

void AudioDevice::run() {
    while (WaitForSingleObject(stop_event_, kServiceMs) == WAIT_TIMEOUT) {
        try {
            if (output_)
                service();
            else
                service_silent();
        } catch (const std::exception& e) {
            // Gerät weg: ab hier still weiter, damit Töne enden und das Spiel nichts merkt.
            log_line("Ton: Ausgabe beendet, läuft still weiter: %s", e.what());
            output_ = false;
            if (buffer_) buffer_->Stop();
            QueryPerformanceCounter(&silent_start_);
            silent_frames_ = 0;
        }
    }
}

void AudioDevice::service_silent() {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    const uint64_t due =
        uint64_t(double(now.QuadPart - silent_start_.QuadPart) / double(qpc_freq_.QuadPart) * mixer_.rate());
    if (due <= silent_frames_) return;
    // Nach langem Stillstand (Haltepunkt, Ruhezustand) nicht Minuten nachmischen.
    const size_t frames = size_t((std::min<uint64_t>)(due - silent_frames_, mixer_.rate()));
    std::vector<int16_t> scratch(frames * 2);
    mixer_.render(scratch.data(), frames);
    silent_frames_ = due;
}

void AudioDevice::service() {
    DWORD play = 0, write = 0;
    HRESULT hr = buffer_->GetCurrentPosition(&play, &write);
    if (hr == DSERR_BUFFERLOST) {
        // Kann unter XP passieren, wenn eine andere Anwendung das Gerät übernimmt.
        if (FAILED(buffer_->Restore())) return;
        buffer_->Play(0, 0, DSBPLAY_LOOPING);
        hr = buffer_->GetCurrentPosition(&play, &write);
    }
    check_hr(hr, "GetCurrentPosition");

    const uint32_t size = buffer_bytes_;
    auto distance = [size](uint32_t from, uint32_t to) { return (to + size - from) % size; };
    uint32_t queued = distance(play, write_pos_);
    const uint32_t safe = distance(play, write);
    const uint32_t target = (std::max)(ahead_bytes_, safe + ahead_bytes_ / 4);
    // Liegt unsere Schreibposition hinter dem sicheren Schreibzeiger oder hat der Abspielzeiger sie
    // überholt (dann wirkt sie weit voraus), wurde der Puffer leergespielt: dort neu ansetzen.
    if (queued < safe || queued > target) {
        write_pos_ = write;
        queued = safe;
        if (frames_written_ > 0) ++underruns_;  // der erste Abgleich nach Play() zählt nicht
    }
    if (queued >= target) return;
    const uint32_t bytes = (target - queued) & ~3u;
    if (bytes) fill(write_pos_, bytes);
}

void AudioDevice::fill(uint32_t offset, uint32_t bytes) {
    void *p1 = nullptr, *p2 = nullptr;
    DWORD n1 = 0, n2 = 0;
    HRESULT hr = buffer_->Lock(offset, bytes, &p1, &n1, &p2, &n2, 0);
    if (hr == DSERR_BUFFERLOST) {
        if (FAILED(buffer_->Restore())) return;
        buffer_->Play(0, 0, DSBPLAY_LOOPING);
        hr = buffer_->Lock(offset, bytes, &p1, &n1, &p2, &n2, 0);
    }
    check_hr(hr, "Lock");
    mixer_.render(static_cast<int16_t*>(p1), n1 / 4);
    if (p2) mixer_.render(static_cast<int16_t*>(p2), n2 / 4);
    buffer_->Unlock(p1, n1, p2, n2);
    write_pos_ = (offset + n1 + n2) % buffer_bytes_;
    frames_written_ += (n1 + n2) / 4;
}

}  // namespace sacred
