#!/usr/bin/env bash
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
VER="$(python3 -c "import json; print(json.load(open('$SCRIPT_DIR/package.json'))['version'])" 2>/dev/null || echo "0.18.14")"
EXT_NAME="17robots.dcf-$VER"

installed=0
for base in \
  "$HOME/.vscode/extensions" \
  "$HOME/.vscode-insiders/extensions" \
  "$HOME/.cursor/extensions" \
  "$HOME/.windsurf/extensions"; do
  if [ -d "$(dirname "$base")" ]; then
    mkdir -p "$base"
    rm -rf "$base/$EXT_NAME"
    cp -R "$SCRIPT_DIR" "$base/$EXT_NAME"
    rm -f "$base/$EXT_NAME/install.sh"
    echo "Installed DCF VS Code extension -> $base/$EXT_NAME"
    installed=$((installed + 1))
  fi
done

if [ "$installed" -eq 0 ]; then
  mkdir -p "$HOME/.vscode/extensions"
  rm -rf "$HOME/.vscode/extensions/$EXT_NAME"
  cp -R "$SCRIPT_DIR" "$HOME/.vscode/extensions/$EXT_NAME"
  rm -f "$HOME/.vscode/extensions/$EXT_NAME/install.sh"
  echo "Installed DCF VS Code extension -> $HOME/.vscode/extensions/$EXT_NAME"
fi
echo "Reload your editor window to activate DCF syntax highlighting & dcf lsp."
