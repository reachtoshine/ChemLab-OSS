import {readFile, writeFile} from "node:fs/promises";
import {pathToFileURL} from "node:url";

const repository = "https://github.com/reachtoshine/ChemLab-OSS";
export function releaseMetadata(releases) {
  const allowed = releases.filter(release => !release.draft && /^v\d+\.\d+\.\d+(?:-rc\.\d+)?$/.test(release.tag_name));
  for (const release of allowed) {
    if (release.prerelease || release.tag_name.includes("-")) continue;
    const tag = release.tag_name;
    const prefix = "ChemLab-" + tag.slice(1) + "-win-x64";
    const find = name => {
      const asset = release.assets.find(item => item.name === name);
      if (!asset || !Number.isSafeInteger(asset.size) || asset.size <= 0 ||
          !/^sha256:[a-f0-9]{64}$/.test(asset.digest ?? "") ||
          asset.browser_download_url !== repository + "/releases/download/" + tag + "/" + name) return null;
      return {url: asset.browser_download_url, bytes: asset.size, sha256: asset.digest.slice(7)};
    };
    const assets = {installer: find(prefix + "-setup.exe"), portable: find(prefix + "-portable.zip"),
      checksums: find("SHA256SUMS")};
    if (Object.values(assets).every(Boolean)) {
      return {source: tag, releases: repository + "/releases", assets};
    }
  }
  return {source: allowed[0]?.tag_name ?? null, releases: repository + "/releases", assets: null};
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  const [source, destination] = process.argv.slice(2);
  const releases = JSON.parse(await readFile(source, "utf8"));
  await writeFile(destination, JSON.stringify(releaseMetadata(releases)) + "\n");
}
