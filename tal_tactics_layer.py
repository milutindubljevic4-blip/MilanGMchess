import chess

PROMO_MAP = {"q": chess.QUEEN, "r": chess.ROOK, "b": chess.BISHOP, "n": chess.KNIGHT}

def normalize_uci_move(board: chess.Board, uci_str: str) -> str:
    s = (uci_str or "").strip().lower()
    if not s or s == "0000":
        return s
    candidates = [s]
    if len(s) == 5:
        candidates.append(s[:4] + "q")
    elif len(s) == 4:
        candidates.append(s + "q")
    for cand in candidates:
        try:
            mv = chess.Move.from_uci(cand)
            if mv in board.legal_moves:
                return mv.uci()
        except Exception:
            pass
    # Posljednji osigurač: ako je promocija na zadnji red, uzmi kraljicu
    for mv in board.legal_moves:
        if mv.promotion and mv.uci().startswith(s[:4]):
            return mv.uci()
    return s

def has_castling_rights_now(board: chess.Board) -> bool:
    turn = board.turn
    return board.has_kingside_castling_rights(turn) or board.has_queenside_castling_rights(turn)

def pick_castle_if_needed(board: chess.Board, candidate_uci: str, cp: int) -> str | None:
    ply = board.ply()
    if ply > 24 or board.is_check():
        return None
    castles = [m for m in board.legal_moves if board.is_castling(m)]
    if not castles:
        return None
    # Kratka rokada ima prioritet, zatim duga
    castles.sort(key=lambda m: 0 if board.is_kingside_castling(m) else 1)
    best_castle = castles[0].uci()

    # Ako kandidat gura kralja u šetnju po centru dok je rokada slobodna, rokira odmah
    king_wander = candidate_uci in ("e1d1", "e1f1", "e1e2", "e8d8", "e8f8", "e8e7")
    if king_wander and cp > -220:
        return best_castle

    # Ako je već razvijeno bar 2 lake figure i nema neposrednog taktičkog dobitka, daj prednost rokadi
    minor_dev = sum(
        1 for sq in (chess.B1, chess.G1, chess.C1, chess.F1)
        if board.piece_at(sq) is None
    ) if board.turn == chess.WHITE else sum(
        1 for sq in (chess.B8, chess.G8, chess.C8, chess.F8)
        if board.piece_at(sq) is None
    )
    if ply >= 10 and minor_dev >= 2 and candidate_uci.startswith(("h2h3", "a2a3", "h7h6", "a7a6")):
        return best_castle
    return None

def attack_score_bonus(board: chess.Board, mv: chess.Move) -> int:
    score = 0
    if board.gives_check(mv):
        score += 25
    if board.is_capture(mv):
        victim = board.piece_at(mv.to_square)
        attacker = board.piece_at(mv.from_square)
        if victim:
            val = {1: 1, 2: 3, 3: 3, 4: 5, 5: 9}.get(victim.piece_type, 0)
            att = {1: 1, 2: 3, 3: 3, 4: 5, 5: 9}.get(attacker.piece_type if attacker else 1, 1)
            score += max(0, (val - att) * 15) + 10
    if board.is_castling(mv):
        score += 45
    return score

def apply_tactical_polish(moves_uci: list[str], raw_best_uci: str, cp: int = 0) -> tuple[str, str]:
    board = chess.Board()
    for u in moves_uci:
        norm = normalize_uci_move(board, u)
        try:
            mv = chess.Move.from_uci(norm)
            if mv in board.legal_moves:
                board.push(mv)
        except Exception:
            break

    cand = normalize_uci_move(board, raw_best_uci)
    castle = pick_castle_if_needed(board, cand, cp)
    if castle:
        return castle, "CASTLE_PRIORITY"

    # U završnici bez dama preferiraj aktivan potez koji daje šah ili čistu dobit
    queens = len(board.pieces(chess.QUEEN, chess.WHITE)) + len(board.pieces(chess.QUEEN, chess.BLACK))
    if queens == 0 and abs(cp) < 180:
        best_mv = None
        best_sc = 0
        for mv in board.legal_moves:
            sc = attack_score_bonus(board, mv)
            if sc > best_sc:
                best_sc = sc
                best_mv = mv
        if best_mv and best_sc >= 35 and cand not in ("e1g1", "e1c1", "e8g8", "e8c8"):
            return best_mv.uci(), "MAGNUS_ACTIVE"

    return cand, "UCI_POLISHED"
