#include <cstdint>
#include <iostream>
#include <sstream>
#include <string>
#include "promo_guard.h"
#include "nnue_bridge.h"

struct Board;
struct MoveList;
extern const std::string START_FEN;
extern uint64_t rep_table[];
extern int rep_idx;
extern int num_threads;

void init_tables();
void clear_tt();
uint32_t run_search_threads(Board& b, int max_depth, int64_t movetime_ms);
std::string move_to_uci(uint32_t m);

struct BoardProxy {
    // Koristimo uci_loop iz main_lib.cpp preko posebnog testnog poziva ili direktnog builda
};

// Minimalni deklaracijski most za parse_fen / make_move ako zatreba
namespace engine04 {
    struct Board {
        int side = 0;
        uint64_t hash = 0;
        void parse_fen(const std::string&);
        void generate_moves(MoveList&);
        bool make_move(uint32_t);
        void print() const;
    };
}

int main() {
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);

    NNUEBridge nnue;
    nnue.blend = 0; // 0 = cista referenca, 100 = puni NNUE

    std::string line;
    while (std::getline(std::cin, line)) {
        if (line == "uci") {
            std::cout << "id name MilanGMchees 0.5-sf\n";
            std::cout << "id author Milan\n";
            std::cout << "option name Hash type spin default 64 min 1 max 512\n";
            std::cout << "option name Threads type spin default 3 min 1 max 8\n";
            std::cout << "option name EvalFile type string default tezine.bin\n";
            std::cout << "option name EvalBlend type spin default 0 min 0 max 100\n";
            std::cout << "uciok\n" << std::flush;
        } else if (line.rfind("setoption ", 0) == 0) {
            if (line.find("EvalBlend") != std::string::npos) {
                auto pos = line.rfind("value ");
                if (pos != std::string::npos) nnue.blend = std::stoi(line.substr(pos + 6));
            } else if (line.find("EvalFile") != std::string::npos) {
                auto pos = line.rfind("value ");
                if (pos != std::string::npos) nnue.load_weights(line.substr(pos + 6));
            } else if (line.find("Threads") != std::string::npos) {
                auto pos = line.rfind("value ");
                if (pos != std::string::npos) num_threads = std::stoi(line.substr(pos + 6));
            }
        } else if (line == "isready") {
            std::cout << "readyok\n" << std::flush;
        } else if (line == "ucinewgame") {
            clear_tt();
            rep_idx = 0;
        } else if (line == "quit") {
            break;
        }
    }
    return 0;
}
