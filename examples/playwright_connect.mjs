// examples/playwright_connect.mjs
// Connect to a running CapSurf CDP server with Playwright and exercise
// CapSurf-specific CDP extensions.
//
// Prerequisites:
//   npm install playwright-core
//   ./bin/capsurf --remote-debugging-port=9222
//
// Run:
//   CDP_URL=http://127.0.0.1:9222 node examples/playwright_connect.mjs

import { chromium } from "playwright-core";

const CDP_URL = process.env.CDP_URL ?? "http://127.0.0.1:9222";
const TARGET_URL = process.env.TARGET_URL ?? "https://example.com";

async function main() {
  const browser = await chromium.connectOverCDP(CDP_URL);

  try {
    const context = browser.contexts()[0] ?? (await browser.newContext());
    const page = context.pages()[0] ?? (await context.newPage());
    const cdp = await context.newCDPSession(page);

    // 1. Apply a device profile preset and block loopback port probes.
    await cdp.send("CapSurf.setDeviceProfile", {
      preset: "macos-m3",
      locale: "en-US",
      timezone: "America/Los_Angeles",
      blockLoopbackProbes: true,
      canvasNoise: false,
      audioNoise: false,
    });

    // 2. Atomically import Playwright-compatible storageState (cookies + localStorage).
    await cdp.send("CapSurf.setStorageState", {
      storageState: {
        cookies: [
          {
            name: "session_demo",
            value: "capsurf-v1",
            domain: "example.com",
            path: "/",
            httpOnly: true,
            secure: true,
            sameSite: "Lax",
          },
        ],
        origins: [
          {
            origin: "https://example.com",
            localStorage: [
              { name: "theme", value: "light" },
            ],
          },
        ],
      },
    });

    await page.goto(TARGET_URL, { waitUntil: "domcontentloaded" });
    console.log("Title:", await page.title());

    // 3. Dispatch a smooth mouse trajectory using cubic Bezier + Minimum-Jerk easing.
    await cdp.send("Input.dispatchMouseEvent", {
      type: "mouseMoved",
      x: 320,
      y: 240,
      smooth: true,
      steps: 16,
    });

    await cdp.send("Input.dispatchMouseEvent", {
      type: "mousePressed",
      x: 320,
      y: 240,
      button: "left",
      clickCount: 1,
      smooth: true,
    });

    await cdp.send("Input.dispatchMouseEvent", {
      type: "mouseReleased",
      x: 320,
      y: 240,
      button: "left",
      clickCount: 1,
    });

    await cdp.detach();
  } finally {
    await browser.close();
  }
}

main().catch((err) => {
  console.error(err);
  process.exit(1);
});
