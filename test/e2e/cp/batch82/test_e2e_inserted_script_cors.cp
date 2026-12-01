import { CdpClient, appendUrlEncoded, checkCase, shouldRunCase } from "./batch82_helpers";

fn insertAndCheck(client: *CdpClient, query: []const u8, cross_origin: bool, expected_expr: []const u8): bool {
    let body: std.ArrayList(u8) = .empty;
    defer body.deinit(client.alloc);

    body.appendSlice(client.alloc, "<script>\n  var s = document.createElement(\"script\");\n") catch return false;
    if (cross_origin) {
        body.appendSlice(client.alloc, "  s.crossOrigin = \"anonymous\";\n") catch return false;
    }
    body.appendSlice(client.alloc, "  s.src = \"https://ks-other.invalid/__fixtures/corp-script.js") catch return false;
    body.appendSlice(client.alloc, query) catch return false;
    body.appendSlice(
        client.alloc,
        "\";\n" ++
        "  s.onload = function () { window.__outcome = \"load:\" + (window.__ks_corp_ran || 0); };\n" ++
        "  s.onerror = function () { window.__outcome = \"error:\" + (window.__ks_corp_ran || 0); };\n" ++
        "  document.head.appendChild(s);\n" ++
        "  window.addEventListener(\"load\", function () {\n" ++
        "    setTimeout(function () {\n" ++
        "      if (!window.__outcome) window.__outcome = \"none:\" + (window.__ks_corp_ran || 0);\n" ++
        "    }, 1000);\n" ++
        "  });\n" ++
        "</script>",
    ) catch return false;

    let url: std.ArrayList(u8) = .empty;
    defer url.deinit(client.alloc);
    url.appendSlice(client.alloc, "https://ks.invalid/__fixtures/policy-doc.html?body=") catch return false;
    appendUrlEncoded(client.alloc, *url, body.items) catch return false;

    if (!client.gotoLoad(url.items, 20_000)) return false;
    if (!client.waitForEvalTrue("typeof globalThis.__outcome === 'string'", 20_000)) return false;
    return client.evalTrue(expected_expr);
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_inserted_script_cors] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a-cross-origin-script-with-no-cors-headers-runs")) {
        const ok = insertAndCheck(*client, "", false, "globalThis.__outcome === 'load:1'");
        checkCase(
            "e2e_inserted_script_cors",
            *passed,
            *failed,
            "a-cross-origin-script-with-no-cors-headers-runs",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "corp-same-origin-still-blocks-it")) {
        const ok = insertAndCheck(
            *client,
            "?policy=same-origin",
            false,
            "globalThis.__outcome === 'none:0' || globalThis.__outcome === 'error:0'",
        );
        checkCase(
            "e2e_inserted_script_cors",
            *passed,
            *failed,
            "corp-same-origin-still-blocks-it",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "with-crossorigin-it-needs-access-control-allow-origin")) {
        const ok = insertAndCheck(
            *client,
            "",
            true,
            "globalThis.__outcome === 'none:0' || globalThis.__outcome === 'error:0'",
        );
        checkCase(
            "e2e_inserted_script_cors",
            *passed,
            *failed,
            "with-crossorigin-it-needs-access-control-allow-origin",
            ok,
        );
    }

    std.debug.print("[e2e_inserted_script_cors] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
