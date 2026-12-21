import re, subprocess, sys, time
from pathlib import Path

OPENINGS = [
    ("najdorf", "e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 a7a6"),
    ("kings_gambit", "e2e4 e7e5 f2f4 e5f4 g1f3 g7g5 h2h4 g5g4"),
    ("french_tal", "e2e4 e7e6 d2d4 d7d5 b1c3 f8b4 f1d3 d5e4 d3e4 g8f6"),
    ("a45_tension", "d2d4 g8f6 g1f3 d5 e2e3 c7c5 b2b3 b8c6 c1b2"),
]

def ask(engine_cmd, moves, movetime=500, is_milan=False):
    pos = "position startpos" if not moves else f"position startpos moves {' '.join(moves)}"
    opts = (
        "setoption name Threads value 3\n"
        "setoption name EvalBlend value 0\n"
        "setoption name Ponder value Off\n"
    ) if is_milan else "setoption name Ponder value Off\n"
    cmd = f"uci\n{opts}isready\n{pos}\ngo movetime {movetime}\nquit\n"
    out = subprocess.check_output(engine_cmd, input=cmd, text=True, stderr=subprocess.STDOUT)
    m = re.search(r"^bestmove\s+(\S+)", out, re.M)
    bm = m.group(1) if m else "0000"
    mate = re.findall(r"score mate (-?\d+)", out)
    return bm, (int(mate[-1]) if mate else None)

def play_game(white_cmd, black_cmd, white_name, black_name, start_moves, movetime=500, max_plies=120):
    moves = list(start_moves)
    white_is_milan = "run_uci.sh" in white_cmd[0]
    black_is_milan = "run_uci.sh" in black_cmd[0]
    result = "*"
    reason = "max_plies"

    for ply in range(len(moves), max_plies):
        turn_white = (ply % 2 == 0)
        cmd = white_cmd if turn_white else black_cmd
        bm, mate = ask(cmd, moves, movetime=movetime, is_milan=(white_is_milan if turn_white else black_is_milan))
        if bm in ("0000", "(none)", ""):
            result = "0-1" if turn_white else "1-0"
            reason = "no_moves"
            break
        moves.append(bm)
        if mate is not None and abs(mate) == 1:
            result = "1-0" if turn_white else "0-1"
            reason = "mate_announced"
            break

    pgn = (
        f'[Event "MilanGMchees Tal Warmup"]\n'
        f'[White "{white_name}"]\n'
        f'[Black "{black_name}"]\n'
        f'[Result "{result}"]\n'
        f'[Termination "{reason}"]\n\n'
        + " ".join(moves) + f" {result}\n"
    )
    return result, reason, pgn

def main():
    if len(sys.argv) < 2:
        print("Upotreba: python3 tal_tournament.py /putanja/do/drugog_enginea [movetime_ms]")
        raise SystemExit(0)

    opp = [sys.argv[1]]
    opp_name = Path(sys.argv[1]).name
    mt = int(sys.argv[2]) if len(sys.argv) > 2 else 500
    milan = ["./run_uci.sh"]

    score_m = 0.0
    total = 0
    pgn_out = Path(f"warmup_vs_{opp_name}_{int(time.time())}.pgn")

    with pgn_out.open("w", encoding="utf-8") as f:
        for name, line in OPENINGS:
            base = line.split()
            for swap in (False, True):
                w_cmd, b_cmd = (opp, milan) if swap else (milan, opp)
                w_nm, b_nm = (opp_name, "MilanGMchees 0.4") if swap else ("MilanGMchees 0.4", opp_name)
                res, reason, pgn = play_game(w_cmd, b_cmd, w_nm, b_nm, base, movetime=mt)
                f.write(pgn + "\n")
                total += 1
                if res == "1-0":
                    score_m += 0.0 if swap else 1.0
                elif res == "0-1":
                    score_m += 1.0 if swap else 0.0
                elif res == "1/2-1/2":
                    score_m += 0.5
                print(f"[{total:02d}] {name:13s} | {w_nm} vs {b_nm} -> {res} ({reason})")

    print(f"\nSkor MilanGMchees 0.4: {score_m}/{total} | PGN: {pgn_out}")

if __name__ == "__main__":
    main()
