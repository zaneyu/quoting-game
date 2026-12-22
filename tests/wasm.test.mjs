// The browser build must give the same answers as the native study.
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import test from "node:test";

const root = new URL("..", import.meta.url);
const { instance } = await WebAssembly.instantiate(readFileSync(new URL("web/game.wasm", root)), {
  env: { emscripten_notify_memory_growth() {} },
  wasi_snapshot_preview1: { proc_exit() {}, fd_write: () => 0, fd_close: () => 0, fd_seek: () => 0 },
});
const x = instance.exports;
x._initialize?.();
const study = JSON.parse(readFileSync(new URL("results/study.json", root)));

const quotes = [];
for (let b = 3; b <= 18; b++) for (let a = b + 1; a <= 18; a++) quotes.push([b, a]);

function solve(trades, left) {
  new Int32Array(x.memory.buffer, x.history(), 24).set(trades.flat());
  const p = x.solve(trades.length, left);
  const o = new Float64Array(x.memory.buffer, p, 136);
  return { values: [...o.slice(0, 120)], belief: [...o.slice(120)] };
}
const near = (a, b, e = 1e-6) => assert.ok(Math.abs(a - b) < e, `${a} vs ${b}`);

test("best values match the study for 1 to 5 rounds", () => {
  for (const r of study.rounds) near(Math.max(...solve([], r.rounds).values), r.value);
});

test("the belief is a distribution and buys push it up", () => {
  const mean = (b) => b.reduce((s, p, i) => s + p * (i + 3), 0);
  const before = solve([], 1).belief, after = solve([[8, 13, 0]], 1).belief;
  near(before.reduce((s, p) => s + p, 0), 1, 1e-12);
  near(after.reduce((s, p) => s + p, 0), 1, 1e-12);
  near(mean(before), 10.5, 1e-12);
  assert.ok(mean(after) > 11);
});

test("a round is worth its own profit plus the value of what follows", () => {
  const i = quotes.findIndex(([b, a]) => b === 7 && a === 12);
  const { belief } = solve([], 1);
  const now = solve([], 1).values[i];
  let later = 0;
  for (const o of [0, 1, 2]) {
    // P(outcome) from the rules: a third of traders know V, the rest roll their own.
    const act = (u) => (u > 12 ? 0 : u < 7 ? 1 : 2);
    const noise = belief.reduce((s, p, u) => s + (act(u + 3) === o ? p : 0), 0);
    const p = belief.reduce((s, q, v) => s + q * ((act(v + 3) === o ? 1 / 3 : 0) + (2 / 3) * noise), 0);
    later += p * Math.max(...solve([[7, 12, o]], 3).values);
  }
  near(solve([], 4).values[i], now + later, 1e-9);
});

test("a mid-game solve is fast enough to run on a tap", () => {
  const t = performance.now();
  solve([[8, 13, 0]], 4);
  assert.ok(performance.now() - t < 1000);
});
