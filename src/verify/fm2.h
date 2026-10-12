#pragma once
#include <cstdint>
#include <string>
#include <vector>

// FCEUX .fm2 input movie: one record per hardware frame.
struct Fm2Movie {
    struct Frame {
        uint8_t command = 0;   // 1 = soft reset, 2 = power cycle
        uint8_t pad[2] = {};   // in Button bit order (see runtime/input.h)
    };
    std::vector<Frame> frames;

    // Returns an empty string on success, otherwise an error message.
    std::string load(const std::string& path);
};
