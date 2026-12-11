# The extra script of lib/core and lib/hal (library.json takes only one): strict warnings, and the
# scanner's code in IRAM. See docs/build.md.

import os

Import("env")  # noqa: F821 (provided by PlatformIO: this library's build environment)

scripts = os.path.join(env.subst("$PROJECT_DIR"), "scripts")  # noqa: F821
for script in ("strict_warnings.py", "iram_sections.py"):
    env.SConscript(os.path.join(scripts, script), exports="env")  # noqa: F821
