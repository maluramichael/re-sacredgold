#include "video/movie_player.h"
#include "core/background.h"

#include <windows.h>

#pragma warning(push, 3)
#include <dshow.h>
#include <dvdmedia.h>  // VIDEOINFOHEADER2
#include <mmreg.h>
#pragma warning(pop)

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <vector>

#include "core/log.h"
#include "video/sample_grabber.h"

namespace sacred {
namespace {

using dshow::ISampleGrabber;
using dshow::ISampleGrabberCB;

constexpr double kUnits = 10000000.0;  // REFERENCE_TIME: 100 ns
constexpr size_t kQueueFrames = 4;

template <typename T>
class Com {
public:
    Com() = default;
    Com(const Com&) = delete;
    Com& operator=(const Com&) = delete;
    ~Com() { reset(); }
    void reset() {
        if (p_) p_->Release();
        p_ = nullptr;
    }
    T* get() const { return p_; }
    T* operator->() const { return p_; }
    explicit operator bool() const { return p_ != nullptr; }
    T** put() {
        reset();
        return &p_;
    }
    void** put_void() { return reinterpret_cast<void**>(put()); }

private:
    T* p_ = nullptr;
};

class Lock {
public:
    explicit Lock(CRITICAL_SECTION& cs) : cs_(cs) { EnterCriticalSection(&cs_); }
    ~Lock() { LeaveCriticalSection(&cs_); }
    Lock(const Lock&) = delete;
    Lock& operator=(const Lock&) = delete;

private:
    CRITICAL_SECTION& cs_;
};

std::string hr_text(HRESULT hr) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "HRESULT 0x%08lX", static_cast<unsigned long>(hr));
    return buf;
}

std::wstring widen(const std::string& s) {
    if (s.empty()) return std::wstring();
    const int n = MultiByteToWideChar(CP_ACP, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(size_t(n > 0 ? n : 1), L'\0');
    MultiByteToWideChar(CP_ACP, 0, s.c_str(), -1, &w[0], n);
    w.resize(wcslen(w.c_str()));
    return w;
}

// Medientyp freigeben (FreeMediaType der DirectShow-Basisklassen, die wir nicht benutzen).
void free_media_type(AM_MEDIA_TYPE& mt) {
    if (mt.cbFormat && mt.pbFormat) CoTaskMemFree(mt.pbFormat);
    mt.cbFormat = 0;
    mt.pbFormat = nullptr;
    if (mt.pUnk) mt.pUnk->Release();
    mt.pUnk = nullptr;
}

void delete_media_type(AM_MEDIA_TYPE* mt) {
    if (!mt) return;
    free_media_type(*mt);
    CoTaskMemFree(mt);
}

// Erster Ein- oder Ausgangspin eines Filters.
bool find_pin(IBaseFilter* filter, PIN_DIRECTION dir, IPin** out) {
    Com<IEnumPins> pins;
    if (FAILED(filter->EnumPins(pins.put()))) return false;
    IPin* pin = nullptr;
    while (pins->Next(1, &pin, nullptr) == S_OK) {
        PIN_DIRECTION d;
        if (SUCCEEDED(pin->QueryDirection(&d)) && d == dir) {
            *out = pin;
            return true;
        }
        pin->Release();
    }
    return false;
}

// Haupttyp und Untertyp des ersten angebotenen Medientyps eines Pins.
bool pin_major_type(IPin* pin, GUID& major, GUID& sub) {
    Com<IEnumMediaTypes> types;
    if (FAILED(pin->EnumMediaTypes(types.put()))) return false;
    AM_MEDIA_TYPE* mt = nullptr;
    if (types->Next(1, &mt, nullptr) != S_OK || !mt) return false;
    major = mt->majortype;
    sub = mt->subtype;
    delete_media_type(mt);
    return true;
}

double fps_from_type(const AM_MEDIA_TYPE& mt) {
    REFERENCE_TIME avg = 0;
    if (mt.formattype == FORMAT_VideoInfo && mt.cbFormat >= sizeof(VIDEOINFOHEADER) && mt.pbFormat)
        avg = reinterpret_cast<const VIDEOINFOHEADER*>(mt.pbFormat)->AvgTimePerFrame;
    else if (mt.formattype == FORMAT_VideoInfo2 && mt.cbFormat >= sizeof(VIDEOINFOHEADER2) && mt.pbFormat)
        avg = reinterpret_cast<const VIDEOINFOHEADER2*>(mt.pbFormat)->AvgTimePerFrame;
    return avg > 0 ? kUnits / double(avg) : 0;
}

// COM für den aufrufenden Faden. Merkt sich, ob CoUninitialize fällig ist.
class ComScope {
public:
    ComScope() {
        const HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        // S_FALSE: schon initialisiert (zählt mit); RPC_E_CHANGED_MODE: anderes Modell, trotzdem nutzbar.
        owned_ = hr == S_OK || hr == S_FALSE;
        ok_ = owned_ || hr == RPC_E_CHANGED_MODE;
    }
    ~ComScope() {
        if (owned_) CoUninitialize();
    }
    ComScope(const ComScope&) = delete;
    ComScope& operator=(const ComScope&) = delete;
    bool ok() const { return ok_; }

private:
    bool owned_ = false;
    bool ok_ = false;
};

}  // namespace

struct MoviePlayer::Impl : public ISampleGrabberCB {
    struct Frame {
        Image img;
        double time = 0;
    };

    Impl() { InitializeCriticalSection(&cs); }
    ~Impl() {
        teardown();
        com.reset();  // erst nach dem Freigeben aller Schnittstellen
        if (capture_event) CloseHandle(capture_event);
        DeleteCriticalSection(&cs);
    }

    // IUnknown: das Objekt lebt so lange wie der Graph (teardown löst den Rückruf vor dem Löschen).
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == IID_IUnknown || riid == dshow::kIidSampleGrabberCB) {
            *ppv = static_cast<ISampleGrabberCB*>(this);
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return 2; }
    STDMETHODIMP_(ULONG) Release() override { return 1; }

    // Streaming-Faden: Bild kopieren (RGB32, im Speicher B, G, R, X; Zeilen meist von unten nach oben).
    STDMETHODIMP SampleCB(double sample_time, IMediaSample* sample) override {
        if (!sample || width <= 0 || height <= 0) return S_OK;
        if (sample->IsPreroll() == S_OK) return S_OK;
        BYTE* data = nullptr;
        if (FAILED(sample->GetPointer(&data)) || !data) return S_OK;
        const long len = sample->GetActualDataLength();
        const size_t stride = size_t(width) * 4;
        if (len < 0 || size_t(len) < stride * size_t(height)) return S_OK;
        REFERENCE_TIME t0 = 0, t1 = 0;
        double t = sample_time;
        if (SUCCEEDED(sample->GetTime(&t0, &t1))) t = double(t0) / kUnits;

        Lock lock(cs);
        const double media_time = segment_base + t;
        if (capturing) {
            if (capture_done || media_time < capture_target) return S_OK;
            copy_pixels(data, stride, capture_img);
            capture_time = media_time;
            capture_done = true;
            SetEvent(capture_event);
            return S_OK;
        }
        Frame f;
        if (!pool.empty()) {
            f.img = std::move(pool.back());
            pool.pop_back();
        }
        copy_pixels(data, stride, f.img);
        f.time = media_time;
        if (queue.size() >= kQueueFrames) {
            pool.push_back(std::move(queue.front().img));
            queue.pop_front();
        }
        queue.push_back(std::move(f));
        return S_OK;
    }
    // Audio grabber (SetCallback(this, 1)): the decoded PCM, counted where the device is left out. A sample wider
    // than 16 bits counts with its upper 16.
    STDMETHODIMP BufferCB(double, BYTE* data, long len) override {
        if (!data || len <= 0) return S_OK;
        const Lock lock(cs);
        for (long i = sound_sample_bytes - 2; i >= 0 && i + 1 < len; i += sound_sample_bytes) {
            int16_t v = 0;
            std::memcpy(&v, data + i, sizeof(v));
            sound_peak = (std::max)(sound_peak, std::abs(int(v)));
        }
        sound_bytes += uint64_t(len);
        return S_OK;
    }

    void copy_pixels(const BYTE* data, size_t stride, Image& out) const {
        if (out.width != width || out.height != height) out = Image(width, height);
        for (int y = 0; y < height; ++y) {
            const int src_row = bottom_up ? height - 1 - y : y;
            const uint32_t* src = reinterpret_cast<const uint32_t*>(data + size_t(src_row) * stride);
            uint32_t* dst = &out.pixels[size_t(y) * size_t(width)];
            for (int x = 0; x < width; ++x) dst[x] = src[x] | 0xff000000u;
        }
    }

    void clear_queue() {
        Lock lock(cs);
        while (!queue.empty()) {
            pool.push_back(std::move(queue.front().img));
            queue.pop_front();
        }
    }

    void teardown() {
        if (control) control->Stop();
        if (grabber) grabber->SetCallback(nullptr, 0);
        if (audio_grabber) audio_grabber->SetCallback(nullptr, 1);
        sound_bytes = 0;
        sound_bytes_per_s = 0;
        sound_peak = 0;
        event.reset();
        seeking.reset();
        control.reset();
        filter.reset();
        audio_grabber.reset();
        grabber.reset();
        graph.reset();
        clear_queue();
        open = false;
        finished = false;
    }

    bool fail(std::string* out, const std::string& what) {
        if (out) *out = what;
        teardown();
        return false;
    }

    bool add_filter(const CLSID& clsid, const wchar_t* name, IBaseFilter** out, std::string* err, const char* what) {
        HRESULT hr =
            CoCreateInstance(clsid, nullptr, CLSCTX_INPROC_SERVER, IID_IBaseFilter, reinterpret_cast<void**>(out));
        if (FAILED(hr)) return fail(err, std::string(what) + " fehlt (CoCreateInstance, " + hr_text(hr) + ")");
        hr = graph->AddFilter(*out, name);
        if (FAILED(hr)) return fail(err, std::string(what) + ": AddFilter " + hr_text(hr));
        return true;
    }

    bool build(const std::string& path, const MovieOpenOptions& opt, std::string* error);
    void poll_events();

    std::unique_ptr<ComScope> com;  // COM bleibt initialisiert, solange der Abspieler lebt
    Com<IGraphBuilder> graph;
    Com<IMediaControl> control;
    Com<IMediaSeeking> seeking;
    Com<IMediaEvent> event;
    Com<IMediaFilter> filter;
    Com<ISampleGrabber> grabber;
    Com<ISampleGrabber> audio_grabber;
    MovieInfo info;
    bool open = false;
    bool realtime = true;
    bool finished = false;
    std::string error;

    // Geteilt mit dem Streaming-Faden (unter cs).
    CRITICAL_SECTION cs;
    int width = 0;
    int height = 0;
    bool bottom_up = true;
    double segment_base = 0;  // Filmzeit, bei der die Zeitstempel nach dem letzten Spulen bei 0 beginnen
    std::deque<Frame> queue;
    std::vector<Image> pool;
    bool capturing = false;
    bool capture_done = false;
    double capture_target = 0;
    double capture_time = 0;
    Image capture_img;
    HANDLE capture_event = nullptr;
    uint64_t sound_bytes = 0;   // PCM through the audio grabber since open
    int sound_bytes_per_s = 0;  // 0: no audio grabber, the sound cannot be told
    int sound_sample_bytes = 2;
    int sound_peak = 0;
};

bool MoviePlayer::Impl::build(const std::string& path, const MovieOpenOptions& requested, std::string* err) {
    // Background mode (core/background.h): nothing reaches the device, the sound is decoded and counted instead.
    MovieOpenOptions opt = requested;
    if (background_mode() && opt.audio == MovieAudio::Device) opt.audio = MovieAudio::Decode;
    if (!com) com.reset(new ComScope());
    if (!com->ok()) return fail(err, "COM ließ sich nicht initialisieren");
    realtime = opt.realtime;
    info = MovieInfo();
    finished = false;
    error.clear();

    HRESULT hr =
        CoCreateInstance(CLSID_FilterGraph, nullptr, CLSCTX_INPROC_SERVER, IID_IGraphBuilder, graph.put_void());
    if (FAILED(hr)) return fail(err, "DirectShow fehlt (Filter Graph, " + hr_text(hr) + ")");

    // Quelle: WM ASF Reader ausdrücklich (Windows 11 trägt .wmv nicht unter "Media Type\Extensions" ein),
    // sonst die Wahl des Graphen nach Dateiinhalt.
    const std::wstring wpath = widen(path);
    Com<IBaseFilter> source;
    hr = CoCreateInstance(CLSID_WMAsfReader, nullptr, CLSCTX_INPROC_SERVER, IID_IBaseFilter, source.put_void());
    if (SUCCEEDED(hr)) {
        hr = graph->AddFilter(source.get(), L"WM ASF Reader");
        Com<IFileSourceFilter> fs;
        if (SUCCEEDED(hr)) hr = source->QueryInterface(IID_IFileSourceFilter, fs.put_void());
        if (SUCCEEDED(hr)) hr = fs->Load(wpath.c_str(), nullptr);
        if (FAILED(hr)) {
            log_line("Film: WM ASF Reader lehnt %s ab (%s), versuche AddSourceFilter", path.c_str(),
                     hr_text(hr).c_str());
            graph->RemoveFilter(source.get());
            source.reset();
        }
    } else {
        log_line("Film: WM ASF Reader fehlt (%s), versuche AddSourceFilter", hr_text(hr).c_str());
    }
    if (!source) {
        hr = graph->AddSourceFilter(wpath.c_str(), L"Quelle", source.put());
        if (FAILED(hr))
            return fail(err, "kein Leser für " + path + " (Windows Media Format fehlt?, " + hr_text(hr) + ")");
    }

    // Ausgänge der Quelle nach Haupttyp.
    Com<IPin> video_pin, audio_pin;
    GUID video_sub = GUID_NULL, audio_sub = GUID_NULL;
    {
        Com<IEnumPins> pins;
        if (FAILED(source->EnumPins(pins.put()))) return fail(err, "Quelle ohne Pins");
        IPin* pin = nullptr;
        while (pins->Next(1, &pin, nullptr) == S_OK) {
            PIN_DIRECTION d;
            GUID major = GUID_NULL, sub = GUID_NULL;
            if (SUCCEEDED(pin->QueryDirection(&d)) && d == PINDIR_OUTPUT && pin_major_type(pin, major, sub)) {
                if (major == MEDIATYPE_Video && !video_pin) {
                    *video_pin.put() = pin;
                    video_sub = sub;
                    continue;
                }
                if (major == MEDIATYPE_Audio && !audio_pin) {
                    *audio_pin.put() = pin;
                    audio_sub = sub;
                    continue;
                }
            }
            pin->Release();
        }
    }
    if (!video_pin) return fail(err, "kein Videostrom in " + path);

    // Video: Sample Grabber (RGB32) und Null Renderer.
    Com<IBaseFilter> grabber_filter, null_filter;
    if (!add_filter(dshow::kClsidSampleGrabber, L"Bildabgriff", grabber_filter.put(), err,
                    "Sample Grabber (qedit.dll)"))
        return false;
    hr = grabber_filter->QueryInterface(dshow::kIidSampleGrabber, grabber.put_void());
    if (FAILED(hr)) return fail(err, "ISampleGrabber fehlt (" + hr_text(hr) + ")");
    AM_MEDIA_TYPE want = {};
    want.majortype = MEDIATYPE_Video;
    want.subtype = MEDIASUBTYPE_RGB32;
    want.formattype = FORMAT_VideoInfo;
    grabber->SetMediaType(&want);
    grabber->SetOneShot(FALSE);
    grabber->SetBufferSamples(FALSE);
    if (!add_filter(dshow::kClsidNullRenderer, L"Bildende", null_filter.put(), err, "Null Renderer (qedit.dll)"))
        return false;

    Com<IPin> grab_in, grab_out, null_in;
    if (!find_pin(grabber_filter.get(), PINDIR_INPUT, grab_in.put()) ||
        !find_pin(grabber_filter.get(), PINDIR_OUTPUT, grab_out.put()) ||
        !find_pin(null_filter.get(), PINDIR_INPUT, null_in.put()))
        return fail(err, "Pins des Sample Grabbers fehlen");
    hr = graph->Connect(video_pin.get(), grab_in.get());
    if (FAILED(hr)) {
        char fourcc[5] = {};
        std::memcpy(fourcc, &video_sub.Data1, 4);
        return fail(err, std::string("kein Decoder für Video ") + fourcc + " nach RGB32 (" + hr_text(hr) + ")");
    }
    hr = graph->Connect(grab_out.get(), null_in.get());
    if (FAILED(hr)) return fail(err, "Sample Grabber an Null Renderer: " + hr_text(hr));

    AM_MEDIA_TYPE mt = {};
    if (FAILED(grabber->GetConnectedMediaType(&mt))) return fail(err, "Bildformat unbekannt");
    if (mt.formattype == FORMAT_VideoInfo && mt.cbFormat >= sizeof(VIDEOINFOHEADER) && mt.pbFormat) {
        const BITMAPINFOHEADER& bi = reinterpret_cast<const VIDEOINFOHEADER*>(mt.pbFormat)->bmiHeader;
        Lock lock(cs);
        width = bi.biWidth;
        height = bi.biHeight < 0 ? -bi.biHeight : bi.biHeight;
        bottom_up = bi.biHeight > 0;
    }
    info.fps = fps_from_type(mt);
    free_media_type(mt);
    if (width <= 0 || height <= 0) return fail(err, "Bildgröße unbekannt");
    info.width = width;
    info.height = height;
    if (info.fps <= 0) {
        AM_MEDIA_TYPE src = {};
        if (SUCCEEDED(video_pin->ConnectionMediaType(&src))) {
            info.fps = fps_from_type(src);
            free_media_type(src);
        }
    }
    grabber->SetCallback(this, 0);

    // Ton.
    char tag[16];
    std::snprintf(tag, sizeof(tag), "0x%04lX", static_cast<unsigned long>(audio_sub.Data1 & 0xffff));
    if (!audio_pin) {
        if (opt.audio != MovieAudio::Off) info.audio_note = "kein Tonstrom";
    } else if (opt.audio == MovieAudio::Device) {
        hr = graph->Render(audio_pin.get());
        if (SUCCEEDED(hr)) {
            info.audio = true;
        } else if (hr == VFW_E_NO_AUDIO_HARDWARE) {
            info.audio_note = "kein Tongerät";
        } else {
            info.audio_note = std::string("Ton (Formatkennung ") + tag + ") nicht abspielbar: " + hr_text(hr);
        }
    } else if (opt.audio == MovieAudio::Decode) {
        Com<IBaseFilter> ag, an;
        if (!add_filter(dshow::kClsidSampleGrabber, L"Tonabgriff", ag.put(), err, "Sample Grabber (qedit.dll)"))
            return false;
        if (!add_filter(dshow::kClsidNullRenderer, L"Tonende", an.put(), err, "Null Renderer (qedit.dll)"))
            return false;
        if (FAILED(ag->QueryInterface(dshow::kIidSampleGrabber, audio_grabber.put_void())))
            return fail(err, "ISampleGrabber fehlt");
        AM_MEDIA_TYPE pcm = {};
        pcm.majortype = MEDIATYPE_Audio;
        pcm.subtype = MEDIASUBTYPE_PCM;
        audio_grabber->SetMediaType(&pcm);
        audio_grabber->SetBufferSamples(FALSE);
        Com<IPin> ain, aout, nin;
        find_pin(ag.get(), PINDIR_INPUT, ain.put());
        find_pin(ag.get(), PINDIR_OUTPUT, aout.put());
        find_pin(an.get(), PINDIR_INPUT, nin.put());
        hr = ain ? graph->Connect(audio_pin.get(), ain.get()) : E_FAIL;
        if (SUCCEEDED(hr) && aout && nin) hr = graph->Connect(aout.get(), nin.get());
        if (SUCCEEDED(hr)) {
            info.audio = true;
            AM_MEDIA_TYPE amt = {};
            if (SUCCEEDED(audio_grabber->GetConnectedMediaType(&amt))) {
                if (amt.formattype == FORMAT_WaveFormatEx && amt.cbFormat >= sizeof(WAVEFORMATEX) && amt.pbFormat) {
                    const WAVEFORMATEX* wf = reinterpret_cast<const WAVEFORMATEX*>(amt.pbFormat);
                    info.audio_rate = int(wf->nSamplesPerSec);
                    info.audio_channels = wf->nChannels;
                    sound_bytes_per_s = int(wf->nAvgBytesPerSec);
                    sound_sample_bytes = wf->wBitsPerSample / 8;
                    if (sound_sample_bytes >= 2) audio_grabber->SetCallback(this, 1);
                }
                free_media_type(amt);
            }
        } else {
            info.audio_note = std::string("kein Decoder für Ton (Formatkennung ") + tag + "): " + hr_text(hr);
        }
    }

    if (FAILED(graph->QueryInterface(IID_IMediaControl, control.put_void())) ||
        FAILED(graph->QueryInterface(IID_IMediaSeeking, seeking.put_void())) ||
        FAILED(graph->QueryInterface(IID_IMediaEvent, event.put_void())) ||
        FAILED(graph->QueryInterface(IID_IMediaFilter, filter.put_void())))
        return fail(err, "Steuerschnittstellen des Graphen fehlen");
    // Ohne Uhr: jeder Renderer gibt sofort weiter, der Graph dekodiert so schnell er kann.
    if (!realtime) filter->SetSyncSource(nullptr);

    LONGLONG dur = 0;
    if (SUCCEEDED(seeking->GetDuration(&dur))) info.duration = double(dur) / kUnits;
    {
        Lock lock(cs);
        segment_base = 0;
    }
    open = true;
    return true;
}

void MoviePlayer::Impl::poll_events() {
    if (!event) return;
    long code = 0;
    LONG_PTR p1 = 0, p2 = 0;
    while (event->GetEvent(&code, &p1, &p2, 0) == S_OK) {
        if (code == EC_COMPLETE) {
            finished = true;
        } else if (code == EC_ERRORABORT || code == EC_USERABORT || code == EC_ERROR_STILLPLAYING) {
            finished = true;
            error = "Wiedergabe abgebrochen (Ereignis " + std::to_string(code) + ", " + hr_text(HRESULT(p1)) + ")";
        }
        event->FreeEventParams(code, p1, p2);
    }
}

MoviePlayer::MoviePlayer() : impl_(new Impl()) {}
MoviePlayer::~MoviePlayer() = default;

bool MoviePlayer::open(const std::string& path, const MovieOpenOptions& opt, std::string* error) {
    close();
    return impl_->build(path, opt, error);
}

void MoviePlayer::close() {
    impl_->teardown();
}
bool MoviePlayer::is_open() const {
    return impl_->open;
}
const MovieInfo& MoviePlayer::info() const {
    return impl_->info;
}

MovieSoundStats MoviePlayer::sound_stats() const {
    MovieSoundStats s;
    const Lock lock(impl_->cs);
    if (impl_->sound_bytes_per_s <= 0) return s;
    s.measured = true;
    s.seconds = double(impl_->sound_bytes) / impl_->sound_bytes_per_s;
    s.peak = impl_->sound_peak;
    return s;
}
const std::string& MoviePlayer::error() const {
    return impl_->error;
}

bool MoviePlayer::play() {
    return impl_->open && SUCCEEDED(impl_->control->Run());
}
bool MoviePlayer::pause() {
    return impl_->open && SUCCEEDED(impl_->control->Pause());
}

bool MoviePlayer::seek(double seconds) {
    if (!impl_->open) return false;
    LONGLONG t = LONGLONG(std::llround(seconds * kUnits));
    const HRESULT hr =
        impl_->seeking->SetPositions(&t, AM_SEEKING_AbsolutePositioning, nullptr, AM_SEEKING_NoPositioning);
    if (FAILED(hr)) return false;
    {
        Lock lock(impl_->cs);
        impl_->segment_base = seconds;
    }
    impl_->clear_queue();
    impl_->finished = false;
    return true;
}

double MoviePlayer::position() const {
    if (!impl_->open) return 0;
    LONGLONG t = 0;
    if (FAILED(impl_->seeking->GetCurrentPosition(&t))) return 0;
    return double(t) / kUnits;
}

bool MoviePlayer::finished() {
    impl_->poll_events();
    return impl_->finished;
}

bool MoviePlayer::take_frame(Image& out, double* time) {
    if (!impl_->open) return false;
    const double now = impl_->realtime ? position() + 0.005 : 1e30;
    Lock lock(impl_->cs);
    bool got = false;
    while (!impl_->queue.empty() && impl_->queue.front().time <= now) {
        Impl::Frame& f = impl_->queue.front();
        std::swap(out, f.img);  // out bekommt das Bild, sein alter Speicher geht in den Vorrat
        if (time) *time = f.time;
        if (!f.img.empty()) impl_->pool.push_back(std::move(f.img));
        impl_->queue.pop_front();
        got = true;
    }
    return got;
}

bool MoviePlayer::grab_frame_at(double seconds, Image& out, double* frame_time, std::string* error, int timeout_ms) {
    Impl& m = *impl_;
    if (!m.open) {
        if (error) *error = "kein Film offen";
        return false;
    }
    if (m.realtime) {
        if (error) *error = "grab_frame_at nur ohne Uhr (realtime = false)";
        return false;
    }
    if (!m.capture_event) m.capture_event = CreateEventA(nullptr, TRUE, FALSE, nullptr);
    m.control->Stop();
    m.clear_queue();
    const double half = m.info.fps > 0 ? 0.5 / m.info.fps : 0.02;
    {
        Lock lock(m.cs);
        m.capturing = true;
        m.capture_done = false;
        m.capture_target = seconds - half;
    }
    ResetEvent(m.capture_event);
    bool ok = seek(seconds) && SUCCEEDED(m.control->Run());
    if (!ok && error) *error = "Spulen oder Starten fehlgeschlagen";
    const DWORD start = GetTickCount();
    while (ok) {
        if (WaitForSingleObject(m.capture_event, 10) == WAIT_OBJECT_0) break;
        if (finished()) {
            ok = false;
            if (error) *error = m.error.empty() ? "Filmende vor der gesuchten Stelle" : m.error;
        } else if (GetTickCount() - start > DWORD(timeout_ms)) {
            ok = false;
            if (error) *error = "Zeitüberschreitung beim Dekodieren";
        }
    }
    m.control->Stop();
    Lock lock(m.cs);
    m.capturing = false;
    if (!ok || !m.capture_done) return false;
    std::swap(out, m.capture_img);
    if (frame_time) *frame_time = m.capture_time;
    return true;
}

bool movies_available(std::string* why) {
    ComScope com;
    if (!com.ok()) {
        if (why) *why = "COM ließ sich nicht initialisieren";
        return false;
    }
    struct Probe {
        const CLSID* clsid;
        const char* name;
    };
    const Probe probes[] = {
        {&CLSID_FilterGraph, "Filter Graph (quartz.dll)"},
        {&CLSID_WMAsfReader, "WM ASF Reader (qasf.dll)"},
        {&dshow::kClsidSampleGrabber, "Sample Grabber (qedit.dll)"},
        {&dshow::kClsidNullRenderer, "Null Renderer (qedit.dll)"},
    };
    for (const Probe& p : probes) {
        IUnknown* u = nullptr;
        const HRESULT hr =
            CoCreateInstance(*p.clsid, nullptr, CLSCTX_INPROC_SERVER, IID_IUnknown, reinterpret_cast<void**>(&u));
        if (FAILED(hr)) {
            if (why) *why = std::string(p.name) + " fehlt (" + hr_text(hr) + ")";
            return false;
        }
        u->Release();
    }
    return true;
}

}  // namespace sacred
