#pragma once
// Faden und Ereignis für Hintergrundarbeit (Nachlader der Welt). Windows: CreateThread und ein Ereignis, weil die
// v141-Laufzeit std::thread auf XP nicht trägt (keine SRW-Sperren und Bedingungsvariablen vor Vista, siehe
// audio/lock.h). Sonst std::thread mit Bedingungsvariable.
#include <cstdint>
#include <functional>
#include <memory>

namespace sacred {

// Ereignis mit selbsttätigem Zurücksetzen: set() weckt einen wartenden Faden, wait() kehrt nach set() oder Ablauf
// der Zeit zurück.
class Event {
public:
    Event();
    ~Event();
    Event(const Event&) = delete;
    Event& operator=(const Event&) = delete;
    Event(Event&&) = delete;
    Event& operator=(Event&&) = delete;
    void set();
    // true, wenn das Ereignis gesetzt wurde, false bei Zeitablauf.
    bool wait(uint32_t timeout_ms);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Ein Faden, der fn ausführt. Der Destruktor wartet auf das Ende (fn muss dann zurückkehren).
class Thread {
public:
    // below_normal: niedrigere Priorität, damit das Spiel flüssig bleibt.
    Thread(std::function<void()> fn, bool below_normal);
    ~Thread();
    Thread(const Thread&) = delete;
    Thread& operator=(const Thread&) = delete;
    Thread(Thread&&) = delete;
    Thread& operator=(Thread&&) = delete;
    void join();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace sacred
