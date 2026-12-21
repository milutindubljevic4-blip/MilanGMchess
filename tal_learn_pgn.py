import io, json, re, subprocess, sys
from pathlib import Path
import chess, chess.pgn

DB_PATH = Path("learned_fixes.json")

def norm_moves(toks):
    return " ".join(t.strip().lower() for t in toks if t.strip())

def uci_best_and_cp(moves_list, movetime=900):
    pos = "position startpos" if not moves_list else f"position startpos moves {' '.join(moves_list)}"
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
    return bm, (cps[-1] if cps else 0)

def extract_games_uci(text: str):
    games = []
    bio = io.StringIO(text)
    while True:
        game = chess.pgn.read_game(bio)
        if game is None:
            break
        headers = dict(game.headers)
        board = game.board()
        uci_moves = []
        for mv in game.mainline_moves():
            if mv in board.legal_moves:
                uci_moves.append(mv.uci())
                board.push(mv)
        if len(uci_moves) >= 8:
            games.append((headers, uci_moves))
    return games

def main():
    if len(sys.argv) < 2:
        print("Upotreba: python3 tal_learn_pgn.py igra.pgn [max_ply_za_ucenje]")
        raise SystemExit(0)

    pgn_path = Path(sys.argv[1])
    max_ply = int(sys.argv[2]) if len(sys.argv) > 2 else 24
    db = json.loads(DB_PATH.read_text(encoding="utf-8")) if DB_PATH.exists() else {}

    games = extract_games_uci(pgn_path.read_text(encoding="utf-8", errors="ignore"))
    if not games:
        print("Nije pronađena nijedna validna PGN partija.")
        raise SystemExit(0)

    added = 0
    for headers, moves in games:
        w = headers.get("White", "").lower()
        b = headers.get("Black", "").lower()
        res = headers.get("Result", "*")
        milan_white = "milangm" in w
        milan_black = "milangm" in b
        lost = (milan_white and res == "0-1") or (milan_black and res == "1-0")
        if not lost:
            continue

        for ply in range(4, min(len(moves) - 1, max_ply), 2):
            turn_white = (ply % 2 == 0)
            if (turn_white and not milan_white) or ((not turn_white) and not milan_black):
                continue
            prefix = moves[:ply]
            played = moves[ply]
            key = norm_moves(prefix)
            bm, cp = uci_best_and_cp(prefix, movetime=900)
            if bm != "0000" and bm != played and cp > -350 and cp < 250:
                entry = db.get(key, {"bad": [], "fix": bm, "hits": 0})
                if played not in entry["bad"]:
                    entry["bad"].append(played)
                entry["fix"] = bm
                entry["hits"] = entry.get("hits", 0) + 1
                db[key] = entry
                added += 1

    DB_PATH.write_text(json.dumps(db, indent=2, ensure_ascii=False), encoding="utf-8")
    print(f"Ažurirana baza {DB_PATH}: dodato/osvježeno unosa: {added} (ukupno: {len(db)})")

if __name__ == "__main__":
    main()
