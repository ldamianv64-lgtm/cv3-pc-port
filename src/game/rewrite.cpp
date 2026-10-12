#include "game/rewrite.h"

#include <algorithm>
#include <cstdio>
#include <stdexcept>

namespace game {

namespace {
std::vector<Rewrite>& registry() {
    static std::vector<Rewrite> list;
    return list;
}
}  // namespace

bool register_rewrite(uint8_t bank, uint16_t addr, const char* name, rc::Fn fn) {
    registry().push_back({bank, addr, name, fn});
    return true;
}

const std::vector<Rewrite>& rewrites() { return registry(); }

int install_rewrites(rc::FunctionTable& table, const std::vector<uint16_t>& skip) {
    int n = 0;
    for (const Rewrite& r : registry()) {
        if (std::find(skip.begin(), skip.end(), r.addr) != skip.end()) continue;
        table.replace(r.bank, r.addr, r.fn);
        n++;
    }
    return n;
}

void no_handler(const char* where, uint16_t addr) {
    char buf[128];
    std::snprintf(buf, sizeof(buf), "%s: no handler for $%04X (never in the original)", where, addr);
    throw std::runtime_error(buf);
}

}  // namespace game
