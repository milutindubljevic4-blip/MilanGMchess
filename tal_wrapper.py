import os, re, subprocess, sys

BOOK_NEXT = {
    "d2d4 f7f5 g1f3 g8f6 g2g3 e7e6 f1g2": "f8e7",
    "d2d4 d7d5 c2c4 e7e6 b1c3 g8f6 c4d5 e6d5 c1g5": "f8e7",
    "e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 a7a6 c1e3": "e7e5",
    # Najdorf / Ševeningen / oštri napadi
    "e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 a7a6": "c1g5",
    "e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 e7e6": "g2g4",
    "e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 a7a6 c1g5 e7e6 f2f4": "b8d7",
    # Francuska — Taljev gambit / tenzija
    "e2e4 e7e6 d2d4 d7d5 b1c3 f8b4 f1d3 d5e4 d3e4 g8f6": "e4d3",
    # Kraljev gambit
    "e2e4 e7e5 f2f4 e5f4 g1f3 g7g5 h2h4 g5g4": "f3e5",
    # Karo-Kan — Taljev sistem
    "e2e4 c7c6 d2d4 d7d5 b1c3 d5e4 c3e4 c8f5": "e4g3",
    # Odgovor na d4 / A45 (da ne upada pasivno u zatvorene blokade)
    # Čvršći uvod protiv Holandske (1. d4 f5) bez ranog g4 / Qd3
    "d2d4 f7f5": "g1f3",
    "d2d4 f7f5 g1f3 g8f6 g2g3": "e7e6",
    "d2d4 g8f6 g1f3 d5 e2e3 c7c5 b2b3 b8c6": "c1b2",
}

def normalize_moves(moves_str: str) -> str:
    return " ".join(moves_str.strip().lower().split())

def uci_bestmove(moves_str: str, movetime: int = 800, use_book: bool = True) -> str:
    norm = normalize_moves(moves_str)
    if use_book and os.environ.get("TAL_NO_BOOK") != "1" and norm in BOOK_NEXT:
        return BOOK_NEXT[norm]

    pos_cmd = "position startpos" if not norm else f"position startpos moves {norm}"
    cmd = (
        "uci\n"
        "setoption name Threads value 3\n"
        "setoption name EvalBlend value 0\n"
        "setoption name Ponder value Off\n"
        "isready\n"
        f"{pos_cmd}\n"
        f"go movetime {movetime}\n"
        "quit\n"
    )
    out = subprocess.check_output(["./run_uci.sh"], input=cmd, text=True, stderr=subprocess.STDOUT)
    m = re.search(r"^bestmove\s+(\S+)", out, re.M)
    return m.group(1) if m else "0000"

if __name__ == "__main__":
    movetime = int(sys.argv[1]) if len(sys.argv) > 1 else 800
    moves = " ".join(sys.argv[2:]) if len(sys.argv) > 2 else ""
    print(uci_bestmove(moves, movetime=movetime))
