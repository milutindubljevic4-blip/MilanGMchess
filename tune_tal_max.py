from pathlib import Path

p = Path("main.cpp")
src = p.read_text(encoding="utf-8")

marker = "// MILANGM_TAL_MAX_V1"
if marker in src:
    print("Already patched with MILANGM_TAL_MAX_V1")
    raise SystemExit(0)

old_king = """                king_zone_bonus += att_units * 7;
                king_zone_bonus += open_near_them * 8;
                king_zone_bonus -= def_hit * 8;

                if (king_zone_bonus > 65) king_zone_bonus = 65;
                if (king_zone_bonus < -65) king_zone_bonus = -65;"""

new_king = """                // MILANGM_TAL_MAX_V1: jaci napad + preciznija kazna za otvorenu zonu kralja
                int attackers_kind = 0;
                if (b.pieces[us][QUEEN]  & t_zone) attackers_kind++;
                if (b.pieces[us][ROOK]   & t_zone) attackers_kind++;
                if (b.pieces[us][BISHOP] & t_zone) attackers_kind++;
                if (b.pieces[us][KNIGHT] & t_zone) attackers_kind++;

                int coord_bonus = (attackers_kind >= 2) ? (attackers_kind * 7) : 0;
                king_zone_bonus += att_units * 9 + coord_bonus;
                king_zone_bonus += open_near_them * 11;
                king_zone_bonus -= def_hit * 6;

                if (king_zone_bonus > 95) king_zone_bonus = 95;
                if (king_zone_bonus < -80) king_zone_bonus = -80;"""

if old_king not in src:
    print("Block not found; check MILANGM_TAL_KING_V1 in main.cpp")
    raise SystemExit(1)

src = src.replace(old_king, new_king, 1)
p.write_text(src, encoding="utf-8")
print("OK: MILANGM_TAL_MAX_V1 applied")
