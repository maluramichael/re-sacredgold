#pragma once
#include <cstdint>
#include <vector>

#include "core/bytes.h"

namespace sacred {

// Entpackt einen Deflate-Strom (RFC 1951). Eigene Umsetzung nach dem RFC, ohne zlib.
// expected_size ist nur eine Vorbelegung für den Ausgabepuffer. max_size (0: keine Grenze) bricht ab, sobald mehr
// herauskäme: für Dateien, deren Länge der Aufrufer kennt (Schutz vor aufgeblähten Strömen).
std::vector<uint8_t> inflate_raw(ByteView in, size_t expected_size = 0);

// zlib-Rahmen (RFC 1950): 2 Byte Kopf, Deflate-Strom, Adler-32 am Ende (wird geprüft).
// Sacred packt Texturen (Kopf 0x78 0x9c) und Weltsektoren so (OpenSacred docs/02 §1).
std::vector<uint8_t> zlib_decompress(ByteView in, size_t expected_size = 0, size_t max_size = 0);

}  // namespace sacred
