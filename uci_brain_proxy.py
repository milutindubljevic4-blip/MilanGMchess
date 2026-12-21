import json
import re
import subprocess
import sys
from pathlib import Path
import chess

from tal_tactics_layer import normalize_uci_move, apply_tactical_polish
from tal_persona_modes import decide_mode_board

BASE_DIR = Path(__file__).resolve().parent
FIXES_PATH = BASE_DIR / "learned_fixes.json"
ENGINE_CMD = ["./run_uci.sh"]


def load_fixes() -> dict:
    if not FIXES_PATH.exists():
        return {}
    try:
        return json.loads(FIXES_PATH.read_text(encoding="utf-8"))
    except Exception:
        return {}


def parse_position_moves(line: str) -> list[str]:
    if " moves " in line:
        tail = line.split(" moves ", 1)[1].strip()
        return [t.strip().lower() for t in tail.split() if t.strip()]
    return []


def build_board(moves_uci: list[str]) -> tuple[chess.Board, list[str]]:
    board = chess.Board()
    clean = []
    for u in moves_uci:
        norm = normalize_uci_move(board, u)
        try:
            mv = chess.Move.from_uci(norm)
            if mv in board.legal_moves:
                board.push(mv)
                clean.append(mv.uci())
                continue
        except Exception:
            pass
        break
    return board, clean


def fallback_legal_move(board: chess.Board) -> str:
    legal = list(board.legal_moves)
    if not legal:
        return "0000"
    for mv in legal:
        board.push(mv)
        is_mate = board.is_checkmate()
        board.pop()
        if is_mate:
            return mv.uci()

    def score_mv(mv: chess.Move) -> int:
        s = 0
        if board.is_castling(mv):
            s += 60
        if mv.promotion == chess.QUEEN:
            s += 90
        if board.is_capture(mv):
            vic = board.piece_at(mv.to_square)
            att = board.piece_at(mv.from_square)
            v_map = {1: 10, 2: 30, 3: 32, 4: 50, 5: 90}
            s += v_map.get(vic.piece_type if vic else 0, 0) - v_map.get(att.piece_type if att else 0, 0) // 3
        if board.gives_check(mv):
            s += 15
        return s

    legal.sort(key=score_mv, reverse=True)
    return legal[0].uci()


def main():
    fixes = load_fixes()
    moves_uci: list[str] = []
    last_cp = 0
    base_movetime = 800

    proc = subprocess.Popen(
        ENGINE_CMD,
        cwd=str(BASE_DIR),
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        bufsize=1,
    )

    def send_engine(cmd: str):
        if proc.stdin:
            proc.stdin.write(cmd + "\n")
            proc.stdin.flush()

    def wait_for_engine(token: str, collect_cp: bool = False) -> list[str]:
        nonlocal last_cp
        lines = []
        assert proc.stdout is not None
        while True:
            line = proc.stdout.readline()
            if not line:
                break
            line = line.rstrip("\n")
            lines.append(line)
            if collect_cp:
                cps = re.findall(r"score cp (-?\d+)", line)
                if cps:
                    last_cp = int(cps[-1])
            if line == token or line.startswith(token + " "):
                break
        return lines

    for raw in sys.stdin:
        line = raw.strip()
        if not line:
            continue

        if line == "uci":
            send_engine("uci")
            out = wait_for_engine("uciok")
            for l in out:
                print(l, flush=True)
            continue

        if line.startswith("setoption "):
            send_engine(line)
            continue

        if line == "isready":
            send_engine("setoption name EvalBlend value 0")
            send_engine("setoption name Ponder value Off")
            send_engine("isready")
            out = wait_for_engine("readyok")
            for l in out:
                print(l, flush=True)
            continue

        if line == "ucinewgame":
            current_fen = None
            moves_uci = []
            current_fen = None
            last_cp = 0
            send_engine("ucinewgame")
            continue

        if line.startswith("position "):
            if " fen " in f" {line} ":
                rest = line.split("position fen ", 1)[1].strip()
                if " moves " in rest:
                    fen_str, tail = rest.split(" moves ", 1)
                    fen_str = fen_str.strip()
                    moves_uci = [t.strip().lower() for t in tail.split() if t.strip()]
                else:
                    fen_str = rest
                    moves_uci = []
                current_fen = fen_str
                board = chess.Board(fen_str)
                clean = []
                for mv in moves_uci:
                    try:
                        move_obj = chess.Move.from_uci(mv)
                        if move_obj in board.legal_moves:
                            board.push(move_obj)
                            clean.append(mv)
                    except Exception:
                        pass
                moves_uci = clean
                pos_cmd = f"position fen {fen_str}" + (f" moves {' '.join(clean)}" if clean else "")
                send_engine(pos_cmd)
                continue
            moves_uci = parse_position_moves(line)
            if " startpos" in f" {line} ":
                current_fen = None
            if current_fen:
                board = chess.Board(current_fen)
                clean = []
                for _mv in moves_uci:
                    try:
                        _m = chess.Move.from_uci(_mv)
                        if _m in board.legal_moves:
                            board.push(_m)
                            clean.append(_mv)
                    except Exception:
                        pass
            else:
                board, clean = build_board(moves_uci)
            moves_uci = clean
            pos_cmd = "position startpos" if not clean else f"position startpos moves {' '.join(clean)}"
            send_engine(pos_cmd)
            continue

        if line.startswith("go"):
            if current_fen:
                board = chess.Board(current_fen)
                clean = []
                for _mv in moves_uci:
                    try:
                        _m = chess.Move.from_uci(_mv)
                        if _m in board.legal_moves:
                            board.push(_m)
                            clean.append(_mv)
                    except Exception:
                        pass
            else:
                board, clean = build_board(moves_uci)
            key = " ".join(clean)

            # Provjeri learned_fixes.json (uz strogu provjeru legalnosti)
            fix_entry = fixes.get(key)
            if fix_entry and isinstance(fix_entry, dict):
                cand = normalize_uci_move(board, str(fix_entry.get("fix", "")))
                bad = [str(x).lower() for x in fix_entry.get("bad", [])]
                try:
                    mv = chess.Move.from_uci(cand)
                    if mv in board.legal_moves and cand not in bad:
                        print(f"info string BRAIN LEARNED_FIX {cand}", flush=True)
                        print(f"bestmove {cand}", flush=True)
                        continue
                except Exception:
                    pass

            # Dinamički movetime prema fazi partije
            mt_match = re.search(r"movetime\s+(\d+)", line)
            req_mt = int(mt_match.group(1)) if mt_match else base_movetime
            mode, adj_mt, _ = decide_mode_board(board, last_cp, req_mt)

            if "movetime" in line:
                go_cmd = re.sub(r"movetime\s+\d+", f"movetime {adj_mt}", line)
            else:
                go_cmd = f"{line} movetime {adj_mt}"

            send_engine(go_cmd)
            out = wait_for_engine("bestmove", collect_cp=True)
            for l in out:
                if l.startswith("info "):
                    print(l, flush=True)

            raw_best = "0000"
            for l in out:
                if l.startswith("bestmove "):
                    raw_best = l.split()[1]

            polished, ptag = apply_tactical_polish(clean, raw_best, cp=last_cp)
            polished = (polished or "").strip().lower()
            try:
                mv = chess.Move.from_uci(polished)
                if mv not in board.legal_moves:
                    polished = fallback_legal_move(board)
                    ptag = "FALLBACK_LEGAL"
            except Exception:
                polished = fallback_legal_move(board)
                ptag = "FALLBACK_LEGAL"

            print(f"info string BRAIN {mode} {ptag}", flush=True)
            print(f"bestmove {polished}", flush=True)
            continue

        if line == "quit":
            send_engine("quit")
            break

        send_engine(line)

    try:
        proc.terminate()
    except Exception:
        pass


if __name__ == "__main__":
    main()
