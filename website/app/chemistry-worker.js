let engine;
const base = "../vendor/";

self.onmessage = async ({data: {id, input, depict}}) => {
  try {
    engine ??= (async () => {
      importScripts(base + "RDKit_minimal.js");
      const [rdkit, {analyze}, response] = await Promise.all([
        self.initRDKitModule({locateFile: filename => base + filename}),
        import("./chemistry.mjs"),
        fetch("./catalog.json")
      ]);
      if (!response.ok) throw Error("engineUnavailable");
      const catalog = await response.json();
      return (source, draw) => analyze(rdkit, source, catalog, draw);
    })().catch(() => {
      engine = undefined;
      throw Error("engineUnavailable");
    });
    self.postMessage({id, result: (await engine)(input, depict)});
  } catch (error) {
    const known = ["invalidMolecule", "engineUnavailable"];
    self.postMessage({id, error: known.includes(error.message) ? error.message : "engineUnavailable"});
  }
};
