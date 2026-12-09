#pragma once
#include <cstdint>
#include <vector>

#include "core/bytes.h"

namespace sacred {

// Packt in einen zlib-Strom (RFC 1950, Kopf 0x78 0xDA, Deflate nach RFC 1951, Adler-32 am Ende). Eigene Umsetzung ohne
// zlib: LZ77 mit Hash-Ketten über 32 KiB und ein einziger Block mit den festen Huffman-Codes (RFC 1951 3.2.6). Das
// packt schwächer als zlib, ist aber ein gültiger Strom, den jeder Entpacker (auch der des Originals) liest.
// max_chain begrenzt, wie viele frühere Stellen je Byte geprüft werden (Zeit gegen Größe).
std::vector<uint8_t> zlib_compress(ByteView in, int max_chain = 24);

}  // namespace sacred
