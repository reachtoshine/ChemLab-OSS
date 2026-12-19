import {expect, test} from "@playwright/test";
import {readFile} from "node:fs/promises";
import {existsSync} from "node:fs";
import {fileURLToPath} from "node:url";

const reference = fileURLToPath(new URL("../../tests/fixtures/r11-xenon.chemlab", import.meta.url));
const nubase = fileURLToPath(new URL("../../engines/nuclear/nubase2020.txt", import.meta.url));
const app = "app/?workspace=molecule";

test("landing links, actual screenshot and Korean", async ({page}) => {
  await page.goto("./");
  await expect(page.getByRole("link", {name: "Launch Web App"})).toHaveAttribute("href", "app/");
  await expect(page.getByRole("link", {name: "Download ChemLab"})).toHaveAttribute("href", "#download");
  const width = await page.locator("#desktop img").evaluate(async image => { await image.decode(); return image.naturalWidth; });
  expect(width).toBe(3120);
  await page.getByRole("button", {name: "한국어"}).click();
  await expect(page.locator("html")).toHaveAttribute("lang", "ko");
  await expect(page.getByRole("link", {name: "웹 앱 실행"})).toHaveAttribute("href", "app/?lang=ko");
});

test("local RDKit, recovery, drawing, tools, modes and desktop project format", async ({page}) => {
  await page.goto(app);
  await expect(page.locator("#formula")).toHaveText("C2H6O");
  await expect(page.locator("#mass")).toHaveText("46.069 g/mol");
  await expect(page.locator("#drawing [data-atom]")).toHaveCount(3);
  await expect(page.locator("#exact")).toBeHidden();
  await page.getByRole("button", {name: "Pro", exact: true}).click();
  await expect(page.locator("#exact")).toContainText("Da");
  await page.getByRole("button", {name: "Theme", exact: true}).click();
  await expect(page.locator("html")).toHaveAttribute("data-theme", "light");
  await page.locator("#smiles").fill("C(");
  await page.getByRole("button", {name: "Import", exact: true}).click();
  await expect(page.locator("#status")).toContainText("RDKit could not read");
  await expect(page.locator("#drawing [data-atom]")).toHaveCount(3);
  await page.locator("#smiles").fill("c1ccccc1");
  await page.getByRole("button", {name: "Import", exact: true}).click();
  await expect(page.locator("#formula")).toHaveText("C6H6");
  await expect(page.locator("#groups")).toContainText("aromatic ring");
  await page.locator("#smiles").fill("[CH3]");
  await page.getByRole("button", {name: "Import", exact: true}).click();
  await expect(page.locator("#analysis-only-values")).toContainText("CH3");
  await expect(page.locator("#formula")).toHaveText("C6H6");
  await expect(page.locator("#drawing [data-atom]")).toHaveCount(6);
  await page.getByRole("button", {name: "Undo", exact: true}).click();
  await expect(page.locator("#drawing [data-atom]")).toHaveCount(3);
  await page.getByRole("button", {name: "Clean up"}).click();
  await expect(page.locator("#formula")).toHaveText("C2H6O");
  await page.getByRole("button", {name: "New", exact: true}).click();
  await page.getByRole("button", {name: "Add atom (A)", exact: true}).click();
  await page.locator("#element").selectOption("Xe");
  await page.locator("#drawing").focus();
  await page.keyboard.press("Enter");
  await expect(page.locator("#drawing [data-atom]")).toHaveCount(1);
  await page.locator("#file").setInputFiles(reference);
  await expect(page.locator("#status")).toContainText("drawing only");
  await expect(page.locator("#drawing [data-atom]")).toHaveAttribute("aria-label", "Xe 149");
  await page.getByRole("button", {name: "Analyze", exact: true}).click();
  await expect(page.locator("#formula")).toHaveText("Xe");
  const saving = page.waitForEvent("download");
  await page.getByRole("button", {name: "Save", exact: true}).click();
  const downloaded = await saving;
  const json = JSON.parse(await readFile(await downloaded.path(), "utf8"));
  expect(json.schema_version).toBe(2);
  expect(json.session.graph.atoms[0].id).toBe(149);
  await page.reload();
  await expect(page.locator("#drawing [data-atom]")).toHaveAttribute("aria-label", "Xe 149");
  await expect(page.locator("#pro")).toHaveAttribute("aria-pressed", "true");
});

test("scientific workspaces, keyboard rotation and responsive layout", async ({page}) => {
  await page.goto("app/?workspace=reaction");
  await expect(page.locator("#equation-result")).toContainText("2 H2 + O2 → 2 H2O");
  await expect(page.locator("#equation-result")).toContainText("2 mol H2O");
  await page.locator("#reverse").fill("0.23");
  await page.locator("#kinetic-form button").click();
  await expect(page.locator("#kinetic-result")).toContainText("K = 1");
  await page.getByRole("button", {name: "Physics", exact: true}).click();
  await expect(page.locator("#decay-result")).toContainText("62.5");
  await page.locator("#element-search").fill("oganesson");
  await expect(page.locator("#elements")).toContainText("118 · Og");
  await page.getByRole("button", {name: "Particles", exact: true}).click();
  await expect(page.locator("#particle-properties")).toContainText("electron");
  await page.getByRole("button", {name: "Show antiparticle"}).click();
  await expect(page.locator("#particle-properties")).toContainText("anti-electron");
  await expect(page.locator("#particle-balance")).toContainText("Charge 0 = 0");
  await page.getByRole("button", {name: "3D examples", exact: true}).click();
  await expect(page.locator("#energy")).toContainText("kcal/mol");
  await page.locator("#geometry-view").focus();
  await page.keyboard.press("ArrowRight");
  await page.locator("#geometry-view [data-index='0']").focus();
  await page.keyboard.press("Enter");
  await page.locator("#geometry-view [data-index='1']").focus();
  await page.keyboard.press("Enter");
  await expect(page.locator("#measurement")).toContainText("Å");
  const overflow = await page.evaluate(() => document.documentElement.scrollWidth - innerWidth);
  expect(overflow).toBeLessThanOrEqual(1);
});

test("search, first-launch tour, catalog and PubChem error recovery", async ({page}) => {
  await page.route("https://pubchem.ncbi.nlm.nih.gov/**", async route => {
    if (route.request().url().includes("/cid/702/")) {
      await route.fulfill({json: {PropertyTable: {Properties: [{CID: 702, Title: "Ethanol", SMILES: "CCO"}]}}});
    } else await route.abort();
  });
  await page.goto("app/");
  await expect(page.getByRole("dialog")).toBeVisible();
  await page.getByRole("button", {name: "Close", exact: true}).click();
  await page.getByRole("button", {name: "Search", exact: true}).click();
  await page.locator("#global-query").fill("ethanol");
  await expect(page.locator("#global-results")).toContainText("ethanol");
  await page.getByRole("dialog").getByRole("button", {name: "Close", exact: true}).click();
  await page.getByRole("button", {name: "Compound library", exact: true}).click();
  await page.locator("#compound-query").fill("failed");
  await page.getByRole("button", {name: "Search PubChem"}).click();
  await expect(page.locator("#pubchem-result")).toContainText("did not respond");
  await page.locator("#compound-query").fill("702");
  await page.getByRole("button", {name: "Search PubChem"}).click();
  await expect(page.locator("#pubchem-result")).toContainText("Ethanol");
});

test("user-supplied nuclide data is verified and connects to decay", async ({page}) => {
  test.skip(!existsSync(nubase), "Generate the pinned NUBASE input locally.");
  await page.goto("app/?workspace=physics");
  await page.locator("#nuclide-file").setInputFiles({name: "invalid.txt", mimeType: "text/plain", buffer: Buffer.from("invalid")});
  await expect(page.locator("#nuclide-status")).toContainText("does not match");
  await page.locator("#nuclide-file").setInputFiles(nubase);
  await expect(page.locator("#nuclide-status")).toContainText("SHA-256 ✓");
  await expect(page.locator("#nuclide-properties")).toContainText("Calculated binding energy");
  await expect(page.locator("#nuclide-chart rect").first()).toBeVisible();
  await page.getByRole("button", {name: "Use half-life in decay model"}).click();
  await expect.poll(() => page.locator("#half").evaluate(input => input.valueAsNumber)).toBeGreaterThan(1e10);
  await expect(page.locator("#decay-result")).toContainText("62.5");
});

test("a new SMILES request supersedes the startup analysis", async ({page}) => {
  let release;
  const gate = new Promise(resolve => { release = resolve; });
  await page.route("**/RDKit_minimal.wasm", async route => { await gate; await route.continue(); });
  try {
    await page.goto(app);
    await expect(page.locator("#status")).toContainText("Running RDKit");
    await page.locator("#smiles").fill("c1ccccc1");
    await page.getByRole("button", {name: "Import", exact: true}).click();
  } finally { release(); }
  await expect(page.locator("#formula")).toHaveText("C6H6");
});
