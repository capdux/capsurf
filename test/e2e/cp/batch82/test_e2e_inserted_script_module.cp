import { CdpClient, appendUrlEncoded, checkCase, shouldRunCase } from "./batch82_helpers";

const ORIGIN: []const u8 = "https://ks.invalid";

fn buildDocUrl(alloc: std.mem.Allocator, csp: []const u8, body: []const u8): ([]u8)? {
    let url: std.ArrayList(u8) = .empty;
    errdefer url.deinit(alloc);
    url.appendSlice(alloc, ORIGIN) catch return null;
    url.appendSlice(alloc, "/__fixtures/policy-doc.html?") catch return null;
    if (csp.len > 0) {
        url.appendSlice(alloc, "csp=") catch return null;
        appendUrlEncoded(alloc, *url, csp) catch return null;
        url.appendSlice(alloc, "&") catch return null;
    }
    url.appendSlice(alloc, "body=") catch return null;
    appendUrlEncoded(alloc, *url, body) catch return null;
    const out = url.toOwnedSlice(alloc) catch return null;
    return out;
}

fn buildInserterBody(alloc: std.mem.Allocator, files: []const []const u8): ([]u8)? {
    let body: std.ArrayList(u8) = .empty;
    errdefer body.deinit(alloc);
    body.appendSlice(alloc, "<script>\n  window.__events = [];\n  [") catch return null;
    let i: usize = 0;
    while (i < files.len) : (i += 1) {
        if (i > 0) body.appendSlice(alloc, ",") catch return null;
        body.appendSlice(alloc, "\"") catch return null;
        body.appendSlice(alloc, files[i]) catch return null;
        body.appendSlice(alloc, "\"") catch return null;
    }
    body.appendSlice(
        alloc,
        "].forEach(function (file) {\n" ++
        "    var s = document.createElement(\"script\");\n" ++
        "    s.type = \"module\";\n" ++
        "    s.src = \"https://ks.invalid/__fixtures/inserted-module/\" + file;\n" ++
        "    s.addEventListener(\"load\", function () { __events.push(\"load:\" + file); });\n" ++
        "    s.addEventListener(\"error\", function () { __events.push(\"error:\" + file); });\n" ++
        "    document.head.appendChild(s);\n" ++
        "  });\n" ++
        "</script>",
    ) catch return null;
    const out = body.toOwnedSlice(alloc) catch return null;
    return out;
}

fn waitSettled(client: *CdpClient, count: usize, check_expr: []const u8): bool {
    let wait_buf: [128]u8 = undefined;
    const wait_expr = std.fmt.bufPrint(
        &wait_buf,
        "((globalThis.__events ?? []).length >= {d})",
        .{count},
    ) catch return false;
    if (!client.waitForEvalTrue(wait_expr, 20_000)) return false;

    let expr: std.ArrayList(u8) = .empty;
    defer expr.deinit(client.alloc);
    expr.appendSlice(
        client.alloc,
        "(() => {" ++
        "  const events = (globalThis.__events ?? []).slice().sort();" ++
        "  const ran = (globalThis.__insertedModule ?? []).slice().sort();" ++
        "  return ",
    ) catch return false;
    expr.appendSlice(client.alloc, check_expr) catch return false;
    expr.appendSlice(client.alloc, "; })()") catch return false;
    return client.evalTrue(expr.items);
}

fn runInserterCase(
    client: *CdpClient,
    files: []const []const u8,
    expected_expr: []const u8,
): bool {
    const body = buildInserterBody(client.alloc, files) orelse return false;
    defer client.alloc.free(body);
    const url = buildDocUrl(client.alloc, "", body) orelse return false;
    defer client.alloc.free(url);
    if (!client.gotoLoad(url, 20_000)) return false;
    return waitSettled(client, files.len, expected_expr);
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_inserted_script_module] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "an-inserted-module-runs-its-import-graph-and-registers-a-webmcp-tool")) {
        client.clearEvents();
        const webmcp_ok = client.sendOk("WebMCP.enable", "{}");
        const files: [1][]const u8 = ["tool.js"];
        const ok = webmcp_ok &&
            runInserterCase(
                *client,
                &files,
                "JSON.stringify(events) === '[\"load:tool.js\"]' && JSON.stringify(ran) === '[\"tool\"]'",
            ) &&
            client.waitForEvent("\"WebMCP.toolsAdded\"", "\"inserted_tool\"", "", 10_000);
        checkCase(
            "e2e_inserted_script_module",
            *passed,
            *failed,
            "an-inserted-module-runs-its-import-graph-and-registers-a-webmcp-tool",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a-module-that-throws-fires-load-a-failed-fetch-in-its-graph-fires-error")) {
        const files: [3][]const u8 = [ "throws.js", "broken.js", "absent.js" ];
        const ok = runInserterCase(
            *client,
            &files,
            "JSON.stringify(events) === '[\"error:absent.js\",\"error:broken.js\",\"load:throws.js\"]' && JSON.stringify(ran) === '[\"throws\"]'",
        );
        checkCase(
            "e2e_inserted_script_module",
            *passed,
            *failed,
            "a-module-that-throws-fires-load-a-failed-fetch-in-its-graph-fires-error",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a-fetch-that-fails-outside-a-modules-graph-does-not-turn-its-load-into-error")) {
        const files: [2][]const u8 = [ "throws-after-lazy-404.js", "absent.js" ];
        const ok = runInserterCase(
            *client,
            &files,
            "JSON.stringify(events) === '[\"error:absent.js\",\"load:throws-after-lazy-404.js\"]' && JSON.stringify(ran) === '[\"lazy\"]'",
        );
        checkCase(
            "e2e_inserted_script_module",
            *passed,
            *failed,
            "a-fetch-that-fails-outside-a-modules-graph-does-not-turn-its-load-into-error",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a-second-element-for-the-same-module-url-keeps-the-first-ones-integrity")) {
        const body =
            "<script>\n" ++
            "  window.__events = [];\n" ++
            "  var add = function (url, label, integrity) {\n" ++
            "    var s = document.createElement(\"script\");\n" ++
            "    s.type = \"module\";\n" ++
            "    s.src = url;\n" ++
            "    if (integrity) s.setAttribute(\"integrity\", integrity);\n" ++
            "    s.onload = function () { __events.push(\"load:\" + label); };\n" ++
            "    s.onerror = function () { __events.push(\"error:\" + label); };\n" ++
            "    document.head.appendChild(s);\n" ++
            "  };\n" ++
            "  add(\"https://ks.invalid/__fixtures/written-script.js?tag=slow&ms=1000\", \"slow\");\n" ++
            "  add(\"https://ks.invalid/__fixtures/inserted-module/dep.js\", \"first\", \"sha256-AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA=\");\n" ++
            "  add(\"https://ks.invalid/__fixtures/inserted-module/dep.js\", \"second\");\n" ++
            "</script>";
        let ok = false;
        if (url := buildDocUrl(alloc, "", body)) {
            defer alloc.free(url);
            ok = client.gotoLoad(url, 20_000) &&
                waitSettled(
                    *client,
                    3,
                    "JSON.stringify(events) === '[\"error:first\",\"error:second\",\"load:slow\"]'",
                );
        }
        checkCase(
            "e2e_inserted_script_module",
            *passed,
            *failed,
            "a-second-element-for-the-same-module-url-keeps-the-first-ones-integrity",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a-nonce-only-csp-admits-an-inserted-modules-imports")) {
        const body =
            "<script nonce=\"n0nce\">\n" ++
            "  window.__events = [];\n" ++
            "  var s = document.createElement(\"script\");\n" ++
            "  s.type = \"module\";\n" ++
            "  s.nonce = \"n0nce\";\n" ++
            "  s.src = \"https://ks.invalid/__fixtures/inserted-module/tool.js\";\n" ++
            "  s.onload = function () { __events.push(\"load:tool.js\"); };\n" ++
            "  s.onerror = function () { __events.push(\"error:tool.js\"); };\n" ++
            "  document.head.appendChild(s);\n" ++
            "</script>";
        let ok = false;
        if (url := buildDocUrl(alloc, "script-src 'nonce-n0nce'", body)) {
            defer alloc.free(url);
            ok = client.gotoLoad(url, 20_000) &&
                waitSettled(
                    *client,
                    1,
                    "JSON.stringify(events) === '[\"load:tool.js\"]' && JSON.stringify(ran) === '[\"tool\"]'",
                );
        }
        checkCase(
            "e2e_inserted_script_module",
            *passed,
            *failed,
            "a-nonce-only-csp-admits-an-inserted-modules-imports",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a-module-that-fails-to-parse-fires-load-and-does-not-run")) {
        const files: [1][]const u8 = ["syntax.js"];
        const ok = runInserterCase(
            *client,
            &files,
            "JSON.stringify(events) === '[\"load:syntax.js\"]' && JSON.stringify(ran) === '[]'",
        );
        checkCase(
            "e2e_inserted_script_module",
            *passed,
            *failed,
            "a-module-that-fails-to-parse-fires-load-and-does-not-run",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "an-inserted-module-past-the-source-byte-budget-fires-error")) {
        const files: [1][]const u8 = ["big.js"];
        const ok = runInserterCase(
            *client,
            &files,
            "JSON.stringify(events) === '[\"error:big.js\"]' && JSON.stringify(ran) === '[]'",
        );
        checkCase(
            "e2e_inserted_script_module",
            *passed,
            *failed,
            "an-inserted-module-past-the-source-byte-budget-fires-error",
            ok,
        );
    }

    std.debug.print("[e2e_inserted_script_module] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
