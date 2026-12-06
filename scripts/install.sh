#!/usr/bin/env bash
set -euo pipefail

REPO="17robots/dcf"
BIN_DIR="${DCF_INSTALL_DIR:-$HOME/.local/bin}"
VERSION="${DCF_VERSION:-latest}"

OS="$(uname -s)"
ARCH="$(uname -m)"
case "$OS-$ARCH" in
  Linux-x86_64)   LABEL="linux-x86_64" ;;
  Linux-aarch64)  LABEL="linux-aarch64" ;;
  Darwin-arm64)   LABEL="macos-aarch64" ;;
  *) echo "Unsupported platform: $OS-$ARCH" >&2; exit 1 ;;
esac

if [ "$VERSION" = "latest" ]; then
  TAG="$(curl -fsSL "https://api.github.com/repos/$REPO/releases/latest" | sed -n 's/.*"tag_name": *"\([^"]*\)".*/\1/p' | head -n1)"
else
  TAG="v${VERSION#v}"
fi
VER="${TAG#v}"
URL="https://github.com/$REPO/releases/download/$TAG/dcf-$VER-$LABEL.tar.gz"

TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
echo "Downloading dcf $TAG ($LABEL)..."
curl -fsSL "$URL" -o "$TMP/dcf.tar.gz"
tar -xzf "$TMP/dcf.tar.gz" -C "$TMP"
mkdir -p "$BIN_DIR"
install -m 755 "$TMP/dcf-$VER-$LABEL/bin/dcf" "$BIN_DIR/dcf"
echo "Installed dcf $TAG -> $BIN_DIR/dcf"
"$BIN_DIR/dcf" version
