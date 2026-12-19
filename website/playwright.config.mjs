import {defineConfig} from "@playwright/test";

const url = process.env.CHEMLAB_WEB_URL ?? "http://127.0.0.1:8766/";
export default defineConfig({
  testDir: "./browser",
  outputDir: "../build-website-tests",
  fullyParallel: false,
  workers: 2,
  timeout: 45000,
  use: {baseURL: url, colorScheme: "dark", trace: "retain-on-failure"},
  projects: [
    {name: "chromium", use: {browserName: "chromium", viewport: {width: 1440, height: 900}}},
    {name: "firefox", use: {browserName: "firefox", viewport: {width: 820, height: 1080}}},
    {name: "webkit", use: {browserName: "webkit", viewport: {width: 390, height: 844}, hasTouch: true}},
    ...(process.env.CHEMLAB_TEST_EDGE === "1" ? [
      {name: "edge", use: {browserName: "chromium", channel: "msedge", viewport: {width: 1440, height: 900}}}
    ] : [])
  ],
  webServer: process.env.CHEMLAB_WEB_URL ? undefined : {
    command: "node website/serve.mjs build-website 8766", cwd: "..",
    url, reuseExistingServer: !process.env.CI
  }
});
