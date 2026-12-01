#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# WOODSHED's GitHub Pages site, from a built package (./build.sh):
#   /                     -> the installer
#   /webapp/installer/    Felucca's web installer, installing WOODSHED (Chrome / Edge, Web MIDI)
#   /webapp/editor/       Felucca's editor
#   /firmware/            the package, its licences
#   /try/                 WOODSHED in the browser (web/emu/build_clang.sh)
#   tools/make_woodshed_site.sh PACKAGE.fwsc VERSION OUT_DIR
set -e
cd "$(dirname "$0")/.."
PKG=$1 VER=$2 OUT=$3
[ -f "$PKG" ] && [ -n "$VER" ] && [ -n "$OUT" ] || { echo "usage: $0 PACKAGE.fwsc VERSION OUT_DIR"; exit 2; }
python3 web/make_site.py "$PKG" "$VER" "$OUT"
python3 - "$OUT" "$VER" <<'PY'
import sys, re
from pathlib import Path
out, ver = Path(sys.argv[1]), sys.argv[2]
p = out / "webapp/installer/index.html"
h = p.read_text(encoding="utf-8")
h = h.replace("<title>Felucca</title>", "<title>WOODSHED installer</title>", 1)
h = h.replace("<h1>Felucca</h1>", "<h1>WOODSHED</h1>\n  <p>A guitar practice mode for the FM-1, built on "
              "<a href=\"https://github.com/hugelton/Felucca\">Felucca</a>. "
              "<a href=\"../../try/\">Try it in your browser first</a> · "
              "<a href=\"https://github.com/donkthelonk/woodshed-fm1\">Source and manual</a></p>", 1)
h = re.sub(r'beta: "Felucca 1\.0 is a field-testing release;[^"]*"',
           'beta: "WOODSHED is a beta, unofficial modification of Felucca. Report problems at '
           'github.com/donkthelonk/woodshed-fm1, not to the Felucca project. Use it at your own risk."', h, count=1)
h = re.sub(r'beta: "Felucca 1\.0 は実地テスト版です。[^"]*"',
           'beta: "WOODSHED は Felucca の非公式改造版（ベータ）です。不具合は github.com/donkthelonk/woodshed-fm1 へ'
           '（Felucca には報告しないでください）。自己責任でお使いください。"', h, count=1)
h = h.replace("say(`Felucca ${meta.version}`);", "say(`WOODSHED ${meta.version} (Felucca 1.8.4)`);", 1)
p.write_text(h, encoding="utf-8")
(out / "index.html").write_text(
    '<!doctype html><meta charset="utf-8"><title>WOODSHED</title>'
    '<meta http-equiv="refresh" content="0; url=webapp/installer/">'
    '<a href="webapp/installer/">WOODSHED installer</a>\n', encoding="utf-8")
PY
web/emu/build_clang.sh
mkdir -p "$OUT/try"
cp -r build/emu/. "$OUT/try/"
touch "$OUT/.nojekyll"
echo "site: $OUT (installer, editor, firmware, try)"
