#pragma once
#include <string>
#include <cctype>

// Normalizuje 5-karakterni UCI promocijski sufiks na q/r/b/n.
// Punu legalnost i dalje mora potvrditi generator legalnih poteza.
inline std::string normalize_uci_promotion(const std::string& move_uci) {
    if (move_uci.size() == 5) {
        char p = static_cast<char>(std::tolower(static_cast<unsigned char>(move_uci[4])));
        if (p != 'q' && p != 'r' && p != 'b' && p != 'n') {
            std::string fixed = move_uci;
            fixed[4] = 'q';
            return fixed;
        }
    }
    return move_uci;
}
