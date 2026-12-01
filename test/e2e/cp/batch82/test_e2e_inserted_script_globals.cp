import { CdpClient, checkCase, shouldRunCase } from "./batch82_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_inserted_script_globals] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "an-inserted-script-shares-globals-with-the-page-as-a-browser-does")) {
        const html =
            "<!doctype html><title>t</title><script>\n" ++
            "  window.ns = { widgets: {} };\n" ++
            "  var s = document.createElement(\"script\");\n" ++
            "  s.textContent = \"var ns = ns || {}; ns.widgets.flow = 1; var counter = 1; function helper() { return 7; } function bump() { counter += 1; }\";\n" ++
            "  document.head.appendChild(s);\n" ++
            "  setTimeout(function () {\n" ++
            "    bump();\n" ++
            "    document.title = JSON.stringify({ flow: window.ns.widgets.flow, helper: typeof window.helper === \"function\" ? window.helper() : null, counter: window.counter });\n" ++
            "  }, 100);\n" ++
            "</script>";

        const ok = client.setContent(html) &&
            client.waitForEvalTrue("document.title.startsWith('{')", 20_000) &&
            client.evalTrue(
                "(() => {" ++
                "  const d = JSON.parse(document.title);" ++
                "  return d.flow === 1 && d.helper === 7 && d.counter === 2;" ++
                "})()",
            );
        checkCase(
            "e2e_inserted_script_globals",
            *passed,
            *failed,
            "an-inserted-script-shares-globals-with-the-page-as-a-browser-does",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "an-inserted-top-level-var-replaces-a-readonly-window-attribute")) {
        const html =
            "<!doctype html><title>t</title><script>\n" ++
            "  var s = document.createElement(\"script\");\n" ++
            "  s.textContent = 'var origin = \"x\"; var outerWidth = 7; window.__readBack = [origin, outerWidth];';\n" ++
            "  document.head.appendChild(s);\n" ++
            "  setTimeout(function () {\n" ++
            "    document.title = JSON.stringify({ origin: window.origin, outerWidth: window.outerWidth, readBack: window.__readBack });\n" ++
            "  }, 100);\n" ++
            "</script>";

        const ok = client.setContent(html) &&
            client.waitForEvalTrue("document.title.startsWith('{')", 20_000) &&
            client.evalTrue(
                "(() => {" ++
                "  const d = JSON.parse(document.title);" ++
                "  return d.origin === 'x' && d.outerWidth === 7" ++
                "    && Array.isArray(d.readBack) && d.readBack.length === 2" ++
                "    && d.readBack[0] === 'x' && d.readBack[1] === 7;" ++
                "})()",
            );
        checkCase(
            "e2e_inserted_script_globals",
            *passed,
            *failed,
            "an-inserted-top-level-var-replaces-a-readonly-window-attribute",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a-strict-inserted-script-stays-strict-inline-and-external")) {
        const html =
            "<!doctype html><title>t</title><script>\n" ++
            "  var strictBody = '\"use strict\"; var tag = 1; (window.__strict = window.__strict || []).push([(function () { return this; })() === undefined, (function () { try { undeclaredStrict = 1; return false; } catch (e) { return e instanceof ReferenceError; } })()]);';\n" ++
            "  var inline = document.createElement(\"script\");\n" ++
            "  inline.textContent = strictBody;\n" ++
            "  document.head.appendChild(inline);\n" ++
            "  var exp = document.createElement(\"script\");\n" ++
            "  exp.textContent = '\"use strict\"; var exports = { ok: 1 }; window.__exportsSeen = exports.ok;';\n" ++
            "  document.head.appendChild(exp);\n" ++
            "  var ext = document.createElement(\"script\");\n" ++
            "  ext.src = \"data:text/javascript,\" + encodeURIComponent(strictBody);\n" ++
            "  ext.onload = ext.onerror = function (e) {\n" ++
            "    document.title = JSON.stringify({ event: e.type, strict: window.__strict, leaked: \"undeclaredStrict\" in window, exportsSeen: window.__exportsSeen });\n" ++
            "  };\n" ++
            "  document.head.appendChild(ext);\n" ++
            "</script>";

        const ok = client.setContent(html) &&
            client.waitForEvalTrue("document.title.startsWith('{')", 20_000) &&
            client.evalTrue(
                "(() => {" ++
                "  const d = JSON.parse(document.title);" ++
                "  return d.event === 'load'" ++
                "    && Array.isArray(d.strict) && d.strict.length === 2" ++
                "    && d.strict[0][0] === true && d.strict[0][1] === true" ++
                "    && d.strict[1][0] === true && d.strict[1][1] === true" ++
                "    && d.leaked === false" ++
                "    && d.exportsSeen === 1;" ++
                "})()",
            );
        checkCase(
            "e2e_inserted_script_globals",
            *passed,
            *failed,
            "a-strict-inserted-script-stays-strict-inline-and-external",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "an-inserted-scripts-syntax-error-reports-its-own-line")) {
        client.clearEvents();
        const rt_ok = client.sendOk("Runtime.enable", "{}");
        const html =
            "<!doctype html><title>t</title><script>\n" ++
            "  var s = document.createElement(\"script\");\n" ++
            "  s.textContent = \"var a = 1;\\n\\n)\";\n" ++
            "  document.head.appendChild(s);\n" ++
            "  document.title = \"done\";\n" ++
            "</script>";

        const ok = rt_ok &&
            client.setContent(html) &&
            client.waitForEvalTrue("document.title === 'done'", 20_000) &&
            client.waitForEvent("\"Runtime.consoleAPICalled\"", "inserted-script eval failed", "line 3", 5_000);
        checkCase(
            "e2e_inserted_script_globals",
            *passed,
            *failed,
            "an-inserted-scripts-syntax-error-reports-its-own-line",
            ok,
        );
    }

    std.debug.print("[e2e_inserted_script_globals] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
