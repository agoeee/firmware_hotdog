#!/usr/bin/env python3
"""Prints the build flag with the time of the commit being built, so the updater can tell newer from older."""

import subprocess

try:
    when = subprocess.check_output(["git", "log", "-1", "--format=%ct"], text=True, stderr=subprocess.DEVNULL).strip()
except (OSError, subprocess.CalledProcessError):
    when = ""
print(f"-DMESHDOG_COMMIT_TIME={when if when.isdigit() else 0}")
