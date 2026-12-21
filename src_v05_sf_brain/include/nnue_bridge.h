#pragma once
#include <cstdint>
#include <string>
#include <vector>

struct NNUEBridge {
    static constexpr int IN_SIZE = 768;
    static constexpr int HIDDEN  = 128;

    bool loaded = false;
    int blend = 0; // 0 = cisti klasicni/taljevski eval, 100 = puni NNUE
    std::vector<int16_t> w1;
    std::vector<int16_t> b1;
    std::vector<int16_t> w2;
    int32_t b2 = 0;

    bool load_weights(const std::string& path);
    int blend_eval(int classical_cp, int nnue_cp) const;
};
