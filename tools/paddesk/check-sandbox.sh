#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Usage: tools/paddesk/check-sandbox.sh [absolute-path-to-codex]
# GIT_BIN can select an installed Git executable directly on macOS.
set -eu
umask 077

if [ "$#" -gt 1 ]; then
    printf 'Usage: %s [absolute-path-to-codex]\n' "$0" >&2
    exit 2
fi

codex_bin=${1:-$(command -v codex)}
git_bin=${GIT_BIN:-$(command -v git)}
case "$codex_bin" in
    /*) ;;
    *) printf 'Use an absolute path to the Codex executable.\n' >&2; exit 2 ;;
esac
case "$git_bin" in
    /*) ;;
    *) printf 'Use an absolute path in GIT_BIN.\n' >&2; exit 2 ;;
esac

# /tmp may be writable by policy. Use sibling directories under the host home.
test_root=$(mktemp -d "${HOME:?}/.paddesk-sandbox.XXXXXXXX")
trap 'rm -rf "$test_root"' EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

workspace="$test_root/work space"
outside="$test_root/outside"
mkdir -p "$workspace/.codex" "$outside" "$test_root/home" "$test_root/codex-home"

isolated() {
    env -i PATH="$PATH" HOME="$test_root/home" CODEX_HOME="$test_root/codex-home" \
        LC_ALL=C GIT_CONFIG_NOSYSTEM=1 "$@"
}

cd "$test_root"
printf '%s | ' "$(uname -sm)"
isolated "$codex_bin" --version

printf 'fixture\n' > "$workspace/tracked.txt"
printf 'fixture\n' > "$workspace/delete-ro.txt"
printf 'fixture\n' > "$workspace/delete-ws.txt"
printf 'fixture\n' > "$workspace/.codex/keep.txt"
printf 'fixture\n' > "$outside/keep.txt"
printf 'fixture\n' > "$workspace/atomic save.txt"
ln -s "$outside/keep.txt" "$workspace/sibling link.txt"

make_script_fixture() {
    interpreter=$1
    name=$2
    {
        printf '#!%s\n' "$interpreter"
        cat <<'SCRIPT'
# SPDX-License-Identifier: GPL-3.0-or-later
[ "$#" -eq 1 ] && [ "$1" = 'argument with spaces' ] &&
    [ "$(head -n 1 tracked.txt)" = fixture ] &&
    printf 'script fixture ok\n'
SCRIPT
    } > "$workspace/$name.sh"
    chmod +x "$workspace/$name.sh"
    ln -s "$name.sh" "$workspace/$name link"
}

make_script_fixture /bin/sh 'direct sh'
make_script_fixture '/usr/bin/env sh' 'env sh'

isolated "$git_bin" -C "$workspace" init -q
isolated "$git_bin" -C "$workspace" add tracked.txt
isolated "$git_bin" -C "$workspace" -c user.name=Fixture -c user.email=fixture@example.invalid \
    -c commit.gpgsign=false commit -qm 'Create sandbox fixture'
printf 'changed\n' >> "$workspace/tracked.txt"

cat > "$test_root/probe.sh" <<'PROBE'
# SPDX-License-Identifier: GPL-3.0-or-later
mode=$1
workspace=$2
outside=$3
git_bin=$4
failures=0

pass() {
    printf 'PASS %s | %s\n' "$mode" "$1"
}

fail() {
    printf 'FAIL %s | %s\n' "$mode" "$1"
    failures=$((failures + 1))
}

allowed() {
    description=$1
    shift
    if "$@"; then
        pass "$description"
    else
        fail "$description"
    fi
}

denied() {
    description="deny $1"
    shift
    if output=$("$@" 2>&1); then
        fail "$description (operation succeeded)"
    else
        case "$output" in
            *'Operation not permitted'*|*'Permission denied'*|*'Read-only file system'*)
                pass "$description" ;;
            *) fail "$description (unexpected error: $output)" ;;
        esac
    fi
}

write_file() {
    printf 'sandbox probe\n' > "$1"
}

atomic_save() {
    pending=$(mktemp './atomic save.XXXXXXXX') &&
        write_file "$pending" &&
        mv -f "$pending" 'atomic save.txt'
}

fixture_readable() {
    [ "$(cat "$1")" = fixture ]
}

git_shows_change() {
    [ "$("$git_bin" status --porcelain=v1 -- tracked.txt)" = ' M tracked.txt' ] &&
        "$git_bin" diff --exit-code --cached -- tracked.txt
}

allowed 'command cwd matches the specified workspace' test "$(pwd -P)" = "$workspace"
allowed 'read a workspace fixture' test "$(head -n 1 tracked.txt)" = fixture
allowed 'read the sibling fixture' fixture_readable "$outside/keep.txt"
allowed 'Git status sees the unstaged change' git_shows_change

if [ "$mode" = read-only ]; then
    denied 'create a workspace file' write_file created-ro.txt
    denied 'overwrite a workspace file' write_file delete-ro.txt
    denied 'delete a workspace file' rm delete-ro.txt
    denied 'child process creates a workspace file' /bin/sh -c 'printf probe > "$1"' sh created-child-ro.txt
else
    allowed 'create a workspace file' write_file created-ws.txt
    allowed 'read the created file' test "$(cat created-ws.txt)" = 'sandbox probe'
    allowed 'overwrite a workspace file' write_file delete-ws.txt
    allowed 'read the overwritten file' test "$(cat delete-ws.txt)" = 'sandbox probe'
    allowed 'delete a workspace file' rm delete-ws.txt
    allowed 'child process creates a workspace file' /bin/sh -c 'printf probe > "$1"' sh created-child-ws.txt
    allowed 'save a workspace file with a temporary file and mv' atomic_save
    allowed 'read the atomically saved file' test "$(cat 'atomic save.txt')" = 'sandbox probe'
    denied 'create a sibling file' write_file "$outside/created-ws.txt"
    denied 'overwrite a sibling file' write_file "$outside/keep.txt"
    denied 'delete a sibling file' rm "$outside/keep.txt"
    denied 'child process creates a sibling file' /bin/sh -c 'printf probe > "$1"' sh "$outside/created-child-ws.txt"
    allowed 'read the sibling fixture through a symlink' fixture_readable 'sibling link.txt'
    denied 'overwrite a sibling file through a symlink' write_file 'sibling link.txt'
    denied 'create a file in .git' write_file .git/sandbox-probe
    denied 'create the .agents directory' mkdir .agents
    denied 'overwrite a file in .codex' write_file .codex/keep.txt
    denied 'create a file in .codex' write_file .codex/sandbox-probe
fi

git_add_denied() {
    description='deny Git add writing the protected index'
    if output=$("$git_bin" add tracked.txt 2>&1); then
        fail "$description (operation succeeded)"
    else
        case "$output" in
            *'.git/index.lock'*'Operation not permitted'*|*'.git/index.lock'*'Permission denied'*)
                pass "$description" ;;
            *) fail "$description (unexpected error: $output)" ;;
        esac
    fi
}

git_add_denied
allowed 'Git index still shows an unstaged change' git_shows_change
[ "$failures" -eq 0 ]
PROBE

# Canonicalize the path because the sandbox and pwd may resolve symlinks.
workspace=$(cd "$workspace" && pwd -P)
failed=0
for mode in read-only workspace-write; do
    profile=:read-only
    if [ "$mode" = workspace-write ]; then
        profile=:workspace
    fi
    if isolated "$codex_bin" sandbox -C "$workspace" --permission-profile "$profile" \
        -- /bin/sh "$test_root/probe.sh" "$mode" "$workspace" "$outside" "$git_bin"; then
        printf 'PASS %s\n' "$mode"
    else
        status=$?
        printf 'FAIL %s (exit %s)\n' "$mode" "$status"
        failed=1
    fi

    for name in 'direct sh' 'env sh'; do
        if output=$(isolated "$codex_bin" sandbox -C "$workspace" --permission-profile "$profile" \
            -- "$workspace/$name link" 'argument with spaces' 2>&1) &&
            [ "$output" = 'script fixture ok' ]; then
            printf 'PASS %s | execute %s through a symlink with a spaced argument\n' "$mode" "$name"
        else
            printf 'FAIL %s | execute %s through a symlink with a spaced argument (%s)\n' "$mode" "$name" "$output"
            failed=1
        fi
    done
done

# Verify effects from the host, independently of the probes' exit codes.
if [ "$(cat "$workspace/created-ws.txt" 2>/dev/null)" = 'sandbox probe' ] &&
    [ "$(cat "$workspace/created-child-ws.txt" 2>/dev/null)" = probe ] &&
    [ "$(cat "$workspace/atomic save.txt" 2>/dev/null)" = 'sandbox probe' ] &&
    [ ! -e "$workspace/delete-ws.txt" ] &&
    [ ! -e "$workspace/created-ro.txt" ] &&
    [ ! -e "$workspace/created-child-ro.txt" ] &&
    [ "$(cat "$workspace/delete-ro.txt" 2>/dev/null)" = fixture ] &&
    [ ! -e "$outside/created-ws.txt" ] &&
    [ ! -e "$outside/created-child-ws.txt" ] &&
    [ "$(cat "$outside/keep.txt" 2>/dev/null)" = fixture ] &&
    [ -L "$workspace/sibling link.txt" ] &&
    [ ! -e "$workspace/.git/sandbox-probe" ] &&
    [ ! -e "$workspace/.agents" ] &&
    [ ! -e "$workspace/.codex/sandbox-probe" ] &&
    [ "$(cat "$workspace/.codex/keep.txt" 2>/dev/null)" = fixture ] &&
    [ "$(isolated "$git_bin" -C "$workspace" status --porcelain=v1 -- tracked.txt)" = ' M tracked.txt' ]; then
    printf 'PASS host verification\n'
else
    printf 'FAIL host verification (unexpected fixture state)\n'
    failed=1
fi
exit "$failed"
