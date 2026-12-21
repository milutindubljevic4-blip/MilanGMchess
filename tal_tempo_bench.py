import re, subprocess

POSITIONS = [
    ("najdorf", "e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 a7a6 c1g5 e7e6"),
    ("a45_mid", "d2d4 g8f6 g1f3 d5 e2e3 c7c5 b2b3 b8c6 c1b2 f8d6 d4c5 d6c5 c2c4 e8g8 b1c3"),
]

for name, moves in POSITIONS:
    print(f"=== {name} ===")
    for mt in (450, 800, 1200):
        cmd = (
            "uci\n"
            "setoption name Threads value 3\n"
            "setoption name EvalBlend value 0\n"
            "setoption name Ponder value Off\n"
            "isready\n"
            f"position startpos moves {moves}\n"
            f"go movetime {mt}\n"
            "quit\n"
        )
        out = subprocess.check_output(["./run_uci.sh"], input=cmd, text=True, stderr=subprocess.STDOUT)
        infos = [ln for ln in out.splitlines() if ln.startswith("info depth ")]
        last = infos[-1] if infos else ""
        bm = next((ln.split()[1] for ln in out.splitlines() if ln.startswith("bestmove ")), "?")
        d = re.search(r"depth (\d+)", last)
        s = re.search(r"score (cp -?\d+|mate -?\d+)", last)
        n = re.search(r"nps (\d+)", last)
        nps_m = int(n.group(1)) / 1e6 if n else 0.0
        print(f"  mt={mt:4d}ms | d={d.group(1) if d else '?':>2s} | {s.group(1) if s else '?':>9s} | {nps_m:.2f}M NPS | best={bm}")
