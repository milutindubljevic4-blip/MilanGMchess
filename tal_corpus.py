import json, re, subprocess, sys
from pathlib import Path

CORPUS_DIR = Path("corpus")
LOG_PATH = Path("corpus_log.json")

def parse_headers(text: str):
    chunks = re.split(r'(?=\[Event\s+")', text.strip())
    out = []
    for c in chunks:
        if not c.strip():
            continue
        h = dict(re.findall(r'\[(\w+)\s+"([^"]*)"\]', c))
        out.append(h)
    return out

def main():
    if len(sys.argv) < 2:
        print("Upotreba:")
        print("  python3 tal_corpus.py add fajl.pgn [max_ply]")
        print("  python3 tal_corpus.py stats")
        raise SystemExit(0)

    cmd = sys.argv[1]
    log = json.loads(LOG_PATH.read_text(encoding="utf-8")) if LOG_PATH.exists() else {"games": []}

    if cmd == "stats":
        games = log.get("games", [])
        by_opp = {}
        for g in games:
            opp = g.get("opponent", "?")
            res = g.get("result", "?")
            d = by_opp.setdefault(opp, {"W": 0, "D": 0, "L": 0, "other": 0})
            if res == "1-0":
                d["W"] += 1 if g.get("milan_white") else 0
                d["L"] += 0 if g.get("milan_white") else 1
            elif res == "0-1":
                d["L"] += 1 if g.get("milan_white") else 0
                d["W"] += 0 if g.get("milan_white") else 1
            elif res == "1/2-1/2":
                d["D"] += 1
            else:
                d["other"] += 1
        print(f"Ukupno zabilježenih partija: {len(games)}")
        for opp, d in sorted(by_opp.items()):
            print(f"  {opp:20s} | W:{d['W']} D:{d['D']} L:{d['L']} other:{d['other']}")
        raise SystemExit(0)

    if cmd == "add" and len(sys.argv) >= 3:
        src = Path(sys.argv[2])
        max_ply = sys.argv[3] if len(sys.argv) > 3 else "24"
        if not src.exists():
            print(f"Nema fajla: {src}")
            raise SystemExit(1)

        dst = CORPUS_DIR / src.name
        dst.write_text(src.read_text(encoding="utf-8", errors="ignore"), encoding="utf-8")

        headers_list = parse_headers(dst.read_text(encoding="utf-8", errors="ignore"))
        for h in headers_list:
            w = h.get("White", "?")
            b = h.get("Black", "?")
            milan_white = "milangm" in w.lower()
            opp = b if milan_white else w
            log["games"].append({
                "file": dst.name,
                "date": h.get("Date", "?"),
                "eco": h.get("ECO", "?"),
                "result": h.get("Result", "*"),
                "milan_white": milan_white,
                "opponent": opp,
            })

        LOG_PATH.write_text(json.dumps(log, indent=2, ensure_ascii=False), encoding="utf-8")
        print(f"Sačuvano u {dst} ({len(headers_list)} partija).")

        # Pokreni učenje nad novim PGN-om (ako ima UCI poteza)
        subprocess.run(["python3", "tal_learn_pgn.py", str(dst), max_ply], check=False)
        subprocess.run(["python3", "tal_pgn_audit.py", str(dst)], check=False)

if __name__ == "__main__":
    main()
