// The browser build must give the same answers as the native study, for every prompt.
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
const { prompts } = study;

const quotesFor = ({ low, count }) => {
  const out = [], high = low + count.length - 1;
  for (let b = low; b <= high; b++) for (let a = b + 1; a <= high; a++) out.push([b, a]);
  return out;
};
function solve(which, trades, left) {
  new Int32Array(x.memory.buffer, x.history(), 24).set(trades.flat());
  const p = x.solve(which, trades.length, left);
  const n = prompts[which].count.length, q = (n * (n - 1)) / 2;
  const o = new Float64Array(x.memory.buffer, p, q + n);
  return { values: [...o.slice(0, q)], belief: [...o.slice(q)] };
}
const near = (a, b, e = 1e-6) => assert.ok(Math.abs(a - b) < e, `${a} vs ${b}`);
const act = (u, [b, a]) => (u > a ? 0 : u < b ? 1 : 2);

test("best values match the study for 1 to 5 rounds of three dice", () => {
  for (const r of study.rounds) near(Math.max(...solve(0, [], r.rounds).values), r.value);
});

prompts.forEach((p, which) => {
  test(`${p.id}: before any trade the belief is the prior, and a buy pushes it up`, () => {
    const total = p.count.reduce((s, c) => s + c, 0);
    const mean = (b) => b.reduce((s, q, i) => s + q * (p.low + i), 0);
    const before = solve(which, [], 1).belief, after = solve(which, [[p.bid, p.ask, 0]], 1).belief;
    before.forEach((q, i) => near(q, p.count[i] / total, 1e-12));
    near(after.reduce((s, q) => s + q, 0), 1, 1e-12);
    assert.ok(mean(after) > mean(before));
  });

  test(`${p.id}: the native opening value is this round's profit plus the value of what follows`, () => {
    const quote = [p.bid, p.ask], i = quotesFor(p).findIndex(([b, a]) => b === p.bid && a === p.ask);
    const { belief, values } = solve(which, [], 1);
    const share = p.informed[0] / p.informed[1];
    let total = values[i];
    for (const o of [0, 1, 2]) {
      const same = belief.reduce((s, q, u) => s + (act(u + p.low, quote) === o ? q : 0), 0);
      const chance = belief.reduce((s, q, v) => s + q * ((act(v + p.low, quote) === o ? share : 0) + (1 - share) * same), 0);
      total += chance * Math.max(...solve(which, [[...quote, o]], p.rounds - 1).values);
    }
    near(total, p.value);
    near(p.opening[i], p.value);
  });

  test(`${p.id}: a solve after one trade is fast enough to run on a tap`, () => {
    const t = performance.now();
    solve(which, [[p.bid, p.ask, 0]], p.rounds - 1);
    assert.ok(performance.now() - t < 1000);
  });
});
