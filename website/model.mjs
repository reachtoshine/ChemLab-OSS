export function reaction(initial, rate, time) {
  const reactant = initial * Math.exp(-rate * time);
  return {reactant, product: initial - reactant, halfLife: Math.log(2) / rate};
}
