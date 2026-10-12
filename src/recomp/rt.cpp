#include "recomp/rt.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <stdexcept>
#include <vector>

#include "runtime/interp.h"

namespace rc {

namespace {

Interpreter g_fallback;
std::map<uint32_t, uint64_t> g_fallback_counts;   // (bank << 16 | addr) -> calls

std::runtime_error error(Machine& m, const char* fmt, unsigned a, unsigned b = 0) {
    char what[160], buf[256];
    std::snprintf(what, sizeof(what), fmt, a, b);
    std::snprintf(buf, sizeof(buf), "recompiled code: %s ($8000 bank $%02X, S=$%02X)", what,
                  m.mapper.prg_bank(0x8000), m.cpu.s);
    return std::runtime_error(buf);
}

}  // namespace

void FunctionTable::add(unsigned bank, uint16_t addr, Fn fn, const char* name) {
    if (!fns_[bank & 31][addr & 0x1FFF]) count_++;
    fns_[bank & 31][addr & 0x1FFF] = fn;
    names_[bank & 31][addr & 0x1FFF] = name;
}

int FunctionTable::entries_hit() const {
    int n = 0;
    for (unsigned b = 0; b < 32; b++)
        for (unsigned a = 0; a < 0x2000; a++)
            if (fns_[b][a] && hits_[b][a]) n++;
    return n;
}

FunctionTable& functions() {
    static FunctionTable* table = [] {
        auto* t = new FunctionTable();
#ifdef CV3_REFERENCE
        register_generated(*t);   // (without: the interpreter runs what C++ doesn't)
#endif
        return t;
    }();
    return *table;
}

FunctionTable& lowlevel_functions() {
    static FunctionTable* table = [] {
        auto* t = new FunctionTable();
#ifdef CV3_REFERENCE
        register_lowlevel(*t);
#endif
        return t;
    }();
    return *table;
}

int use_lowlevel(const std::vector<std::pair<unsigned, uint16_t>>& routines) {
    FunctionTable& main = functions();
    FunctionTable& ll = lowlevel_functions();
    int n = 0;
    if (routines.size() == 1 && routines[0].first == 0xFFFF) {   // everything
        for (unsigned b = 0; b < 32; b++)
            for (unsigned a = 0; a < 0x2000; a++)
                if (Fn fn = ll.get(b, uint16_t(a)); fn && main.get(b, uint16_t(a))) {
                    main.replace(b, uint16_t(a), fn);
                    n++;
                }
        return n;
    }
    for (auto [bank, addr] : routines) {
        for (unsigned b = 0; b < 32; b++) {
            if (bank != 0xFF && b != bank) continue;
            if (Fn fn = ll.get(b, addr); fn && main.get(b, addr)) {
                main.replace(b, addr, fn);
                n++;
            }
        }
    }
    return n;
}

void write_hits(const char* path) {
    FILE* f = std::fopen(path, "w");
    if (!f) return;
    FunctionTable& t = functions();
    for (unsigned b = 0; b < 32; b++)
        for (unsigned a = 0x8000; a < 0x10000; a += 1) {
            uint16_t addr = uint16_t(a);
            if (t.get(b, addr) && t.hits(b, addr))
                std::fprintf(f, "%02X %04X %s\n", b, addr, t.name(b, addr) ? t.name(b, addr) : "?");
        }
    std::fclose(f);
}

void call(Machine& m, uint16_t addr) {
    if (addr >= 0x8000) {
        unsigned bank = m.mapper.prg_bank(addr);
        FunctionTable& t = functions();
        if (Fn fn = t.get(bank, addr)) {
            t.hit(bank, addr);
            fn(m);
            return;
        }
        g_fallback_counts[bank << 16 | addr]++;
    } else {
        g_fallback_counts[0xFF0000 | addr]++;
    }
    g_fallback.run_subroutine(m, addr);
}

uint64_t fallback_count() {
    uint64_t n = 0;
    for (auto& [key, count] : g_fallback_counts) n += count;
    return n;
}

void print_fallback_stats() {
    std::printf("recomp: %d of %d entry points reached through dispatch\n", functions().entries_hit(),
                functions().size());
    if (g_fallback_counts.empty()) {
        std::printf("recomp: no interpreter fallbacks\n");
        return;
    }
    std::vector<std::pair<uint64_t, uint32_t>> v;
    for (auto& [key, count] : g_fallback_counts) v.emplace_back(count, key);
    std::sort(v.rbegin(), v.rend());
    std::printf("recomp: interpreter fallbacks at %zu addresses:\n", v.size());
    for (size_t i = 0; i < v.size() && i < 20; i++)
        std::printf("  bank $%02X:%04X  %llu calls\n", v[i].second >> 16, v[i].second & 0xFFFF,
                    (unsigned long long)v[i].first);
}

void fell_into_data(Machine& m, uint16_t addr) {
    throw error(m, "execution fell through into data at $%04X", addr);
}
void brk(Machine& m, uint16_t addr) { throw error(m, "BRK at $%04X", addr); }
void unexpected_return(Machine& m, uint16_t target, int how) {
    throw error(m, how > 0 ? "call to $%04X unwound its caller (decompiler assumed it could not)"
                           : "call to $%04X returned to a different address", target);
}
void stack_error(Machine& m, uint16_t target, uint8_t s0) {
    throw error(m, "call to $%04X left extra bytes on the stack (S was $%02X)", target, s0);
}

}  // namespace rc
