#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# WOODSHED in the browser without Emscripten: web/emu/felucca_web.c for wasm32 with plain clang + wasm-ld (LLVM 15 or
# later), the little libc in web/emu/wasm (the page's module imports nothing: checked below). Same page as
# web/emu/build.sh, titled for WOODSHED.
#   web/emu/build_clang.sh   ->  build/emu/{index.html, worklet.js, felucca.wasm, fonts/}
# Run after one ./build.sh (or the generator step: build/gen).
set -e
cd "$(dirname "$0")/../.."
[ -f build/gen/felucca_tables.h ] || { echo "emu: build/gen is missing (./build.sh, or tools/build.py's generate)"; exit 1; }
CLANG=${CLANG:-clang}
VERSION=$(sed -n 's/^#define FELUCCA_VERSION "\([^"]*\)".*/\1/p' firmware/src/felucca.c | head -n 1)
mkdir -p build/emu/fonts
$CLANG --target=wasm32 -nostdlib -O2 -ffp-contract=off -std=gnu99 -w -isystem web/emu/wasm/include \
    "-DFELUCCA_VERSION=\"$VERSION\"" -Ibuild/gen -Ifirmware/src -Ifirmware/hal -Ifirmware/bsp/chip -Ifirmware/bsp/boards/fm1 \
    -Wl,--no-entry -Wl,--export-dynamic -Wl,--gc-sections -Wl,--allow-undefined \
    -Wl,-z,stack-size=1048576 -Wl,--initial-memory=33554432 \
    -o build/emu/felucca.wasm web/emu/felucca_web.c web/emu/wasm/wasm_libc.c
node -e 'const m = new WebAssembly.Module(require("fs").readFileSync("build/emu/felucca.wasm"));
         const i = WebAssembly.Module.imports(m);
         if (i.length) { console.error("emu: the module imports", i.map((x) => x.name).join(" ")); process.exit(1); }'
sed -e "s/@VERSION@/$VERSION/g" -e "s/@PREVIEW@/ + WOODSHED/g" \
    -e 's#<title>Felucca</title>#<title>WOODSHED for the FM-1</title>#' \
    -e 's#"felucca-emu-flash"#"woodshed-emu-flash"#' \
    -e 's#<nav><a href="../installer/">Install</a><a href="../editor/">Editor</a>#<nav>#' \
    -e 's#<p>A demo of the Felucca firmware for the FM-1, running in your browser. No FM-1 needed.</p>#<p>WOODSHED, a guitar practice mode on Felucca for the FM-1, running in your browser: drums, backing chords, a trainer and a drone. Pages: FX DRUMS, SCL BACKING, ENV TRAINER, LFO DRONE. KNOB 1-4 and PRESETS set the page, SELECT the BPM, PLAY starts, REC taps the tempo. Hold HOME for the Felucca synth; GLO + HOME brings WOODSHED back.</p>#' \
    web/emu/index.html > build/emu/index.html
cp web/emu/worklet.js build/emu/
cp web/emu/fonts/DotGothic16-subset.woff web/emu/fonts/OFL.txt build/emu/fonts/
echo "emu: build/emu ($(wc -c < build/emu/felucca.wasm | tr -d ' ') B wasm, $VERSION, clang)"
