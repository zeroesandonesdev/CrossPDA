"""
PlatformIO post script (extra_scripts = post:...): fail the build when the
program passes 95% of the app slot (CrossPDA design D21,
openspec/changes/pim-apps-ui), or the env's custom_flash_budget_percent
(the X4 Pro envs: 97%, hub-sync design "Flash", owner 2026-12-25).

It measures the program the same way as PlatformIO's "Flash:" line (the
platform's SIZECHECKCMD and SIZEPROGREGEXP) against the app slot size that
PlatformIO takes from the partition table (upload.maximum_size). To see the
check fail, set a lower limit:
  CROSSPDA_FLASH_BUDGET_PERCENT=50 pio run -e x4pro
"""

import os
import re
import subprocess

Import("env")  # noqa: F821  -- provided by PlatformIO at script load

BUDGET_PERCENT = 95
OVERRIDE_VAR = "CROSSPDA_FLASH_BUDGET_PERCENT"


def _program_size(env, elf_path):
    cmd = env.get("SIZECHECKCMD")
    if not cmd:
        return None
    # Split before substituting, as PlatformIO does, so paths with spaces stay whole.
    args = cmd if isinstance(cmd, list) else cmd.split()
    args = env.subst([arg.replace("$SOURCES", elf_path) for arg in args])
    out = subprocess.run(
        args,
        capture_output=True,
        text=True,
        env={**os.environ, "PATH": env["ENV"]["PATH"]},
        check=False,
    )
    if out.returncode != 0:
        return None
    pattern = re.compile(env.get("SIZEPROGREGEXP", ""))
    size = 0
    for line in out.stdout.splitlines():
        match = pattern.search(line.strip())
        if match:
            size += sum(int(value) for value in match.groups())
    return size


def _check_flash_budget(target, source, env):
    percent = float(os.environ.get(OVERRIDE_VAR) or env.GetProjectOption("custom_flash_budget_percent", BUDGET_PERCENT))
    slot = int(env.BoardConfig().get("upload.maximum_size", 0))
    size = _program_size(env, str(source[0]))
    if not slot or not size:
        print("Error: flash budget check could not read the program or app slot size")
        return 1
    limit = int(slot * percent / 100)
    print(f"Flash budget: {size:,} of {limit:,} B ({percent:g}% of the {slot:,} B app slot)")
    if size > limit:
        print(f"Error: the program is {size - limit:,} B over the flash budget (design D21)")
        return 1
    return 0


env.AddPostAction(  # noqa: F821
    "checkprogsize",
    env.VerboseAction(_check_flash_budget, "Checking flash budget"),  # noqa: F821
)
