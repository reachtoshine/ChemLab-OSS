import {reaction} from "./model.mjs";

const controls = ["initial", "rate", "time"].map(id => document.getElementById(id));
const chart = document.getElementById("chart");
const ctx = chart.getContext("2d");
const label = (id, text) => { document.getElementById(id).textContent = text; };

function update() {
  const [initial, rate, time] = controls.map(input => input.valueAsNumber);
  const {reactant, product, halfLife} = reaction(initial, rate, time);
  label("initial-value", initial.toFixed(2) + " mol/L");
  label("rate-value", rate.toFixed(2) + " s⁻¹");
  label("time-value", time.toFixed(1) + " s");
  label("a-result", reactant.toFixed(3) + " mol/L");
  label("b-result", product.toFixed(3) + " mol/L");
  label("half-result", halfLife.toFixed(2) + " s");

  const {width, height} = chart.getBoundingClientRect();
  const dpr = window.devicePixelRatio || 1;
  chart.width = Math.round(width * dpr);
  chart.height = Math.round(height * dpr);
  ctx.scale(dpr, dpr);
  const x = t => 44 + (width - 58) * t / 15;
  const y = value => 14 + (height - 46) * (1 - value / initial);
  ctx.font = "12px system-ui";
  ctx.strokeStyle = "#38443e";
  ctx.fillStyle = "#b6bfb7";
  for (const yFraction of [0, .25, .5, .75, 1]) {
    const concentration = initial * yFraction;
    ctx.beginPath();
    ctx.moveTo(x(0), y(concentration));
    ctx.lineTo(x(15), y(concentration));
    ctx.stroke();
    ctx.fillText(concentration.toFixed(2), 5, y(concentration) + 4);
  }
  for (const t of [0, 5, 10, 15]) ctx.fillText(t + " s", x(t) - 10, height - 8);
  ctx.beginPath();
  ctx.moveTo(x(time), y(0));
  ctx.lineTo(x(time), y(initial));
  ctx.strokeStyle = "#7b8b83";
  ctx.stroke();

  for (const [series, color] of [["reactant", "#93e7cb"], ["product", "#ffca86"]]) {
    ctx.beginPath();
    ctx.strokeStyle = color;
    ctx.lineWidth = 2.5;
    for (let i = 0; i <= 120; i++) {
      const t = i / 8;
      const value = reaction(initial, rate, t)[series];
      if (i === 0) ctx.moveTo(x(t), y(value));
      else ctx.lineTo(x(t), y(value));
    }
    ctx.stroke();
  }
}

for (const input of controls) input.addEventListener("input", update);
document.querySelector("form").addEventListener("reset", () => requestAnimationFrame(update));
new ResizeObserver(update).observe(chart);
update();
