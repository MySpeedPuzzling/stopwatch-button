"""PlatformIO pre-build script: inject the firmware version and git hash.

The two macros are passed as compiler flags to *one* file only (BuildInfo.cpp). Passing them globally
would recompile the whole Arduino framework after every commit.
"""

import subprocess

Import("env")  # noqa: F821  (provided by PlatformIO)


def git_hash():
    try:
        commit = subprocess.check_output(
            ["git", "rev-parse", "--short=7", "HEAD"], text=True, stderr=subprocess.DEVNULL
        ).strip()
        dirty = subprocess.check_output(
            ["git", "status", "--porcelain", "--untracked-files=no"], text=True, stderr=subprocess.DEVNULL
        ).strip()
        return commit + ("+" if dirty else "")
    except (OSError, subprocess.CalledProcessError):
        return "unknown"


VERSION = env.GetProjectOption("custom_firmware_version")  # noqa: F821
GIT_HASH = git_hash()
print(f"Firmware version {VERSION} ({GIT_HASH})")


def add_build_info(env, node):
    return env.Object(
        node,
        CPPDEFINES=list(env["CPPDEFINES"])
        + [
            ("MSP_VERSION", env.StringifyMacro(VERSION)),
            ("MSP_GIT_HASH", env.StringifyMacro(GIT_HASH)),
        ],
    )


env.AddBuildMiddleware(add_build_info, "*BuildInfo.cpp")  # noqa: F821
