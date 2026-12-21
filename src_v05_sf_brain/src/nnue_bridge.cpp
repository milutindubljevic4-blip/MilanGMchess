#include "nnue_bridge.h"
#include <algorithm>
#include <fstream>

bool NNUEBridge::load_weights(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;

    w1.resize(static_cast<size_t>(IN_SIZE) * HIDDEN);
    b1.resize(HIDDEN);
    w2.resize(static_cast<size_t>(HIDDEN) * 2);

    f.read(reinterpret_cast<char*>(w1.data()), static_cast<std::streamsize>(w1.size() * sizeof(int16_t)));
    f.read(reinterpret_cast<char*>(b1.data()), static_cast<std::streamsize>(b1.size() * sizeof(int16_t)));
    f.read(reinterpret_cast<char*>(w2.data()), static_cast<std::streamsize>(w2.size() * sizeof(int16_t)));
    f.read(reinterpret_cast<char*>(&b2), sizeof(int32_t));

    char extra = 0;
    if (!f || f.get(extra)) {
        w1.clear();
        b1.clear();
        w2.clear();
        b2 = 0;
        loaded = false;
        return false;
    }

    loaded = true;
    return true;
}

int NNUEBridge::blend_eval(int classical_cp, int nnue_cp) const {
    int clamped = std::clamp(blend, 0, 100);
    if (!loaded || clamped == 0) {
        return classical_cp;
    }
    long long num = static_cast<long long>(100 - clamped) * classical_cp +
                    static_cast<long long>(clamped) * nnue_cp;
    return static_cast<int>(num / 100);
}
