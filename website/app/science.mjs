const maxCount = 2147483647n;
const abs = n => n < 0n ? -n : n;
const gcd = (a, b) => b === 0n ? abs(a) : gcd(b, a % b);
const normalize = row => {
  const divisor = row.reduce(gcd, 0n);
  return divisor ? row.map(value => value / divisor) : row;
};

export function atomsAndCharge(formula, symbols) {
  let source = formula.trim();
  const counts = new Map();
  if (!source || source.length > 256) throw Error("invalidEquation");
  const ion = source.match(/(?:\^([1-9][0-9]*)?)?([+-])$/);
  if (ion) {
    const charge = BigInt(ion[1] ?? 1) * (ion[2] === "+" ? 1n : -1n);
    if (abs(charge) > maxCount) throw Error("invalidEquation");
    counts.set("charge", charge);
    source = source.slice(0, ion.index);
  }
  const tokens = source.match(/[A-Z][a-z]?|[()]|[1-9][0-9]*/g);
  if (!tokens || tokens.join("") !== source) throw Error("invalidEquation");
  const stack = [new Map()];
  for (let i = 0; i < tokens.length; i++) {
    const token = tokens[i];
    if (token === "(") { stack.push(new Map()); continue; }
    const group = token === ")" && stack.length > 1 ? stack.pop() :
      symbols.includes(token) ? new Map([[token, 1n]]) : null;
    if (!group?.size) throw Error("invalidEquation");
    const scale = /^[1-9]/.test(tokens[i + 1] ?? "") ? BigInt(tokens[++i]) : 1n;
    const row = stack.at(-1);
    for (const [symbol, value] of group) {
      const count = (row.get(symbol) ?? 0n) + value * scale;
      if (count > maxCount) throw Error("invalidEquation");
      row.set(symbol, count);
    }
  }
  if (stack.length !== 1 || !stack[0].size) throw Error("invalidEquation");
  return new Map([...counts, ...stack[0]]);
}

export function balanceEquation(left, right, symbols) {
  const formulas = [...left, ...right];
  const width = formulas.length;
  if (!left.length || !right.length || width > 12) throw Error("invalidEquation");
  const parsed = formulas.map(f => atomsAndCharge(f, symbols));
  const keys = [...new Set(parsed.flatMap(row => [...row.keys()]))];
  const matrix = keys.map(key => parsed.map((row, i) => (row.get(key) ?? 0n) * (i < left.length ? 1n : -1n)));
  const pivotColumns = [];
  for (let col = 0; col < width; col++) {
    const rank = pivotColumns.length;
    const pivot = matrix.findIndex((row, i) => i >= rank && row[col]);
    if (pivot === -1) continue;
    [matrix[rank], matrix[pivot]] = [matrix[pivot], matrix[rank]];
    const leading = matrix[rank];
    for (let i = 0; i < matrix.length; i++) {
      const row = matrix[i];
      if (i !== rank && row[col]) {
        matrix[i] = normalize(row.map((num, j) => leading[col] * num - row[col] * leading[j]));
      }
    }
    pivotColumns.push(col);
  }
  if (pivotColumns.length === width) throw Error("unbalancedEquation");
  if (pivotColumns.length !== width - 1) throw Error("ambiguousEquation");
  const free = formulas.findIndex((_, index) => !pivotColumns.includes(index));
  let multiple = 1n;
  for (const [i, col] of pivotColumns.entries()) {
    const p = abs(matrix[i][col]);
    multiple = (multiple / gcd(multiple, p)) * p;
  }
  const coefficients = Array(width).fill(multiple);
  for (const [i, col] of pivotColumns.entries()) coefficients[col] = -matrix[i][free] * multiple / matrix[i][col];
  const result = normalize(coefficients);
  if (result.some(value => value <= 0n || value > maxCount)) throw Error("unbalancedEquation");
  return result.map(Number);
}

export function stoichiometry(coefficients, amounts) {
  if (!amounts.length || amounts.length >= coefficients.length ||
      amounts.some(value => !Number.isFinite(value) || value < 0 || value > 1e12)) throw Error("invalidNumber");
  const ratios = amounts.map((amount, i) => amount / coefficients[i]);
  const extent = Math.min(...ratios);
  const limiting = ratios.flatMap((ratio, i) => Math.abs(ratio - extent) <= 1e-12 * Math.max(ratio, extent) ? [i] : []);
  return {extent, limiting, remaining: amounts.map((amount, i) => Math.max(0, amount - extent * coefficients[i])),
    yields: coefficients.slice(amounts.length).map(value => value * extent)};
}

export function kinetics({a0, b0, forward, reverse, duration, points = 101}) {
  if (![a0, b0, forward, reverse, duration].every(value => Number.isFinite(value) && value >= 0 && value <= 1e12) ||
      duration < 1e-12 || !Number.isInteger(points) || points < 2 || points > 1001) throw Error("invalidNumber");
  const rate = forward + reverse, total = a0 + b0;
  const eqA = rate ? total * (reverse / rate) : a0;
  const eqB = rate ? total * (forward / rate) : b0;
  const halfLife = rate ? Math.LN2 / rate : null, equilibrium = reverse ? forward / reverse : null;
  if (![halfLife, equilibrium].every(value => value === null || Number.isFinite(value))) throw Error("invalidNumber");
  const samples = Array.from({length: points}, (_, i) => {
    const t = duration * (i / (points - 1));
    const remain = Math.exp(-rate * t), converted = -Math.expm1(-rate * t);
    return [t, a0 * remain + eqA * converted, b0 * remain + eqB * converted];
  });
  return {halfLife, equilibrium, samples};
}

export function decay(initial, halfLife, duration) {
  if (![initial, halfLife, duration].every(value => Number.isFinite(value) && value <= 1e100) ||
      initial < 0 || halfLife < 1e-100 || duration < 1e-100) throw Error("invalidNumber");
  const rate = Math.LN2 / halfLife;
  const samples = Array.from({length: 101}, (_, i) => {
    const t = duration * (i / 100), exponent = -rate * t;
    return [t, initial * Math.exp(exponent), -initial * Math.expm1(exponent)];
  });
  return {rate, samples, activity: rate * samples.at(-1)[1]};
}
