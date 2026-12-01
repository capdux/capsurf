import { CdpClient, checkCase, shouldRunCase } from "./batch82_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_inserted_script_cross_origin] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "inserted-cross-origin-script-without-acao-loads")) {
        const html =
            "<script>\n" ++
            "  (function () {\n" ++
            "    var finish = function (state) {\n" ++
            "      globalThis.__insertedScript = state;\n" ++
            "      globalThis.__insertedReport = JSON.stringify({\n" ++
            "        state: state,\n" ++
            "        ran: globalThis.__ks_corp_ran || 0,\n" ++
            "      });\n" ++
            "    };\n" ++
            "    globalThis.__insertedScript = \"pending\";\n" ++
            "    var s = document.createElement(\"script\");\n" ++
            "    s.src = \"https://ks.invalid/__fixtures/corp-script.js?probe=\" + Date.now();\n" ++
            "    s.onload = function () { finish(\"load\"); };\n" ++
            "    s.onerror = function () { finish(\"error\"); };\n" ++
            "    document.head.appendChild(s);\n" ++
            "    setTimeout(function () {\n" ++
            "      if (globalThis.__insertedScript === \"pending\") finish(\"timeout\");\n" ++
            "    }, 8000);\n" ++
            "  })();\n" ++
            "</script>";

        const ok = client.setContent(html) &&
            client.waitForEvalTrue("globalThis.__insertedScript !== 'pending'", 20_000) &&
            client.evalTrue(
                "(() => {" ++
                "  const r = JSON.parse(globalThis.__insertedReport || '{}');" ++
                "  return r.state === 'load' && r.ran === 1;" ++
                "})()",
            );
        checkCase(
            "e2e_inserted_script_cross_origin",
            *passed,
            *failed,
            "inserted-cross-origin-script-without-acao-loads",
            ok,
        );
    }

    std.debug.print("[e2e_inserted_script_cross_origin] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
