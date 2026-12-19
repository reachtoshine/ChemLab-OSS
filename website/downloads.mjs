const panel = document.querySelector("#release-assets");
try {
  const response = await fetch("release.json", {cache: "no-cache"});
  if (!response.ok) throw Error("Release metadata unavailable");
  const release = await response.json();
  if (release.source) document.querySelector("#source-version").textContent = release.source;
  if (release.assets) {
    for (const link of panel.querySelectorAll("[data-asset]")) {
      const asset = release.assets[link.dataset.asset];
      link.href = asset.url;
      link.parentElement.querySelector("small").textContent =
        new Intl.NumberFormat(document.documentElement.lang).format(asset.bytes) + " bytes";
      link.parentElement.querySelector("code").textContent = asset.sha256;
    }
    panel.hidden = false;
    document.querySelector("#source-only").hidden = true;
  }
} catch {
  // The stable GitHub releases link remains available when metadata is unreachable.
}

const language = document.querySelector("#site-language");
function translate(ko) {
  document.documentElement.lang = ko ? "ko" : "en";
  language.textContent = ko ? "English" : "한국어";
  for (const entry of document.querySelectorAll("[data-ko]")) {
    entry.dataset.en ??= entry.textContent;
    entry.textContent = ko ? entry.dataset.ko : entry.dataset.en;
  }
  document.querySelector("#launch").href = ko ? "app/?lang=ko" : "app/";
}
translate(new URLSearchParams(location.search).get("lang") === "ko");
language.addEventListener("click", () => translate(document.documentElement.lang !== "ko"));
