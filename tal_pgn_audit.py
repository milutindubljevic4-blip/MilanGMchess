import re, subprocess, sys
from pathlib import Path

def split_pgns(text: str):
    chunks = re.split(r'(?=\[Event\s+")', text.strip())
    return [c.strip() for c in chunks if c.strip()]

def parse_pgn(chunk: str):
    headers = dict(re.findall(r'\[(\w+)\s+"([^"]*)"\]', chunk))
    body = re.sub(r'\[[^\]]*\]', ' ', chunk)
    body = re.sub(r'\{[^}]*\}', ' ', body)
    body = re.sub(r'\([^)]*\)', ' ', body)
    tokens = [
        t for t in body.split()
        if not re.match(r'^\d+\.+$', t) and t not in ("1-0", "0-1", "1/2-1/2", "*")
    ]
    return headers, tokens

def eval_uci(moves_uci, movetime=250):
    pos = "position startpos" if not moves_uci else f"position startpos moves {' '.join(moves_uci)}"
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
    scores = re.findall(r"score cp (-?\d+)", out)
    return int(scores[-1]) if scores else None

def main():
    if len(sys.argv) < 2:
        print("Upotreba: python3 tal_pgn_audit.py games.pgn [--deep]")
        raise SystemExit(0)

    deep = "--deep" in sys.argv
    pgn_file = Path(sys.argv[1])
    if not pgn_file.exists():
        print(f"Nema fajla: {pgn_file}")
        raise SystemExit(1)

    games = split_pgns(pgn_file.read_text(encoding="utf-8", errors="ignore"))
    print(f"Pronađeno partija: {len(games)}")

    for i, chunk in enumerate(games, 1):
        h, tok = parse_pgn(chunk)
        w = h.get("White", "?")
        b = h.get("Black", "?")
        res = h.get("Result", "?")
        eco = h.get("ECO", "?")
        term = h.get("Termination", "?")
        print(f"\n[{i}] {w} vs {b} | {eco} | {res} | {term} | polupoteza: {len(tok)}")
        if tok:
            print("    Kraj:", " ".join(tok[-10:]))

        if deep and len(tok) >= 8:
            # Napomena: ovaj --deep režim radi samo ako PGN ima UCI poteze;
            # za SAN PGN iz Chessis-a prvo ga prebaci u UCI ili koristi za brzi pregled.
            uci_like = [t for t in tok if re.match(r"^[a-h][1-8][a-h][1-8][qrbn]?$", t)]
            if len(uci_like) == len(tok):
                prev = None
                for ply in range(6, len(uci_like) + 1, 2):
                    sc = eval_uci(uci_like[:ply], movetime=200)
                    if sc is not None and prev is not None and abs(sc - prev) >= 120:
                        print(f"    Skok ocjene na ply {ply}: {prev} -> {sc} cp")
                    prev = sc

if __name__ == "__main__":
    main()
