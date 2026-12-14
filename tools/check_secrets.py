#!/usr/bin/env python3
"""Repository-local pre-commit secret scan (no third-party tools).

Only rule names and locations are printed; values are never shown.
Staged content is read from the Git index, so the scan checks exactly what
the commit would contain.
"""
import re
import subprocess
import sys

RULES = [
    ("private-key", re.compile(r"-----BEGIN [A-Z ]*PRIVATE KEY-----")),
    ("github-token", re.compile(r"\b(gh[pousr]_[A-Za-z0-9]{30,}|github_pat_[A-Za-z0-9_]{20,})")),
    ("aws-access-key", re.compile(r"\bAKIA[0-9A-Z]{16}\b")),
    ("assigned-secret", re.compile(
        r"(?i)\b(password|passwd|passwort|psk|api[_-]?key|secret|token)\b\s*[:=]\s*"
        r"['\"]([^'\"\s]{6,})['\"]")),
    ("ota-auth-flag", re.compile(r"--auth=(?!\$)[^\s\"']{4,}")),
]
ALLOW = ("CHANGE_ME", "REPLACE_ME", "your-password", "example", "placeholder", "redacted")


def staged_files():
    out = subprocess.check_output(
        ["git", "diff", "--cached", "--name-only", "--diff-filter=ACMR", "-z"],
        text=True, encoding="utf-8")
    return [name for name in out.split("\0") if name]


def index_text(name):
    try:
        return subprocess.check_output(["git", "show", ":" + name],
                                       text=True, encoding="utf-8", errors="replace")
    except subprocess.CalledProcessError:
        return ""


def main():
    problems = 0
    for name in staged_files():
        if name.endswith("check_secrets.py"):
            continue
        if name.endswith("secrets.h"):
            print("secret check: refusing to commit %s" % name)
            problems += 1
            continue
        for number, line in enumerate(index_text(name).splitlines(), 1):
            for rule, pattern in RULES:
                match = pattern.search(line)
                if not match:
                    continue
                if any(token in match.group(0) for token in ALLOW):
                    continue
                print("secret check: %s:%d: %s" % (name, number, rule))
                problems += 1
    if problems:
        print("secret check failed: %d finding(s). Values are hidden." % problems)
        return 1
    print("secret check passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
