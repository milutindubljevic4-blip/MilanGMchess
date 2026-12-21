from pathlib import Path

p = Path("main.cpp")
src = p.read_text(encoding="utf-8")

old_block = "int hd = (max_depth - (t % 2) >= 1) ? (max_depth - (t % 2)) : 1;"
new_block = (
    "int delta_d = (t % 3 == 1) ? 1 : ((t % 3 == 2) ? 0 : -1);\n"
    "            int hd = std::max(1, std::min(max_depth + 1, max_depth + delta_d));"
)

if old_block in src:
    src = src.replace(old_block, new_block, 1)
    p.write_text(src, encoding="utf-8")
    print("OK: SMP depth spread updated")
else:
    print("NOT FOUND: check run_search_threads in main.cpp")
