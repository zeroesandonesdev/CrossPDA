#!/usr/bin/env bash
# Starts the CrossPDA Hub window (hub-sync test window) from a checkout.
# Store folder: $CROSSPDA_HUB_DIR if set, otherwise the per-user default
# (Linux/WSL: ${XDG_DATA_HOME:-~/.local/share}/crosspda).
# Needs JDK 17: JAVA_HOME, or the copy in ~/.local/jdk.
set -euo pipefail
cd "$(dirname "$0")"
if [ -z "${JAVA_HOME:-}" ]; then
  for j in "$HOME"/.local/jdk/jdk-17*; do [ -x "$j/bin/java" ] && JAVA_HOME="$j"; done
fi
if [ -z "${JAVA_HOME:-}" ]; then
  echo "JDK 17 not found: set JAVA_HOME" >&2
  exit 1
fi
export JAVA_HOME PATH="$JAVA_HOME/bin:$PATH"
echo "Store folder: ${CROSSPDA_HUB_DIR:-${XDG_DATA_HOME:-$HOME/.local/share}/crosspda}"
exec ./gradlew --no-daemon -q :desktop:run
