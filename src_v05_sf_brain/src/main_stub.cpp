#include <iostream>
#include <string>
#include "promo_guard.h"

int main() {
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);

    std::string line;
    while (std::getline(std::cin, line)) {
        if (line == "uci") {
            std::cout << "id name MilanGMchees 0.5-arch\n";
            std::cout << "id author Milan\n";
            std::cout << "option name Hash type spin default 64 min 1 max 512\n";
            std::cout << "option name Threads type spin default 3 min 1 max 8\n";
            std::cout << "option name EvalBlend type spin default 0 min 0 max 100\n";
            std::cout << "uciok\n" << std::flush;
        } else if (line == "isready") {
            std::cout << "readyok\n" << std::flush;
        } else if (line.rfind("go", 0) == 0) {
            // Privremeni stub dok ne prebacimo Board/MoveGen iz 0.4
            std::string test_move = normalize_uci_promotion("g7h8r");
            std::cout << "info string stub_promo=" << test_move << "\n";
            std::cout << "bestmove 0000\n" << std::flush;
        } else if (line == "quit") {
            break;
        }
    }
    return 0;
}
