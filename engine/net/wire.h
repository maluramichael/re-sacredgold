#pragma once
// Schreiben und Lesen von Netzpaketen (Paket net, docs/module-net.md): ganze Zahlen little-endian, Kommazahlen als
// IEEE-754 float, Texte mit einem Längenbyte davor (UTF-8, beim Schreiben an einer Zeichengrenze gekürzt).
// Ohne Windows-Header und ohne Abhängigkeit von engine/core: der Master-Server (master_server/) baut diese Datei
// auch unter Linux.
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace sacred::net {

class PacketWriter {
public:
    void u8(uint8_t v) { buf_.push_back(v); }
    void u16(uint16_t v);
    void u32(uint32_t v);
    void u64(uint64_t v);
    void i8(int8_t v) { u8(uint8_t(v)); }
    void f32(float v);
    void bytes(const void* p, size_t n);
    // Längenbyte und höchstens max_bytes Bytes (max_bytes <= 255), an einer UTF-8-Zeichengrenze gekürzt.
    void str(const std::string& s, size_t max_bytes);
    // Mit Nullbytes auf mindestens n Bytes auffüllen.
    void pad_to(size_t n);

    const std::vector<uint8_t>& data() const { return buf_; }
    std::vector<uint8_t>& data() { return buf_; }
    size_t size() const { return buf_.size(); }

private:
    std::vector<uint8_t> buf_;
};

// Liest bis zum Ende; jeder Zugriff hinter das Ende setzt ok() auf false und liefert 0 bzw. leer.
class PacketReader {
public:
    PacketReader(const uint8_t* p, size_t n) : p_(p), n_(n) {}
    explicit PacketReader(const std::vector<uint8_t>& v) : p_(v.data()), n_(v.size()) {}

    uint8_t u8();
    uint16_t u16();
    uint32_t u32();
    uint64_t u64();
    int8_t i8() { return int8_t(u8()); }
    float f32();
    bool bytes(void* out, size_t n);
    // Text mit Längenbyte; länger als max_bytes gilt als Fehler (ok() false).
    std::string str(size_t max_bytes);
    void skip(size_t n);

    bool ok() const { return ok_; }
    size_t remaining() const { return n_ - pos_; }
    size_t position() const { return pos_; }
    const uint8_t* cursor() const { return p_ + pos_; }

private:
    bool need(size_t n);
    const uint8_t* p_;
    size_t n_;
    size_t pos_ = 0;
    bool ok_ = true;
};

// Kürzt einen UTF-8-Text auf höchstens max_bytes Bytes, ohne ein Zeichen zu teilen.
std::string utf8_truncate(const std::string& s, size_t max_bytes);
// Name oder Chatzeile säubern: Steuerzeichen (unter 0x20 und 0x7F) entfernen, kaputte UTF-8-Folgen durch '?'
// ersetzen, Leerzeichen am Rand abschneiden, auf max_bytes kürzen.
std::string clean_text(const std::string& s, size_t max_bytes);

// FNV-1a über Bytes (32 Bit), für die Prüfsumme der Mod-Liste.
uint32_t fnv1a(const void* p, size_t n, uint32_t h = 2166136261u);

}  // namespace sacred::net
