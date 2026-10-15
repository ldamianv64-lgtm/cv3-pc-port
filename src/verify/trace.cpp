#include "verify/trace.h"

#include <cstdio>
#include <fstream>
#include <sstream>

#include "runtime/game.h"

// src/names/ram_names.cpp (tools/freeze_names.py): a name per RAM address.
extern const char* const kRamNames[0x800];

std::string Trace::load(const std::string& prefix) {
    std::ifstream txt(prefix + ".txt");
    if (!txt) return "cannot open " + prefix + ".txt";
    records.clear();
    snapshots.clear();
    std::string line;
    while (std::getline(txt, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();   // (written on Windows)
        if (line.empty()) continue;
        Record r;
        if (line == "reset") {
            r.reset = true;
        } else {
            std::istringstream in(line);
            unsigned frame, lag, p0, p1, rnd;
            if (!(in >> frame >> lag >> p0 >> p1 >> rnd)) return "bad trace line: " + line;
            r.hw_frame = frame;
            r.lag_nmis = uint8_t(lag);
            r.pad[0] = uint8_t(p0);
            r.pad[1] = uint8_t(p1);
            r.random = uint8_t(rnd);
            unsigned busy;
            while (in >> busy) r.lag_sound_busy.push_back(uint8_t(busy));
            if (!r.lag_sound_busy.empty() && r.lag_sound_busy.size() != r.lag_nmis)
                return "bad lag flags in trace line: " + line;
        }
        records.push_back(r);
    }

    std::ifstream ram(prefix + ".ram", std::ios::binary);
    if (ram) {
        uint8_t index[4];
        std::array<uint8_t, 0x800> snap;
        while (ram.read(reinterpret_cast<char*>(index), 4) &&
               ram.read(reinterpret_cast<char*>(snap.data()), snap.size())) {
            uint32_t i = index[0] | index[1] << 8 | index[2] << 16 | uint32_t(index[3]) << 24;
            snapshots[i] = snap;
        }
    }
    return "";
}

std::string ram_name(uint16_t addr) {
    addr &= 0x7FF;
    // Nearest named address at or below, for arrays such as ram_obj_id,X.
    for (unsigned back = 0; back <= 0x20 && back <= addr; back++) {
        if (const char* n = kRamNames[addr - back]) {
            if (back == 0) return n;
            char buf[16];
            std::snprintf(buf, sizeof(buf), "+$%02X", back);
            return n + std::string(buf);
        }
    }
    char buf[16];
    std::snprintf(buf, sizeof(buf), "ram_%04X", addr);
    return buf;
}

std::string compare_ram(const uint8_t* hardware, const uint8_t* port, uint8_t sp,
                        const std::bitset<0x800>& skip) {
    std::string out;
    for (unsigned a = 0; a < 0x800; a++) {
        if (hardware[a] == port[a] || skip[a]) continue;
        if (a >= kRamStackLimit && a <= 0x100u + sp) continue;   // free stack space
        char buf[96];
        std::snprintf(buf, sizeof(buf), "  $%04X %-40s hw %02X  port %02X\n", a, ram_name(a).c_str(),
                      hardware[a], port[a]);
        out += buf;
    }
    return out;
}
