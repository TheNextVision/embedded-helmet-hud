#!/usr/bin/env python3
"""Enable this repository's local Git hooks (no global Git changes)."""
import subprocess

subprocess.check_call(["git", "config", "--local", "core.hooksPath", ".githooks"])
print("core.hooksPath = .githooks (repository-local)")
