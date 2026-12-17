#!/bin/zsh
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
export PATH="$HOME/.local/bin:$PATH"
mkdir -p "$HOME/Developer/Workspace"
cd "$HOME/Developer/Workspace"
exec "$HOME/.local/bin/codex" --no-daemon -a on-request -s workspace-write
