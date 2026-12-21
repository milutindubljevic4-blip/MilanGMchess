import subprocess, re

TAL_LINES = {
    "sicilian_najdorf_poison": "e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 a7a6 c1g5 e7e6 f2f4 d8b6",
    "sicilian_scheveningen":   "e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 e7e6 g2g4",
    "french_tal_gambit":       "e2e4 e7e6 d2d4 d7d5 b1c3 f8b4 f1d3 d5e4 d3e4 g8f6 e4d3 b8c6 g1f3",
    "kings_gambit_accepted":   "e2e4 e7e5 f2f4 e5f4 g1f3 g7g5 h2h4 g5g4 f3e5",
    "caro_kann_tal":           "e2e4 c7c6 d2d4 d7d5 b1c3 d5e4 c3e4 c8f5 e4g3 f5g6 h2h4",
    "kid_bayonet":             "d2d4 g8f6 c2c4 g7g6 b1c3 f8g7 e2e4 d7d6 g1f3 e8g8 f1e2 e7e5 e1g1 b8c6 d4d5 c6e7 b2b4",
}

def ask_engine(moves, movetime=600):
    cmd = (
        "uci\n"
        "setoption name Threads value 3\n"
        "setoption name EvalBlend value 0\n"
        "isready\n"
        f"position startpos moves {moves}\n"
        f"go movetime {movetime}\n"
        "quit\n"
    )
    out = subprocess.check_output(["./run_uci.sh"], input=cmd, text=True, stderr=subprocess.STDOUT)
    infos = [ln for ln in out.splitlines() if ln.startswith("info depth ")]
    last = infos[-1] if infos else ""
    best = next((ln for ln in out.splitlines() if ln.startswith("bestmove ")), "")
    d = re.search(r"depth (\d+)", last)
    s = re.search(r"score (cp -?\d+|mate -?\d+)", last)
    n = re.search(r"nps (\d+)", last)
    return (
        d.group(1) if d else "?",
        s.group(1) if s else "?",
        n.group(1) if n else "?",
        best.replace("bestmove ", "") if best else "?",
    )

if __name__ == "__main__":
    for name, moves in TAL_LINES.items():
        d, s, n, bm = ask_engine(moves, movetime=600)
        print(f"{name:24s} | d={d:>2s} | {s:>9s} | nps={n:>8s} | next={bm}")
