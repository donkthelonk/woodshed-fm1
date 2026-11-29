// SPDX-License-Identifier: GPL-3.0-only
// The WOODSHED browser build (build/emu/felucca.wasm) in Node, as the page's worklet drives it: it boots into WOODSHED,
// PLAY counts in and plays (audio, PLAY's green LED, the screen redrawn), the pages answer their buttons.
//   node web/emu/woodshed_emu_test.mjs build/emu/felucca.wasm
import fs from "fs";
const bytes = fs.readFileSync(process.argv[2] || "build/emu/felucca.wasm");
const B = { FX: 0, SCL: 1, ENV: 2, LFO: 3, EDIT: 4, GLO: 5, HOME: 6, SAVE: 7, ARP: 8, SEQ: 9, PLAY: 10, REC: 11 };
let fails = 0;
const check = (what, ok) => { console.log(`woodshed emu: ${what.padEnd(60)} ${ok ? "ok" : "FAIL"}`); if (!ok) fails++; };
const { instance } = await WebAssembly.instantiate(bytes, {});
const ex = instance.exports, mem = ex.memory;
ex._initialize(); ex.web_nor_erase(); ex.web_boot();
let peak = 0;
const render = (ms) => {
  const n = Math.round(ms * 44.1);
  for (let k = 0; k < n; k += 128) {
    const m = Math.min(128, n - k);
    ex.web_render(m);
    const l = new Float32Array(mem.buffer, ex.web_out_l(), m);
    for (let i = 0; i < m; i++) peak = Math.max(peak, Math.abs(l[i]));
  }
};
const press = (b) => { ex.web_buttons(1 << b); render(40); ex.web_buttons(0); render(40); };
render(1000);
const fb = () => new Uint16Array(mem.buffer, ex.web_screen(), 240 * 240).slice();
const a = fb(), d0 = ex.web_screen_draws();
check("boots, draws the screen", d0 > 0 && a.some((v) => v !== a[0]));
check("the DRUMS page's button lit", (ex.web_lit_buttons() >> B.FX) & 1);
peak = 0; render(500);
check("silent at rest", peak < 0.002);
press(B.PLAY); render(3000);
check("PLAY: playing (PLAY's green), sound", ex.web_playing() && peak > 0.05);
press(B.SCL); render(200);
check("SCL: the BACKING page", (ex.web_lit_buttons() >> B.SCL) & 1);
check("the screen moves while playing", ex.web_screen_draws() > d0 + 5);
const t0 = performance.now(); render(1000);
console.log(`woodshed emu: 1 s of WOODSHED playing in ${(performance.now() - t0).toFixed(1)} ms`);
press(B.PLAY); render(300);
check("PLAY again stops", !ex.web_playing());
console.log(fails ? "woodshed emu: FAILED" : "woodshed emu: all ok");
process.exit(fails ? 1 : 0);
