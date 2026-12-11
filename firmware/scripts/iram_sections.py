# Moves the scanner's code into IRAM: after each listed source compiles, its object's .text*/.literal*
# sections are renamed to .iram1.*, which the core's linker script places in IRAM. The S3's 16 KB
# instruction cache is shared by both cores, and core 0's USB and console code would otherwise push
# the scanner's code out (docs/scanner.md). Literals move too: Xtensa's l32r only reaches backwards
# from the code. Run for lib/core and lib/hal by scripts/lib_build.py. See docs/build.md.

import os
import re
import subprocess

from SCons.Environment import Base

Import("env")  # noqa: F821 (provided by PlatformIO: this library's build environment)

# Everything the scanner task on core 1 runs (lib/hal/scanner_task.cpp also holds scan_loop.h,
# lib/core/input_processor.cpp also holds debounce.h).
IRAM_SOURCES = [
    "lib/core/scan_schedule.cpp",
    "lib/core/input_processor.cpp",
    "lib/core/quadrature.cpp",
    "lib/core/rotary12.cpp",
    "lib/core/analog_filter.cpp",
    "lib/core/one_euro_filter.cpp",
    "lib/core/raw_chain.cpp",
    "lib/hal/shift_chain.cpp",
    "lib/hal/mux_adc.cpp",
    "lib/hal/scanner_task.cpp",
]


def tool(env, name):
    prefix = os.path.basename(env.subst("$CC"))[: -len("gcc")]  # e.g. xtensa-esp32s3-elf-
    bindir = os.path.join(env.PioPlatform().get_package_dir("toolchain-xtensa-esp-elf"), "bin")
    return os.path.join(bindir, prefix + name)


def move_to_iram(target, source, env):
    obj = str(target[0])
    try:
        headers = subprocess.run([tool(env, "objdump"), "-h", "-w", obj], capture_output=True, text=True,
                                 check=True).stdout
        sections = [name for name in re.findall(r"^\s*\d+\s+(\S+)", headers, re.M)
                    if name.startswith((".text", ".literal"))]
        if not sections:
            print(f"iram_sections: nothing to move in {obj}")
            return 1
        renames = [arg for name in sections for arg in ("--rename-section", f"{name}=.iram1{name}")]
        subprocess.run([tool(env, "objcopy"), *renames, obj], check=True)
    except (OSError, subprocess.CalledProcessError) as error:
        print(f"iram_sections: {obj}: {error}")
        return 1
    return 0


if env.get("PIOPLATFORM") == "espressif32":  # noqa: F821
    project = env.subst("$PROJECT_DIR")  # noqa: F821
    listed = {os.path.normcase(os.path.join(project, path)) for path in IRAM_SOURCES}
    missing = [path for path in IRAM_SOURCES if not os.path.isfile(os.path.join(project, path))]
    if missing:
        print("iram_sections: listed sources not found: " + ", ".join(missing))
        env.Exit(1)  # noqa: F821

    def middleware(env, node):
        if os.path.normcase(node.srcnode().get_abspath()) not in listed:
            return node
        obj = env.Object(node)
        # SCons' own AddPostAction: PlatformIO's wrapper delays actions on files that don't exist yet
        # (a clean build) and only runs them for the project's environment, never a library's.
        Base.AddPostAction(env, obj, move_to_iram)
        return obj

    env.AddBuildMiddleware(middleware)  # noqa: F821
