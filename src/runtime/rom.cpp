#include "runtime/rom.h"

#include <cstdio>

std::string Rom::load(const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return "cannot open " + path;
    std::vector<uint8_t> data;
    uint8_t buf[65536];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) data.insert(data.end(), buf, buf + n);
    std::fclose(f);

    if (data.size() < 16 || data[0] != 'N' || data[1] != 'E' || data[2] != 'S' || data[3] != 0x1A)
        return path + " is not an iNES file";
    size_t prg_size = data[4] * 0x4000;
    size_t chr_size = data[5] * 0x2000;
    mapper = (data[6] >> 4) | (data[7] & 0xF0);
    size_t offset = 16 + ((data[6] & 0x04) ? 512 : 0);
    if (data.size() < offset + prg_size + chr_size) return path + " is truncated";
    if (mapper != 5) return path + " is not an MMC5 ROM (mapper " + std::to_string(mapper) + ")";

    prg.assign(data.begin() + offset, data.begin() + offset + prg_size);
    chr.assign(data.begin() + offset + prg_size, data.begin() + offset + prg_size + chr_size);
    uint32_t c = 0xFFFFFFFFu;   // CRC-32 (IEEE), as No-Intro lists it
    for (size_t i = offset; i < offset + prg_size + chr_size; i++) {
        c ^= data[i];
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1)));
    }
    crc32 = ~c;
    if (crc32 != kExpectedCrc32) {
        char buf[16];
        std::snprintf(buf, sizeof(buf), "%08X", crc32);
        return path + " is not Castlevania III - Dracula's Curse (USA) (CRC32 " + buf + " without the header)";
    }
    return "";
}
