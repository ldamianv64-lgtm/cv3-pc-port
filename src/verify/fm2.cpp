#include "verify/fm2.h"

#include <fstream>

namespace {

// fm2 writes buttons as "RLDUTSBA"; the leftmost character is Right.
uint8_t parse_pad(const std::string& s) {
    uint8_t v = 0;
    for (size_t i = 0; i < 8 && i < s.size(); i++)
        if (s[i] != '.' && s[i] != ' ') v |= uint8_t(0x80 >> i);
    return v;
}

}  // namespace

std::string Fm2Movie::load(const std::string& path) {
    std::ifstream in(path);
    if (!in) return "cannot open " + path;
    frames.clear();
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();   // (written on Windows)
        if (line.empty() || line[0] != '|') continue;
        // |command|port0|port1|port2|
        std::vector<std::string> fields;
        size_t start = 1;
        for (size_t bar; (bar = line.find('|', start)) != std::string::npos; start = bar + 1)
            fields.push_back(line.substr(start, bar - start));
        if (fields.size() < 3) return "bad frame line in " + path + ": " + line;
        Frame f;
        f.command = fields[0].empty() ? 0 : uint8_t(std::stoi(fields[0]));
        f.pad[0] = parse_pad(fields[1]);
        f.pad[1] = parse_pad(fields[2]);
        frames.push_back(f);
    }
    return "";
}
