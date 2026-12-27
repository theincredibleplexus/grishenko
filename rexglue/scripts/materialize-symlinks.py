"""Replace git's symbolic-link placeholders with copies of what they point at.

Git for Windows checks a symbolic link out as a small text file holding the
link's target, unless Windows Developer Mode is on and core.symlinks is true.
libmspack (thirdparty/libmspack) keeps some of its sources as such links, so
on Windows they do not compile until the placeholders are replaced.

Usage: python materialize-symlinks.py <repository> [<repository> ...]
  e.g. python rexglue/scripts/materialize-symlinks.py rexglue/thirdparty/libmspack

Each copy is marked "assume unchanged" in that repository, so git does not
report it as a change. Run it again after the submodule is fetched afresh.
"""
import os
import shutil
import subprocess
import sys


def main() -> int:
    failed = 0
    for repo in sys.argv[1:]:
        out = subprocess.run(
            ["git", "-C", repo, "ls-files", "-s"],
            check=True, capture_output=True, text=True,
        ).stdout
        links = [line.split("\t", 1)[1] for line in out.splitlines()
                 if line.startswith("120000")]
        for rel in links:
            path = os.path.join(repo, rel)
            if os.path.islink(path):
                continue  # already a real link
            target = subprocess.run(
                ["git", "-C", repo, "cat-file", "-p", f"HEAD:{rel}"],
                check=True, capture_output=True, text=True,
            ).stdout.strip()
            src = os.path.normpath(os.path.join(os.path.dirname(path), target))
            if os.path.isfile(src):
                shutil.copyfile(src, path)
                subprocess.run(
                    ["git", "-C", repo, "update-index", "--assume-unchanged", rel],
                    check=True,
                )
                print(f"copied  {rel} <- {target}")
            else:
                failed += 1
                print(f"SKIPPED {rel} -> {target} (what it points at is not a file)")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
