#!/usr/bin/env bash
# Zero-dependency VSIX packager for the official 17robots.dcf VS Code extension.
# Produces `17robots.dcf-<version>.vsix` installable via `code --install-extension`.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
VER="$(python3 -c "import json; print(json.load(open('$SCRIPT_DIR/package.json'))['version'])")"
OUT="${1:-$SCRIPT_DIR/17robots.dcf-$VER.vsix}"

TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

mkdir -p "$TMP/extension/syntaxes"
cp "$SCRIPT_DIR/package.json" "$SCRIPT_DIR/language-configuration.json" "$SCRIPT_DIR/extension.js" "$TMP/extension/"
cp "$SCRIPT_DIR/syntaxes/dcf.tmLanguage.json" "$TMP/extension/syntaxes/"

cat <<'EOF' > "$TMP/[Content_Types].xml"
<?xml version="1.0" encoding="utf-8"?>
<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">
  <Default Extension=".json" ContentType="application/json"/>
  <Default Extension=".js" ContentType="application/javascript"/>
  <Default Extension=".vsixmanifest" ContentType="text/xml"/>
</Types>
EOF

cat <<EOF > "$TMP/extension.vsixmanifest"
<?xml version="1.0" encoding="utf-8"?>
<PackageManifest Version="2.0.0" xmlns="http://schemas.microsoft.com/developer/vsx-schema/2011">
  <Metadata>
    <Identity Language="en-US" Id="dcf" Version="$VER" Publisher="17robots"/>
    <DisplayName>DCF — Dyn Configuration Format</DisplayName>
    <Description xml:space="preserve">Official syntax highlighting and built-in dcf lsp support for DCF (.dcf and .schema.dcf).</Description>
    <Tags>dcf,17robots,desk,dam,draw,config,schema,lsp</Tags>
    <Categories>Programming Languages,Linters,Formatters</Categories>
    <Properties>
      <Property Id="Microsoft.VisualStudio.Code.Engine" Value="^1.80.0"/>
    </Properties>
  </Metadata>
  <Installation>
    <InstallationTarget Id="Microsoft.VisualStudio.Code"/>
  </Installation>
  <Dependencies/>
  <Assets>
    <Asset Type="Microsoft.VisualStudio.Code.Manifest" Path="extension/package.json" Addressable="true"/>
  </Assets>
</PackageManifest>
EOF

python3 - "$TMP" "$OUT" <<'PY'
import os, sys, zipfile
src, out = sys.argv[1], sys.argv[2]
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as zf:
    for root, _, files in os.walk(src):
        for fn in sorted(files):
            full = os.path.join(root, fn)
            rel = os.path.relpath(full, src)
            zf.write(full, rel)
print(f"Built VSIX -> {out}")
PY
