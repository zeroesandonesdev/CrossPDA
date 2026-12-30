"""Delete build cache entries that no build has used for 7 days.

SCons never removes anything from build_cache_dir. It updates an entry's
modification time on every cache hit, so an old time means an unused entry.
"""

import re
import time
from pathlib import Path

MAX_AGE_DAYS = 7
ENTRY_DIR = re.compile(r"[0-9A-F]{2}")
ENTRY_NAME = re.compile(r"[0-9A-Fa-f]{32,}")


def prune(cache_dir, now, max_age_days=MAX_AGE_DAYS):
    """Return (files, bytes) removed. Only touches files named like SCons cache entries."""
    cutoff = now - max_age_days * 86400
    files = size = 0
    if not cache_dir.is_dir():
        return files, size
    for folder in cache_dir.iterdir():
        if not ENTRY_DIR.fullmatch(folder.name) or folder.is_symlink() or not folder.is_dir():
            continue
        for entry in folder.iterdir():
            if not ENTRY_NAME.fullmatch(entry.name):
                continue
            try:
                info = entry.lstat()
                if info.st_mtime >= cutoff:
                    continue
                entry.unlink()
            except OSError:
                continue  # Another build may have removed it; never fail a build over this.
            files += 1
            size += info.st_size
    return files, size


def main(env):
    cache_dir = env.GetProjectConfig().get("platformio", "build_cache_dir")
    if not cache_dir:
        return
    try:
        files, size = prune(Path(env.subst("$PROJECT_DIR")) / cache_dir, time.time())
    except OSError as error:
        print(f"Build cache: not pruned ({error})")
        return
    if files:
        print(f"Build cache: removed {files} entries unused for {MAX_AGE_DAYS} days ({size / 2**20:.0f} MB)")


if "Import" in globals():
    Import("env")  # noqa: F821 -- provided by PlatformIO
    main(env)  # noqa: F821
