import assert from "node:assert/strict";
import test from "node:test";
import {reaction} from "./model.mjs";

test("first-order kinetics agree with half-life and conserve concentration", () => {
  const initial = 1.5;
  const rate = Math.log(2);
  for (const [seconds, expected] of [[0, 1.5], [1, .75], [2, .375]]) {
    const result = reaction(initial, rate, seconds);
    assert.ok(Math.abs(result.reactant - expected) < 1e-12);
    assert.ok(Math.abs(result.product + result.reactant - initial) < 1e-12);
    assert.ok(Math.abs(result.halfLife - 1) < 1e-12);
  }
});
