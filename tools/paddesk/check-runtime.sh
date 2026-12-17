#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# PadDesk-only checks. Run after installing the CLI, Git, Python and Node.
set -eu
umask 077
export PATH="$HOME/.local/bin:$PATH"
test -d "$HOME/Developer"
work=$(mktemp -d "$HOME/Developer/Runtime check.XXXXXXXX")
private=$(mktemp -d "$HOME/.pad-runtime.XXXXXXXX")
trap 'cd "$HOME"; rm -rf "$work" "$private"' EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

cd "$work"
export CODEX_HOME="$private"
export GIT_CONFIG_NOSYSTEM=1 GIT_CONFIG_GLOBAL=/dev/null
export npm_config_userconfig=/dev/null npm_config_cache="$private/npm"
export npm_config_update_notifier=false npm_config_offline=true
cat > "$CODEX_HOME/config.toml" <<'CONFIG'
default_permissions = ":workspace"
[features]
daemon_auto_start = false
[analytics]
enabled = false
[permissions.online]
extends = ":workspace"
[permissions.online.network]
enabled = true
CONFIG

git init -q
python3 -m venv .venv
.venv/bin/python -m pip --version
printf '%s\n' 'import unittest' 'class T(unittest.TestCase):' '    def test_sum(self): self.assertEqual(2+3,5)' >test_sum.py
.venv/bin/python -m unittest
node -e 'process.title="demo"; require("node:assert/strict").equal(process.title,"demo")' demo
printf '%s\n' '{"name":"pad-check","private":true,"scripts":{"test":"node --test"}}' >package.json
printf '%s\n' 'require("node:test")("sum", () => require("node:assert/strict").equal(2+3,5))' >sum.test.js
npm test </dev/null

# Only create sockets. Never contact a remote endpoint or use a credential.
printf 'fixture\n' > "$private/sentinel"
cat >probe.py <<'PY'
import socket
import subprocess
import sys

restricted = sys.argv[1] == "restricted"
for family, kind in [(socket.AF_INET, socket.SOCK_STREAM),
                     (socket.AF_INET, socket.SOCK_DGRAM),
                     (socket.AF_INET6, socket.SOCK_STREAM),
                     (socket.AF_UNIX, socket.SOCK_STREAM)]:
    try:
        socket.socket(family, kind).close()
    except PermissionError:
        if not restricted:
            raise
    else:
        if restricted:
            sys.exit(f"Unexpected socket access {family} {kind}")
try:
    with open(sys.argv[2]) as data:
        if data.read() != "fixture\n" or restricted:
            sys.exit("Unexpected file content or access")
except PermissionError:
    if not restricted:
        raise
subprocess.run(["git", "status", "--short", "--untracked-files=no"], check=True)
PY
python3 probe.py control "$private/sentinel"
for profile in :read-only :workspace; do
    codex sandbox -P "$profile" -- /bin/zsh -lc '
        set -eu
        for program in git python3 node; do
            test "$(command -v "$program")" = "$HOME/.local/bin/$program"
        done
        python3 probe.py restricted "$1"
        node -e "require(\"node:fs\").readFileSync(\"sum.test.js\")"
    ' sh "$private/sentinel"
    printf 'PASS %s command tools and socket restrictions\n' "$profile"
done
rc=0
codex sandbox -P online -- /usr/bin/touch should-not-run || rc=$?
test "$rc" -eq 126
test ! -e should-not-run
printf 'PASS unsupported network policy refused\n'
