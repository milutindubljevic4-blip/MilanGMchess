import sys
import chess

def decide_mode_board(board: chess.Board, cp: int, base_mt: int = 800):
    plies = board.ply()
    queens = len(board.pieces(chess.QUEEN, chess.WHITE)) + len(board.pieces(chess.QUEEN, chess.BLACK))
    major_minor = (
        len(board.pieces(chess.ROOK, chess.WHITE)) + len(board.pieces(chess.ROOK, chess.BLACK))
        + len(board.pieces(chess.BISHOP, chess.WHITE)) + len(board.pieces(chess.BISHOP, chess.BLACK))
        + len(board.pieces(chess.KNIGHT, chess.WHITE)) + len(board.pieces(chess.KNIGHT, chess.BLACK))
    )

    # Hikaru mod: prljava kontra i žilava odbrana kad evaluacija padne
    if cp < -60:
        mult = 1.95 if cp < -130 else 1.6
        return "HIKARU_DEF", int(base_mt * mult), "0"

    # Magnus mod: rana ili kasna završnica po materijalu (ne samo po broju poteza)
    if plies >= 56 or (queens == 0 and major_minor <= 6):
        mult = 1.6 if abs(cp) < 250 else 1.25
        return "MAGNUS_END", int(base_mt * mult), "1"

    # Talj mod: inicijativa i pritisak u otvaranju/sredini
    return "TAL_ATTACK", base_mt, "0"

def decide_mode(plies: int, cp: int, base_mt: int = 800):
    if cp < -60:
        mult = 1.95 if cp < -130 else 1.6
        return "HIKARU_DEF", int(base_mt * mult), "0"
    if plies >= 56:
        mult = 1.5 if abs(cp) < 250 else 1.2
        return "MAGNUS_END", int(base_mt * mult), "1"
    return "TAL_ATTACK", base_mt, "0"

if __name__ == "__main__":
    plies = int(sys.argv[1]) if len(sys.argv) > 1 else 0
    cp = int(sys.argv[2]) if len(sys.argv) > 2 else 0
    base_mt = int(sys.argv[3]) if len(sys.argv) > 3 else 800
    mode, mt, no_book = decide_mode(plies, cp, base_mt)
    print(f"MODE={mode} MOVETIME={mt} TAL_NO_BOOK={no_book}")
