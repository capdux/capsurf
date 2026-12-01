import { CdpClient, checkCase, shouldRunCase, sleepMs } from "./batch18_helpers";

const measurement_html =
    "<style>" ++
    "  body { margin: 0 }" ++
    "  #box { width: 300px; height: 80px; padding: 10px; border: 5px solid #000 }" ++
    "  #hidden { display: none }" ++
    "  #asym { width: 40px; height: 40px; border-style: solid; border-color: #000; border-width: 7px 11px 13px 3px }" ++
    "</style>" ++
    "<div id=\"box\">box</div>" ++
    "<div id=\"hidden\">hidden</div>" ++
    "<div id=\"asym\"></div>" ++
    "<script>" ++
    "  globalThis.__ks_ro = [];" ++
    "  const ro = new ResizeObserver((entries) => {" ++
    "    for (const e of entries) {" ++
    "      globalThis.__ks_ro.push([Math.round(e.contentRect.width), Math.round(e.contentRect.height)]);" ++
    "    }" ++
    "  });" ++
    "  ro.observe(document.getElementById('box'));" ++
    "  globalThis.__ks_grow = () => { document.getElementById('box').style.width = '500px'; };" ++
    "</script>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_element_measurement] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "offsetwidth-height-and-resizeobserver-report-the-real-box")) {
        const vp_ok = client.setViewport(600, 300);
        const set_ok = vp_ok && client.setContent(measurement_html);
        const box_ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const box = document.getElementById('box');" ++
            "  const hidden = document.getElementById('hidden');" ++
            "  if (!box || !hidden) return false;" ++
            "  return box.offsetWidth === 330 && box.offsetHeight === 110" ++
            "    && box.clientWidth === 320 && box.clientHeight === 100" ++
            "    && hidden.offsetWidth === 0 && hidden.offsetHeight === 0;" ++
            "})()",
        );
        const w1 = box_ok && client.waitForTrue("(globalThis.__ks_ro?.length ?? 0) >= 1", 10000);
        if (w1) sleepMs(300);
        const ro1_ok = w1 && client.evalTrue(
            "Array.isArray(globalThis.__ks_ro) && globalThis.__ks_ro.length === 1 && globalThis.__ks_ro[0][0] === 300 && globalThis.__ks_ro[0][1] === 80",
        );
        const grow_ok = ro1_ok && client.evalContains("(() => { globalThis.__ks_grow(); return true; })()", "\"value\":true");
        const w2 = grow_ok && client.waitForTrue("(globalThis.__ks_ro?.length ?? 0) >= 2", 15000);
        if (w2) sleepMs(700);
        const ok = w2 && client.evalTrue(
            "Array.isArray(globalThis.__ks_ro) && globalThis.__ks_ro.length === 2" ++
            " && globalThis.__ks_ro[0][0] === 300 && globalThis.__ks_ro[0][1] === 80" ++
            " && globalThis.__ks_ro[1][0] === 500 && globalThis.__ks_ro[1][1] === 80",
        );
        checkCase(
            "e2e_element_measurement",
            *passed,
            *failed,
            "offsetwidth-height-and-resizeobserver-report-the-real-box",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "resizeobserver-reports-a-viewport-driven-resize-after-idle-polls")) {
        const vp1 = client.setViewport(600, 300);
        const set_ok = vp1 && client.setContent(
            "<!doctype html><style>body { margin: 0 }</style><div id=\"half\" style=\"width: 50%; height: 10px\"></div><script>" ++
            "  window.__ro = [];" ++
            "  new ResizeObserver((entries) => {" ++
            "    for (const entry of entries) window.__ro.push(Math.round(entry.contentRect.width));" ++
            "  }).observe(document.getElementById('half'));" ++
            "</script>",
        );
        const w1 = set_ok && client.waitForTrue("Array.isArray(globalThis.__ro) && globalThis.__ro.length >= 1", 10000);
        if (w1) sleepMs(1000);
        const vp2 = w1 && client.setViewport(800, 300);
        const w2 = vp2 && client.waitForTrue("Array.isArray(globalThis.__ro) && globalThis.__ro.length >= 2", 10000);
        const ok = w2 && client.evalTrue(
            "Array.isArray(globalThis.__ro) && globalThis.__ro.length === 2 && globalThis.__ro[0] === 300 && globalThis.__ro[1] === 400",
        );
        checkCase(
            "e2e_element_measurement",
            *passed,
            *failed,
            "resizeobserver-reports-a-viewport-driven-resize-after-idle-polls",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "resizeobserver-reports-the-final-size-after-a-keyframes-animation")) {
        const vp_ok = client.setViewport(600, 300);
        const set_ok = vp_ok && client.setContent(
            "<!doctype html><style>" ++
            "  body { margin: 0 }" ++
            "  @keyframes grow { from { width: 50px } to { width: 200px } }" ++
            "  #box { height: 10px; width: 200px; animation: grow 600ms linear }" ++
            "</style><div id=\"box\"></div><script>" ++
            "  window.__ro = [];" ++
            "  new ResizeObserver((entries) => {" ++
            "    for (const entry of entries) window.__ro.push(Math.round(entry.contentRect.width));" ++
            "  }).observe(document.getElementById('box'));" ++
            "</script>",
        );
        if (set_ok) sleepMs(3000);
        const ok = set_ok && client.evalTrue(
            "Array.isArray(globalThis.__ro) && globalThis.__ro.length > 0 && globalThis.__ro[globalThis.__ro.length - 1] === 200",
        );
        checkCase(
            "e2e_element_measurement",
            *passed,
            *failed,
            "resizeobserver-reports-the-final-size-after-a-keyframes-animation",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "resizeobserver-reports-the-final-size-after-a-transition")) {
        const vp_ok = client.setViewport(600, 300);
        const set_ok = vp_ok && client.setContent(
            "<!doctype html><style>" ++
            "  body { margin: 0 }" ++
            "  #box { height: 10px; width: 50px; transition: width 600ms linear }" ++
            "</style><div id=\"box\"></div><script>" ++
            "  window.__ro = [];" ++
            "  new ResizeObserver((entries) => {" ++
            "    for (const entry of entries) window.__ro.push(Math.round(entry.contentRect.width));" ++
            "  }).observe(document.getElementById('box'));" ++
            "  setTimeout(() => { document.getElementById('box').style.width = '200px'; }, 300);" ++
            "</script>",
        );
        if (set_ok) sleepMs(3000);
        const ok = set_ok && client.evalTrue(
            "Array.isArray(globalThis.__ro) && globalThis.__ro.length > 0 && globalThis.__ro[globalThis.__ro.length - 1] === 200",
        );
        checkCase(
            "e2e_element_measurement",
            *passed,
            *failed,
            "resizeobserver-reports-the-final-size-after-a-transition",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "clienttop-clientleft-are-the-top-left-border-widths")) {
        const vp_ok = client.setViewport(600, 300);
        const set_ok = vp_ok && client.setContent(measurement_html);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const byId = (id) => document.getElementById(id);" ++
            "  const de = document.documentElement;" ++
            "  const rect = byId('asym').getBoundingClientRect();" ++
            "  return byId('box').clientTop === 5 && byId('box').clientLeft === 5" ++
            "    && byId('asym').clientTop === 7 && byId('asym').clientLeft === 3" ++
            "    && byId('hidden').clientTop === 0 && byId('hidden').clientLeft === 0" ++
            "    && de.clientTop === 0 && de.clientLeft === 0" ++
            "    && document.body.clientTop === 0 && document.body.clientLeft === 0" ++
            "    && (rect.top + window.pageYOffset - de.clientTop) === 110" ++
            "    && (rect.left + window.pageXOffset - de.clientLeft) === 0;" ++
            "})()",
        );
        checkCase(
            "e2e_element_measurement",
            *passed,
            *failed,
            "clienttop-clientleft-are-the-top-left-border-widths",
            ok,
        );
    }

    std.debug.print("[e2e_element_measurement] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
