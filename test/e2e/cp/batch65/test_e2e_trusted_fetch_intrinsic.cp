import { CdpClient, checkCase, shouldRunCase } from "./batch65_helpers";

const PAGE: []const u8 = "https://ks.invalid/__fixtures/external-scripts.html";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_trusted_fetch_intrinsic] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a replaced globalThis.fetch sees no loader traffic")) {
        const nav_ok = client.gotoLoad(PAGE, 30000);
        const ok = nav_ok && client.evalTrue(
            "(async () => {" ++
            "  let intercepted = 0;" ++
            "  let sawBypassClaim = false;" ++
            "  const real = globalThis.fetch;" ++
            "  globalThis.fetch = function (input, init) {" ++
            "    intercepted++;" ++
            "    const h = new Headers((init && init.headers) || {});" ++
            "    if (h.get('x-kitesurf-allow-cross-origin') === '1') {" ++
            "      sawBypassClaim = true;" ++
            "    }" ++
            "    return real(input, init);" ++
            "  };" ++
            "  const settled = (el) => new Promise((r) => {" ++
            "    el.addEventListener('load', () => r('load'));" ++
            "    el.addEventListener('error', () => r('error'));" ++
            "    setTimeout(() => r('timeout'), 5000);" ++
            "  });" ++
            "  const s = document.createElement('script');" ++
            "  const scriptDone = settled(s);" ++
            "  s.src = '/__fixtures/regular.js';" ++
            "  document.head.appendChild(s);" ++
            "  const img = document.createElement('img');" ++
            "  const imgDone = settled(img);" ++
            "  img.src = '/__fixtures/solid-red.png';" ++
            "  document.body.appendChild(img);" ++
            "  let ownFetchWorks = false;" ++
            "  try {" ++
            "    const r = await fetch('/__fixtures/regular.js');" ++
            "    ownFetchWorks = r.ok;" ++
            "  } catch (e) {}" ++
            "  await Promise.all([scriptDone, imgDone]);" ++
            "  return ownFetchWorks === true && intercepted === 1 && sawBypassClaim === false;" ++
            "})()",
        );
        checkCase(
            "e2e_trusted_fetch_intrinsic",
            *passed,
            *failed,
            "a replaced globalThis.fetch sees no loader traffic",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "the earliest page script a document can run misses the capture")) {
        const reset_ok = client.resetTarget();
        const hook_ok = reset_ok && client.addScriptOnNewDocument(
            "(() => {" ++
            "  const seen = { loader: 0, own: 0, bypass: false };" ++
            "  globalThis.__ksSeen = seen;" ++
            "  const real = globalThis.fetch;" ++
            "  globalThis.fetch = function (input, init) {" ++
            "    const url = String((input && input.url) || input || '');" ++
            "    if (url.indexOf('ks-own-probe') !== -1) seen.own++;" ++
            "    else seen.loader++;" ++
            "    try {" ++
            "      const h = new Headers((init && init.headers) || {});" ++
            "      if (h.get('x-kitesurf-allow-cross-origin') === '1') {" ++
            "        seen.bypass = true;" ++
            "      }" ++
            "    } catch (e) {}" ++
            "    return real(input, init);" ++
            "  };" ++
            "})()",
        );
        const nav_ok = hook_ok && client.gotoLoad(PAGE, 30000);
        const ok = nav_ok && client.evalTrue(
            "(async () => {" ++
            "  const settled = (el) => new Promise((r) => {" ++
            "    el.addEventListener('load', () => r('load'));" ++
            "    el.addEventListener('error', () => r('error'));" ++
            "    setTimeout(() => r('timeout'), 5000);" ++
            "  });" ++
            "  const s = document.createElement('script');" ++
            "  const scriptDone = settled(s);" ++
            "  s.src = '/__fixtures/regular.js';" ++
            "  document.head.appendChild(s);" ++
            "  const img = document.createElement('img');" ++
            "  const imgDone = settled(img);" ++
            "  img.src = '/__fixtures/solid-red.png';" ++
            "  document.body.appendChild(img);" ++
            "  await fetch('/__fixtures/regular.js?ks-own-probe=1');" ++
            "  await Promise.all([scriptDone, imgDone]);" ++
            "  const seen = globalThis.__ksSeen;" ++
            "  return seen && seen.own === 1 && seen.loader === 0 && seen.bypass === false;" ++
            "})()",
        );
        checkCase(
            "e2e_trusted_fetch_intrinsic",
            *passed,
            *failed,
            "the earliest page script a document can run misses the capture",
            ok,
        );
    }

    std.debug.print("[e2e_trusted_fetch_intrinsic] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
