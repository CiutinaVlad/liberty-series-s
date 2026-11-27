#!/usr/bin/env python3
"""Replace git symlinks that were checked out as plain text files (Windows without
core.symlinks) with copies of their targets, in a repo and all its submodules.

Usage: python scripts/fix_symlinks.py upstream/LibertyRecomp
Only touches files git records as symlinks (mode 120000) whose working copy is still the
one-line link text, so rerunning is harmless.
"""
import shutil
import subprocess
import sys
from pathlib import Path


def git(cwd, *args):
    return subprocess.run(["git", *args], cwd=cwd, check=True, capture_output=True, text=True).stdout


def repos(root: Path):
    yield root
    out = git(root, "submodule", "foreach", "--quiet", "--recursive", "echo $displaypath")
    for line in out.splitlines():
        if line.strip():
            yield root / line.strip()


def fix_repo(repo: Path) -> int:
    fixed = 0
    for line in git(repo, "ls-files", "-s").splitlines():
        meta, path = line.split("\t", 1)
        if not meta.startswith("120000"):
            continue
        link = repo / path
        if link.is_symlink() or not link.is_file():
            continue
        target_rel = link.read_text(encoding="utf-8", errors="replace").strip()
        if "\n" in target_rel or len(target_rel) > 400:
            continue  # already replaced with real content
        target = (link.parent / target_rel).resolve()
        if not target.exists():
            print(f"skip (target missing): {link} -> {target_rel}")
            continue
        link.unlink()
        if target.is_dir():
            shutil.copytree(target, link)
        else:
            shutil.copy2(target, link)
        fixed += 1
    return fixed


def main():
    root = Path(sys.argv[1] if len(sys.argv) > 1 else ".").resolve()
    total = 0
    for repo in repos(root):
        n = fix_repo(repo)
        if n:
            print(f"{repo.relative_to(root.parent)}: replaced {n} symlink(s)")
        total += n
    print(f"done, {total} replaced")


if __name__ == "__main__":
    main()
