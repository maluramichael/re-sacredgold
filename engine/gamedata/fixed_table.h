#pragma once
// Gemeinsame Prüfung der Tabellen mit PAK-Kopf und Datensätzen fester Länge ab 0x100 ohne Verzeichnis
// (CIF, WPN, MHP; OpenSacred docs/02-data-formats.md §1, Aufbau des Kopfes wie assets/pak.h).
#include <cstdint>
#include <stdexcept>
#include <string>

#include "core/bytes.h"

namespace sacred {

struct FixedTableHeader {
    std::string magic;
    uint8_t version = 0;
    uint32_t count = 0;
};

// Prüft Kennung, Version und dass 0x100 + count * stride genau die Dateigröße ist (wirft sonst).
inline FixedTableHeader read_fixed_header(ByteView file, const char* magic, int version, size_t stride) {
    if (file.size < 0x100) throw std::runtime_error(std::string(magic) + ": Datei zu klein");
    FixedTableHeader h;
    h.magic = std::string(reinterpret_cast<const char*>(file.data), 3);
    h.version = file.read<uint8_t>(3);
    h.count = file.read<uint32_t>(4);
    if (h.magic != magic || h.version != version)
        throw std::runtime_error(std::string(magic) + ": unerwartete Kennung " + h.magic + " v" +
                                 std::to_string(h.version));
    if (0x100 + uint64_t(h.count) * stride != file.size)
        throw std::runtime_error(std::string(magic) + ": Datensätze füllen die Datei nicht genau");
    return h;
}

}  // namespace sacred
