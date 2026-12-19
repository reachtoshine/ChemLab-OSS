import {copyFile, cp, mkdir, readdir} from "node:fs/promises";
import {join, resolve} from "node:path";
import {spawnSync} from "node:child_process";

const output = resolve(process.argv[2] ?? "build-website");
const python = process.env.CHEMLAB_PYTHON ?? "python";
await mkdir(join(output, "vendor"), {recursive: true});
for (const name of ["index.html", "style.css", "model.mjs", "demo.mjs", "downloads.mjs", "mark.svg",
  "workstation-03.png", "web-editor.png", "app", "licenses"]) {
  await cp(join("website", name), join(output, name), {recursive: true});
}
for (const name of await readdir(join(output, "app"))) {
  if (name.endsWith(".test.mjs")) throw Error("Tests belong outside the public app directory");
}
for (const name of ["RDKit_minimal.js", "RDKit_minimal.wasm"]) {
  await copyFile(join("node_modules/@rdkit/rdkit/dist", name), join(output, "vendor", name));
}
const catalog = spawnSync(python, ["-m", "website.export_catalog", join(output, "app", "catalog.json")], {stdio: "inherit"});
if (catalog.error) throw catalog.error;
if (catalog.status !== 0) process.exit(catalog.status ?? 1);
