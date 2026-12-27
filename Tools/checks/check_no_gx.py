#!/usr/bin/env python3
"""Rule number one: nothing in this port translates or calls GX.

check_no_gx.py                 count what is left in the game's source, by folder
check_no_gx.py --strict        the same, and fail if anything is left
check_no_gx.py --elf FILE NM   fail if the finished program contains a GX, GD or GF function, or lacks one that it calls
                               (a weak function nobody defines: the linker turns the call into nothing)
"""
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
CALL = re.compile(r"\b(?:GX|GD|GF)[A-Z]\w*\s*\(")
SYMBOL = re.compile(r"\b[tTwW]\s+(?:_Z\d+)?((?:GX|GD|GF)[A-Z]\w*)")
# What libctru and the compiler's library leave open on purpose, and forge.test's part in builds without it.
OPTIONAL = {"__cxa_pure_virtual", "__deregister_frame_info", "__register_frame_info", "__gnu_Unwind_Find_exidx", "__syscall_tls_create",
            "__syscall_tls_delete", "__syscall_tls_get", "__syscall_tls_set", "userAppExit", "userAppInit", "ft_close_hook", "ft_begin"}
COMMENT = re.compile(r"//[^\n]*|/\*.*?\*/", re.S)
STRING = re.compile(r'"(?:\\.|[^"\\\n])*"')


def without_dead_code(text):
    """Drop comments, strings and blocks under #if 0."""
    text = STRING.sub('""', COMMENT.sub(lambda m: "\n" * m.group().count("\n"), text))
    kept, dead, depth = [], 0, 0
    for line in text.split("\n"):
        word = line.strip()
        if dead:
            if re.match(r"#\s*if", word):
                depth += 1
            elif re.match(r"#\s*endif", word):
                depth -= 1
                dead = depth > 0
            elif depth == 1 and re.match(r"#\s*(else|elif)", word):
                dead = depth = 0
            kept.append("")
        elif re.match(r"#\s*if\s+0\b", word):
            dead, depth = 1, 1
            kept.append("")
        else:
            kept.append(line)
    return "\n".join(kept)


def sources():
    for top in ("Source", "Tools"):
        for path in sorted((ROOT / top).rglob("*")):
            if path.suffix in {".c", ".cc", ".cpp", ".h", ".hpp", ".inc"}:
                yield path


def main():
    if "--elf" in sys.argv:
        at = sys.argv.index("--elf")
        elf, nm = sys.argv[at + 1], sys.argv[at + 2]
        symbols = subprocess.run([nm, elf], capture_output=True, text=True, check=True).stdout
        found = sorted(set(SYMBOL.findall(symbols)))
        weak = set(re.findall(r"^ +w (\S+)$", symbols, re.M))
        # Without the receiver, ft_begin is absent and gForge stays false.
        # When linked with the receiver, both exit paths must be available.
        optional = OPTIONAL | {"ft_finish", "ft_abort", "ft_frames", "ww_lcd_plan", "ww_chip_check"} if "ft_begin" in weak else OPTIONAL
        lacking = sorted(name for name in weak if name not in optional and not name.startswith("_ZTH"))
        for name in lacking:
            print("called, but not in the program:", name)
        for name in found:
            print("GX function in the program:", name)
        print("rule number one:", "BROKEN" if found else "kept", f"({len(found)} functions)")
        return bool(found or lacking)
    folders, files, total = {}, 0, 0
    for path in sources():
        n = len(CALL.findall(without_dead_code(path.read_text(errors="replace"))))
        if not n:
            continue
        files += 1
        total += n
        folder = "/".join(path.relative_to(ROOT).parts[:5][:-1])
        folders.setdefault(folder, []).append((n, path.name))
    for folder, items in sorted(folders.items(), key=lambda i: -sum(n for n, _ in i[1])):
        most = ", ".join(f"{name} {n}" for n, name in sorted(items, reverse=True)[:6])
        print(f"{sum(n for n, _ in items):6} calls in {len(items):3} files  {folder}: {most}")
    print(f"{total:6} calls in {files:3} files still to rewrite")
    return bool(total) and "--strict" in sys.argv


sys.exit(main())
