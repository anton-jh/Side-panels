# Applies [strict] flags from platformio.ini to a library's own sources.
# Run for lib/core and lib/hal by scripts/lib_build.py. See docs/build.md.

Import("env")  # noqa: F821 (provided by PlatformIO: this library's build environment)

value = env.GetProjectConfig().get("strict", "flags")  # noqa: F821
flags = value.split() if isinstance(value, str) else [f for v in value for f in v.split()]
env.Append(CCFLAGS=flags)  # noqa: F821
