import sys, re
from pathlib import Path

pgn_path = Path(sys.argv[1]) if len(sys.argv) > 1 else Path("last_game.pgn")
if not pgn_path.exists():
    print(f"Nema fajla: {pgn_path} (snimi PGN iz Chessis-a pa pokreni: python3 tal_triage.py putanja.pgn)")
    raise SystemExit(0)

txt = pgn_path.read_text(encoding="utf-8", errors="ignore")
headers = dict(re.findall(r'\[(\w+)\s+"([^"]*)"\]', txt))
result = headers.get("Result", "?")
term = headers.get("Termination", "?")
eco = headers.get("ECO", "?")
opening = headers.get("Opening", "?")
white = headers.get("White", "?")
black = headers.get("Black", "?")

moves_only = re.sub(r'\[[^\]]*\]', '', txt)
moves_only = re.sub(r'\{[^}]*\}', '', moves_only)
tokens = [t for t in moves_only.split() if not re.match(r'^\d+\.+$', t) and t not in ("1-0", "0-1", "1/2-1/2", "*")]

print(f"{white} vs {black} | ECO {eco} ({opening}) | {result} | {term}")
print(f"Ukupno polupoteza: {len(tokens)}")
if len(tokens) >= 12:
    print("Završnica (zadnjih 12 poteza):", " ".join(tokens[-12:]))
