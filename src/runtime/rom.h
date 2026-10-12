#pragma once
#include <cstdint>
#include <string>
#include <vector>

// iNES image of Castlevania III (U). Loaded from the user's ROM at runtime;
// nothing ROM-derived is compiled into the port.
struct Rom {
    std::vector<uint8_t> prg;
    std::vector<uint8_t> chr;
    int mapper = 0;
    uint32_t crc32 = 0;   // of PRG and CHR (the header left out)

    // Castlevania III - Dracula's Curse (USA): the only ROM the port runs.
    static constexpr uint32_t kExpectedCrc32 = 0xED2465BE;

    // Returns an empty string on success, otherwise an error message
    // (a different ROM is one too).
    std::string load(const std::string& path);
};
