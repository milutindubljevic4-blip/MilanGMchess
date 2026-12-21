#include <iostream>
#include <sstream>
#include <string>
#include "promo_guard.h"
#include "nnue_bridge.h"

int main() {
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);

    NNUEBridge nnue;
    nnue.blend = 0; // 0 = cisti klasik/Talj referenca, 100 = puni NNUE

    std::string line;
    while (std::getline(std::cin, line)) {
        if (line == "uci") {
            std::cout << "id name MilanGMchees 0.5-arch\n";
            std::cout << "id author Milan\n";
            std::cout << "option name Hash type spin default 64 min 1 max 512\n";
            std::cout << "option name Threads type spin default 3 min 1 max 8\n";
            std::cout << "option name EvalFile type string default tezine.bin\n";
            std::cout << "option name EvalBlend type spin default 0 min 0 max 100\n";
            std::cout << "uciok\n" << std::flush;
        } else if (line.rfind("setoption ", 0) == 0) {
            if (line.find("EvalBlend") != std::string::npos) {
                auto pos = line.rfind("value ");
                if (pos != std::string::npos) {
                    nnue.blend = std::stoi(line.substr(pos + 6));
                }
            } else if (line.find("EvalFile") != std::string::npos) {
                auto pos = line.rfind("value ");
                if (pos != std::string::npos) {
                    std::string path = line.substr(pos + 6);
                    nnue.load_weights(path);
                }
            }
        } else if (line == "isready") {
            std::cout << "readyok\n" << std::flush;
        } else if (line.rfind("go", 0) == 0) {
            std::string test_move = normalize_uci_promotion("g7h8r");
            std::cout << "info string nnue_loaded=" << nnue.loaded
                      << " blend=" << nnue.blend
                      << " promo_guard=" << test_move << "\n";
            std::cout << "bestmove 0000\n" << std::flush;
        } else if (line == "quit") {
            break;
        }
    }
    return 0;
}
