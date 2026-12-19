import {createReadStream} from "node:fs";
import {stat} from "node:fs/promises";
import {createServer} from "node:http";
import {extname, resolve, sep} from "node:path";

const root = resolve(process.argv[2] ?? "build-website");
const types = {".html": "text/html", ".mjs": "text/javascript", ".js": "text/javascript",
  ".css": "text/css", ".json": "application/json", ".wasm": "application/wasm", ".svg": "image/svg+xml",
  ".png": "image/png", ".txt": "text/plain"};
createServer(async (request, response) => {
  try {
    const url = new URL(request.url, "http://localhost");
    const path = decodeURIComponent(url.pathname);
    const file = resolve(root, "." + path + (path.endsWith("/") ? "index.html" : ""));
    if (!file.startsWith(root + sep)) throw Error("Outside site");
    if (!(await stat(file)).isFile()) throw Error("Not a file");
    response.writeHead(200, {"Content-Type": types[extname(file)] ?? "application/octet-stream",
      "X-Content-Type-Options": "nosniff"});
    createReadStream(file).pipe(response);
  } catch {
    response.writeHead(404);
    response.end();
  }
}).listen(Number(process.argv[3] ?? 8766), "127.0.0.1");
