import { CdpClient, checkCase, shouldRunCase } from "./batch87_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_root_element_metrics] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "documentElement reports viewport + scrolling-area metrics")) {
        const vp1 = client.setViewport(800, 600);
        const set_ok = client.setContent(
            "<style>body { margin: 0 } #tall { width: 100px; height: 3000px; background: #eee }</style>" ++
            "<div id=\"tall\">tall</div>",
        );
        const ok1 = vp1 && set_ok && client.evalTrue(
            "(() => {" ++
            "  const de = document.documentElement;" ++
            "  return de.clientWidth === window.innerWidth" ++
            "    && de.clientHeight === window.innerHeight" ++
            "    && de.scrollHeight === 3000" ++
            "    && de.scrollWidth === window.innerWidth" ++
            "    && de === document.querySelector('html');" ++
            "})()",
        );
        const vp2 = client.setViewport(1000, 700);
        const ok2 = vp2 && client.evalTrue(
            "(() => {" ++
            "  const de = document.documentElement;" ++
            "  return de.clientWidth === 1000 && de.clientHeight === 700 && de.scrollHeight === 3000;" ++
            "})()",
        );
        checkCase(
            "e2e_root_element_metrics",
            *passed,
            *failed,
            "documentElement reports viewport + scrolling-area metrics",
            ok1 && ok2,
        );
    }

    if (shouldRunCase(case_filter, "excludes hidden fixed content from document scroll metrics")) {
        const vp = client.setViewport(800, 600);
        const set_ok = client.setContent(
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  #content { height: 1328px }" ++
            "  #overlay { position: fixed; inset: 0; visibility: hidden; overflow: visible }" ++
            "  #long { height: 2996px }" ++
            "  #wide { position: fixed; left: 700px; width: 1600px; height: 1px; visibility: hidden }" ++
            "</style>" ++
            "<div id=\"content\"></div>" ++
            "<div id=\"overlay\"><div id=\"long\"></div></div>" ++
            "<div id=\"wide\"></div>",
        );
        const ok = vp && set_ok && client.evalTrue(
            "(() => {" ++
            "  window.scrollTo(0, 99999);" ++
            "  return document.body.scrollHeight === 1328" ++
            "    && document.documentElement.scrollHeight === 1328" ++
            "    && document.body.scrollWidth === 800" ++
            "    && document.documentElement.scrollWidth === 800" ++
            "    && window.scrollY === 728;" ++
            "})()",
        );
        checkCase(
            "e2e_root_element_metrics",
            *passed,
            *failed,
            "excludes hidden fixed content from document scroll metrics",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "excludes a fixed body from document scroll metrics")) {
        const vp = client.setViewport(800, 600);
        const set_ok = client.setContent(
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  body { position: fixed; inset: 0 }" ++
            "  #long { height: 3000px }" ++
            "</style>" ++
            "<div id=\"long\"></div>",
        );
        const ok = vp && set_ok && client.evalTrue(
            "(() => {" ++
            "  window.scrollTo(0, 9999);" ++
            "  return document.documentElement.scrollHeight === 600 && window.scrollY === 0;" ++
            "})()",
        );
        checkCase(
            "e2e_root_element_metrics",
            *passed,
            *failed,
            "excludes a fixed body from document scroll metrics",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "includes root-hoisted absolute content in document scroll metrics")) {
        const vp = client.setViewport(800, 600);
        const set1 = client.setContent(
            "<style>body { margin: 0 }</style>" ++
            "<div style=\"position: absolute; top: 0px; left: 0; width: 100px; height: 3000px\"></div>",
        );
        const ok1 = vp && set1 && client.evalTrue(
            "(() => {" ++
            "  window.scrollTo(0, 2000);" ++
            "  return document.documentElement.scrollHeight === 3000 && window.scrollY === 2000;" ++
            "})()",
        );
        const set2 = client.setContent(
            "<style>body { margin: 0 }</style>" ++
            "<div style=\"position: absolute; top: 2000px; left: 0; width: 100px; height: 500px\"></div>",
        );
        const ok2 = set2 && client.evalTrue(
            "(() => {" ++
            "  window.scrollTo(0, 2000);" ++
            "  return document.documentElement.scrollHeight === 2500 && window.scrollY === 1900;" ++
            "})()",
        );
        checkCase(
            "e2e_root_element_metrics",
            *passed,
            *failed,
            "includes root-hoisted absolute content in document scroll metrics",
            ok1 && ok2,
        );
    }

    if (shouldRunCase(case_filter, "includes direct non-fixed children in document scroll metrics")) {
        const vp = client.setViewport(800, 600);
        const set_ok = client.setContent("<style>html, body { margin: 0 }</style>");
        const ok = vp && set_ok && client.evalTrue(
            "(() => {" ++
            "  const direct = document.createElement('div');" ++
            "  direct.style.cssText = 'width: 1100px; height: 2500px';" ++
            "  document.documentElement.appendChild(direct);" ++
            "  return document.documentElement.scrollWidth === 1100 && document.documentElement.scrollHeight === 2500;" ++
            "})()",
        );
        checkCase(
            "e2e_root_element_metrics",
            *passed,
            *failed,
            "includes direct non-fixed children in document scroll metrics",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "document scrollWidth counts the body's x-origin")) {
        const vp = client.setViewport(800, 600);
        const set_ok = client.setContent(
            "<style>" ++
            "  html { margin: 0 }" ++
            "  body { margin: 8px }" ++
            "  #wide { width: 1000px; height: 10px }" ++
            "</style>" ++
            "<div id=\"wide\"></div>",
        );
        const ok = vp && set_ok && client.evalTrue(
            "(() => {" ++
            "  return document.documentElement.scrollWidth === 1008 && document.body.scrollWidth === 1000;" ++
            "})()",
        );
        checkCase(
            "e2e_root_element_metrics",
            *passed,
            *failed,
            "document scrollWidth counts the body's x-origin",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "scroll metrics survive a non-layout child under html")) {
        const vp = client.setViewport(800, 600);
        const set_ok = client.setContent(
            "<!doctype html><html><head></head><body style=\"margin: 0\">" ++
            "<div style=\"height: 2000px\"></div>" ++
            "</body></html>",
        );
        const ok = vp && set_ok && client.evalTrue(
            "(() => {" ++
            "  document.documentElement.insertBefore(document.createComment('direct non-layout child'), document.body);" ++
            "  window.scrollTo(0, 9999);" ++
            "  return document.documentElement.scrollTop === window.scrollY" ++
            "    && window.scrollY === 1400" ++
            "    && document.documentElement.scrollHeight === 2000;" ++
            "})()",
        );
        checkCase(
            "e2e_root_element_metrics",
            *passed,
            *failed,
            "scroll metrics survive a non-layout child under html",
            ok,
        );
    }

    std.debug.print("[e2e_root_element_metrics] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
