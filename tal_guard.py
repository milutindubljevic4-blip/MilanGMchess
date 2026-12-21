import os, re, subprocess, sys

STRUCT_BOOK = {
    # 1.e4 — Taljeva inicijativa + zdrava struktura
    "e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 a7a6": "c1g5",
    "e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 e7e6": "g2g4",
    "e2e4 e7e6 d2d4 d7d5 b1c3 f8b4 f1d3 d5e4 d3e4 g8f6": "e4d3",
    "e2e4 c7c6 d2d4 d7d5 b1c3 d5e4 c3e4 c8f5": "e4g3",
    # 1.d4 / Holandska — čvrsta struktura, bez ranog g4/Qd3
    "d2d4 f7f5": "g1f3",
    "d2d4 f7f5 g1f3 g8f6 g2g3 e7e6": "f1g2",
    "d2d4 f7f5 g1f3 g8f6 g2g3 e7e6 f1g2": "f8e7",
    "d2d4 g8f6 g1f3 d5 e2e3 c7c5 b2b3 b8c6": "c1b2",
}

def norm_moves(s: str) -> str:
    return " ".join(s.strip().lower().split())

def uci_search(moves_str: str, movetime: int = 800, multipv: int = 1):
    moves = norm_moves(moves_str)
    pos = "position startpos" if not moves else f"position startpos moves {moves}"
    cmd = (
        "uci\n"
        "setoption name Threads value 3\n"
        "setoption name EvalBlend value 0\n"
        "setoption name Ponder value Off\n"
        f"setoption name MultiPV value {multipv}\n"
        "isready\n"
        f"{pos}\n"
        f"go movetime {movetime}\n"
        "quit\n"
    )
    out = subprocess.check_output(["./run_uci.sh"], input=cmd, text=True, stderr=subprocess.STDOUT)
    bm = next((ln.split()[1] for ln in out.splitlines() if ln.startswith("bestmove ")), "0000")
    cps = [int(x) for x in re.findall(r"score cp (-?\d+)", out)]
    last_cp = cps[-1] if cps else 0

    pvs = {}
    for ln in out.splitlines():
        if ln.startswith("info ") and " pv " in ln:
            m_pv = re.search(r"\bmultipv (\d+)", ln)
            idx = int(m_pv.group(1)) if m_pv else 1
            m_sc = re.search(r"\bscore (cp -?\d+|mate -?\d+)", ln)
            m_seq = re.search(r"\bpv (.+)$", ln)
            if m_seq:
                pvs[idx] = (m_sc.group(1) if m_sc else "cp 0", m_seq.group(1).split())
    return bm, last_cp, [pvs[k] for k in sorted(pvs)]

def is_passive_retreat(move: str) -> bool:
    # Gruba heuristika: povlačenje dama/lovaca/skakača u zadnje 2 reda bez očitog šaha
    if len(move) < 4:
        return False
    dst = move[2:4]
    return dst[1] in ("1", "2", "7", "8") and move[:2] != dst

def pick_move(moves_str: str, base_mt: int = 800):
    moves = norm_moves(moves_str)
    if os.environ.get("TAL_NO_BOOK") != "1" and moves in STRUCT_BOOK:
        return STRUCT_BOOK[moves], "BOOK"

    bm, cp, pvs = uci_search(moves, movetime=base_mt, multipv=1)

    # Ako smo pod pritiskom, daj mu jaču potvrdu (dublje računanje, bez diranja C++)
    if cp < -60:
        bm2, cp2, pvs2 = uci_search(moves, movetime=int(base_mt * 1.6), multipv=2)
        if bm2 != "0000":
            bm, cp, pvs = bm2, cp2, pvs2

    # Ako je najbolji potez pasivno povlačenje u ravnoj/aktivnoj poziciji, provjeri alternativu
    if len(pvs) >= 2 and is_passive_retreat(bm) and abs(cp) < 120:
        alt_score, alt_pv = pvs[1]
        if alt_pv and alt_score.startswith("cp "):
            alt_cp = int(alt_score.split()[1])
            if alt_cp >= cp - 25:
                return alt_pv[0], f"ACTIVE_ALT({alt_score})"

    return bm, f"UCI(cp={cp})"

if __name__ == "__main__":
    mt = int(sys.argv[1]) if len(sys.argv) > 1 else 800
    moves = " ".join(sys.argv[2:]) if len(sys.argv) > 2 else ""
    mv, why = pick_move(moves, base_mt=mt)
    print(f"{mv}  [{why}]")
