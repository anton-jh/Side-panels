# After linking, fails the build if one of the scanner's key functions is not in IRAM. Catches what
# scripts/iram_sections.py can't see, such as a template linked from a copy in flash code.
# See docs/build.md.

import os
import re
import subprocess

Import("env")  # noqa: F821 (provided by PlatformIO)

# As nm -C prints them; each must start one symbol's name.
MUST_BE_IN_IRAM = [
    "ScanLoop<ScannerTask::Hardware>::poll(",
    "ScannerTask::loop(",
    "ScanSchedule::poll(",
    "InputProcessor::onChainRead(",
    "ShiftChain::read(",
    "MuxAdc::convert(",
]


def tool(env, name):
    prefix = os.path.basename(env.subst("$CC"))[: -len("gcc")]  # e.g. xtensa-esp32s3-elf-
    bindir = os.path.join(env.PioPlatform().get_package_dir("toolchain-xtensa-esp-elf"), "bin")
    return os.path.join(bindir, prefix + name)


def check_iram(target, source, env):
    elf = str(target[0])
    try:
        headers = subprocess.run([tool(env, "objdump"), "-h", "-w", elf], capture_output=True, text=True,
                                 check=True).stdout
        symbols = subprocess.run([tool(env, "nm"), "-C", elf], capture_output=True, text=True, check=True).stdout
    except (OSError, subprocess.CalledProcessError) as error:
        print(f"check_iram: {error}")
        return 1
    found = re.search(r"\s\.iram0\.text\s+([0-9a-f]+)\s+([0-9a-f]+)", headers)
    if not found:
        print("check_iram: no .iram0.text section")
        return 1
    size, start = int(found.group(1), 16), int(found.group(2), 16)

    failed = []
    for name in MUST_BE_IN_IRAM:
        addresses = [int(line.split()[0], 16) for line in symbols.splitlines()
                     if len(line.split(None, 2)) == 3 and line.split(None, 2)[2].startswith(name)]
        if not addresses:
            failed.append(f"{name} not found")
        elif not all(start <= address < start + size for address in addresses):
            failed.append(f"{name} not in IRAM")
    if failed:
        print("check_iram: " + "; ".join(failed))
        return 1
    return 0


env.AddPostAction("$BUILD_DIR/${PROGNAME}.elf", check_iram)  # noqa: F821
