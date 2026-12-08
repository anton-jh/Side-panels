# Writes build_info_generated.h (git hash, build id, build time) into the build directory.
# Only the file that includes it recompiles when it changes. See docs/build.md.

import datetime
import os
import subprocess

Import("env")  # noqa: F821 (provided by PlatformIO)


def git(*args):
    try:
        return subprocess.run(
            # No optional locks: don't take index.lock while an editor's git is running.
            ["git", "--no-optional-locks", *args],
            cwd=env.subst("$PROJECT_DIR"),  # noqa: F821
            capture_output=True,
            text=True,
            check=True,
        ).stdout.strip()
    except (OSError, subprocess.CalledProcessError):
        return None


commit = git("rev-parse", "--short=10", "HEAD")
if commit is None:
    version = "unknown"
    build_id = 0
else:
    # Only changes inside firmware/ count as dirty. "-dirty?" = couldn't tell.
    status = git("status", "--porcelain", "--", ".")
    suffix = "-dirty?" if status is None else ("-dirty" if status else "")
    version = commit + suffix
    # Sent over the link so unit A can warn when unit B runs another build: the first 7 hex
    # digits of the commit (28 bits), bit 31 = dirty.
    build_id = int(commit[:7], 16) | (0x80000000 if suffix else 0)

build_time = datetime.datetime.now().strftime("%Y-%m-%d %H:%M")

out_dir = os.path.join(env.subst("$BUILD_DIR"), "generated")  # noqa: F821
os.makedirs(out_dir, exist_ok=True)
header = (
    "#pragma once\n"
    f'#define FW_GIT_VERSION "{version}"\n'
    f"#define FW_BUILD_ID 0x{build_id:08X}u\n"
    f'#define FW_BUILD_TIME "{build_time}"\n'
)
path = os.path.join(out_dir, "build_info_generated.h")
old = None
if os.path.exists(path):
    with open(path, encoding="utf-8") as f:
        old = f.read()
if old != header:
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(header)

env.Append(CPPPATH=[out_dir])  # noqa: F821
