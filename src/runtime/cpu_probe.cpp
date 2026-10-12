// The register-write probe of -DCV3_CPU_PROBE builds (see Cpu in
// machine.h): per code address and register, how many of the values written
// there were read before the next write.
#ifdef CV3_CPU_PROBE
#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <unordered_map>

#include "runtime/machine.h"

namespace cpu_probe {

namespace {

struct Counts {
    uint64_t writes = 0, read = 0;
};

std::unordered_map<uint64_t, Counts>& table() {
    static std::unordered_map<uint64_t, Counts> t;
    return t;
}

uintptr_t base() {
    static uintptr_t b = reinterpret_cast<uintptr_t>(GetModuleHandleA(nullptr));
    return b;
}

}  // namespace

void wrote(void* site, int reg, bool previous_read, void* previous_site) {
    (void)site;
    if (!previous_site) return;
    uint64_t key = uint64_t(reinterpret_cast<uintptr_t>(previous_site) - base()) << 3 | uint64_t(reg);
    Counts& c = table()[key];
    c.writes++;
    if (previous_read) c.read++;
}

// Lines "offset reg writes read" (offset from the image base, hex).
void dump(const char* path) {
    FILE* f = std::fopen(path, "w");
    if (!f) return;
    for (auto& [key, c] : table())
        std::fprintf(f, "%llx %d %llu %llu\n", (unsigned long long)(key >> 3), int(key & 7),
                     (unsigned long long)c.writes, (unsigned long long)c.read);
    std::fclose(f);
}

}  // namespace cpu_probe
#endif
