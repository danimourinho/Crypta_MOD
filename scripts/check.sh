#!/bin/sh
# Runs the MOD plugin playbook's gate on this plugin and leaves the recipe in dist/crypta.mk.
#
#   scripts/check.sh <playbook checkout>
#
# The playbook's test host can't load files into a plugin, so ours takes its place.
set -e
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
TOOLS="$(mktemp -d)"
trap 'rm -rf "$TOOLS"' EXIT
cp -r "$1/tools/." "$TOOLS/"
cp "$ROOT/tests/lv2host.c" "$TOOLS/"
cd "$ROOT"
bash "$TOOLS/check.sh" --src plugins/crypta --bundle bundle/crypta.lv2 --test tests/test_crypta.py
