import os, re, subprocess, sys

import json
from pathlib import Path

FIX_DB_PATH = Path("learned_fixes.json")

def load_learned_fix(moves_norm: str):
    if not FIX_DB_PATH.exists():
        return None
    try:
        db = json.loads(FIX_DB_PATH.read_text(encoding="utf-8"))
        item = db.get(moves_norm)
        if item and item.get("fix"):
            return item["fix"]
    except Exception:
        return None
    return None

STRUCT_BOOK = {
    # 1.e4 — brzi razvoj, rokada i oštri Taljevi nastavci
    "e2e4": "c7c5",
    "e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 a7a6": "c1g5",
    "e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 e7e6": "g2g4",
    "e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 a7a6 c1e3": "e7e5",
    "e2e4 e7e6 d2d4 d7d5 b1c3 f8b4 f1d3 d5e4 d3e4 g8f6": "e4d3",
    "e2e4 c7c6 d2d4 d7d5 b1c3 d5e4 c3e4 c8f5": "e4g3",
    # 1.d4 / A80 Holandska — čvrsta struktura i brz razvoj bez ranog g4/Qd3
    "d2d4 f7f5": "g1f3",
    "d2d4 f7f5 g1f3 g8f6 g2g3 e7e6": "f1g2",
    "d2d4 f7f5 g1f3 g8f6 g2g3 e7e6 f1g2": "f8e7",
    "d2d4 f7f5 g1f3 g8f6 g2g3 e7e6 f1g2 f8e7": "e1g1",
    "d2d4 g8f6 g1f3 d5 e2e3 c7c5 b2b3 b8c6": "c1b2",
    "d2d4 g8f6 g1f3 d5 e2e3 c7c5 b2b3 b8c6 c1b2": "f1d3",
}

CASTLE_MOVES = {"e1g1", "e1c1", "e8g8", "e8c8"}

def norm_moves(s: str) -> str:
    return " ".join(s.strip().lower().split())

def count_plies(moves_str: str) -> int:
    m = norm_moves(moves_str)
    return 0 if not m else len(m.split())

def has_castled_hint(moves_str: str, is_white: bool) -> bool:
    toks = norm_moves(moves_str).split()
    targets = ("e1g1", "e1c1") if is_white else ("e8g8", "e8c8")
    return any(t in targets for t in toks)

def uci_eval(moves_str: str, movetime: int = 800):
    moves = norm_moves(moves_str)
    pos = "position startpos" if not moves else f"position startpos moves {moves}"
    cmd = (
        "uci\n"
        "setoption name Threads value 3\n"
        "setoption name EvalBlend value 0\n"
        "setoption name Ponder value Off\n"
        "isready\n"
        f"{pos}\n"
        f"go movetime {movetime}\n"
        "quit\n"
    )
    out = subprocess.check_output(["./run_uci.sh"], input=cmd, text=True, stderr=subprocess.STDOUT)
    bm = next((ln.split()[1] for ln in out.splitlines() if ln.startswith("bestmove ")), "0000")
    cps = [int(x) for x in re.findall(r"score cp (-?\d+)", out)]
    mates = [int(x) for x in re.findall(r"score mate (-?\d+)", out)]
    depths = [int(x) for x in re.findall(r"\bdepth (\d+)", out)]
    nps = [int(x) for x in re.findall(r"\bnps (\d+)", out)]
    return {
        "bm": bm,
        "cp": cps[-1] if cps else 0,
        "mate": mates[-1] if mates else None,
        "depth": depths[-1] if depths else 0,
        "nps": nps[-1] if nps else 0,
    }

def is_passive_retreat(move: str) -> bool:
    if len(move) < 4 or move in CASTLE_MOVES:
        return False
    src, dst = move[:2], move[2:4]
    return dst[1] in ("1", "2", "7", "8") and src != dst

def pick_move_max(moves_str: str, base_mt: int = 800):
    moves = norm_moves(moves_str)
    plies = count_plies(moves)
    is_white = (plies % 2 == 0)

    # 1) Knjiga za brz razvoj, strukturu i rokadu u ranim potezima
    if os.environ.get("TAL_NO_BOOK") != "1" and moves in STRUCT_BOOK:
        return STRUCT_BOOK[moves], "BOOK_STRUCT"
    if os.environ.get("TAL_NO_FIX") != "1":
        learned = load_learned_fix(moves)
        if learned:
            return learned, "LEARNED_FIX"

    st = uci_eval(moves, movetime=base_mt)
    bm, cp, mate = st["bm"], st["cp"], st["mate"]

    # 2) Ako ima forsirani mat, odmah udaraj
    if mate is not None and mate > 0:
        return bm, f"MATE_IN_{mate}"

    # 3) Dinamičko pojačanje pod pritiskom, u završnici ili kad se traži oštar preokret
    need_deep = (
        cp < -60
        or (plies >= 56 and abs(cp) < 180)
        or (plies >= 14 and not has_castled_hint(moves, is_white) and cp < 40)
    )
    if need_deep:
        mult = 1.9 if cp < -120 else 1.55
        st2 = uci_eval(moves, movetime=int(base_mt * mult))
        if st2["bm"] != "0000":
            # Zadrži dublji nalaz ako ne pogoršava mat situaciju
            if st2["mate"] is not None and st2["mate"] < 0 and (mate is None or mate >= 0):
                pass
            else:
                st = st2
                bm, cp, mate = st["bm"], st["cp"], st["mate"]

    # 4) Oznaka režima za praćenje u testovima
    tag = f"DEEP(d={st['depth']},cp={cp})" if need_deep else f"TAL_SHARP(d={st['depth']},cp={cp})"
    if is_passive_retreat(bm) and abs(cp) < 100:
        tag += "|PASSIVE_WARN"
    return bm, tag

if __name__ == "__main__":
    mt = int(sys.argv[1]) if len(sys.argv) > 1 else 800
    moves = " ".join(sys.argv[2:]) if len(sys.argv) > 2 else ""
    mv, why = pick_move_max(moves, base_mt=mt)
    print(f"{mv}  [{why}]")

from tal_tactics_layer import apply_tactical_polish
def polish_final_move(moves_uci, move_uci, tag, cp=0):
    if tag == 'LEARNED_FIX':
        return move_uci, tag
    polished, ptag = apply_tactical_polish(moves_uci, move_uci, cp=cp)
    return polished, (tag if ptag == 'UCI_POLISHED' else f'{tag}+{ptag}')
