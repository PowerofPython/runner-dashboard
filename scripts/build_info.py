"""PlatformIO pre-build script: stamps the firmware with its version and update source.

FIRMWARE_VERSION
  CI release builds pass RELEASE_VERSION (from the release tag). Local builds use the
  newest git tag plus "-dev", or 0.0.0-dev before the first release.
OTA_REPO ("owner/name" on GitHub)
  Taken from OTA_REPO, then GITHUB_REPOSITORY (set in Actions), then the git remote.
  Without one, over-the-air updates are compiled out.
"""

import os
import re
import subprocess

Import("env")  # noqa: F821  (provided by PlatformIO)


def git(*args):
    try:
        return subprocess.check_output(
            ["git", *args], cwd=env["PROJECT_DIR"], stderr=subprocess.DEVNULL, text=True
        ).strip()
    except Exception:
        return ""


def firmware_version():
    release = os.environ.get("RELEASE_VERSION", "").lstrip("v")
    if release:
        return release
    tag = git("describe", "--tags", "--abbrev=0").lstrip("v")
    return f"{tag or '0.0.0'}-dev"


def ota_repo():
    for var in ("OTA_REPO", "GITHUB_REPOSITORY"):
        if os.environ.get(var):
            return os.environ[var]
    m = re.search(r"github\.com[:/]([^/]+/[^/]+?)(?:\.git)?$", git("remote", "get-url", "origin"))
    return m.group(1) if m else ""


version = firmware_version()
defines = [("FIRMWARE_VERSION", env.StringifyMacro(version))]
repo = ota_repo()
if repo:
    defines.append(("OTA_REPO", env.StringifyMacro(repo)))
env.Append(CPPDEFINES=defines)
print(f"Firmware {version}, updates from {repo or '(none: OTA disabled)'}")
