import re, subprocess, sys

def get_candidates(moves_str: str, movetime: int = 800, multipv: int = 3):
    moves = " ".join(moves_str.strip().lower().split())
    pos = "position startpos" if not moves else f"position startpos moves {moves}"
    cmd = (
        "uci\n"
        "setoption name Threads value 3\n"
        "setoption name EvalBlend value 0\n"
        "setoption name Ponder value Off\n"
        "setoption name MultiPV value " + str(multipv) + "\n"
        "isready\n"
        f"{pos}\n"
        f"go movetime {movetime}\n"
        "quit\n"
    )
    out = subprocess.check_output(["./run_uci.sh"], input=cmd, text=True, stderr=subprocess.STDOUT)

    # Uzima zadnji info blok za svaki multipv indeks
    best_by_pv = {}
    for ln in out.splitlines():
        if ln.startswith("info ") and " pv " in ln:
            m_pv = re.search(r"\bmultipv (\d+)", ln)
            pv_idx = int(m_pv.group(1)) if m_pv else 1
            m_d = re.search(r"\bdepth (\d+)", ln)
            m_s = re.search(r"\bscore (cp -?\d+|mate -?\d+)", ln)
            m_pv_moves = re.search(r"\bpv (.+)$", ln)
            if m_pv_moves:
                best_by_pv[pv_idx] = (
                    int(m_d.group(1)) if m_d else 0,
                    m_s.group(1) if m_s else "?",
                    m_pv_moves.group(1).split()[0],
                    m_pv_moves.group(1),
                )
    return [best_by_pv[k] for k in sorted(best_by_pv)]

if __name__ == "__main__":
    mt = int(sys.argv[1]) if len(sys.argv) > 1 else 800
    moves = " ".join(sys.argv[2:]) if len(sys.argv) > 2 else ""
    cands = get_candidates(moves, movetime=mt, multipv=3)
    if not cands:
        print("Napomena: engine možda ne podržava MultiPV ili nije vratio info linije.")
        raise SystemExit(0)

    top_move = cands[0][2]
    for idx, (d, score, mv, pv) in enumerate(cands, 1):
        tag = "BEST" if idx == 1 else "ALT "
        print(f"{tag} #{idx} | d={d:2d} | {score:>9s} | move={mv} | pv: {' '.join(pv.split()[:6])}")
