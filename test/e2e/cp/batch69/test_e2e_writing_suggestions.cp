import { CdpClient, checkCase, shouldRunCase } from "./batch69_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_writing_suggestions] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "writingSuggestions returns the computed string value")) {
        const html =
            "<div id=\"off\" writingsuggestions=\"FaLsE\"><span id=\"inherit\"></span><b id=\"on\" writingsuggestions=\"foo\"></b></div>" ++
            "<i id=\"plain\"></i>" ++
            "<script>" ++
            "  (function () {" ++
            "    var get = function (id) { return document.getElementById(id); };" ++
            "    var plain = get(\"plain\");" ++
            "    var setTo = function (v) { plain.writingSuggestions = v; return plain.getAttribute(\"writingsuggestions\"); };" ++
            "    globalThis.__wsReport = JSON.stringify({" ++
            "      computed: [\"off\", \"inherit\", \"on\", \"plain\"].map(function (id) { return get(id).writingSuggestions; })," ++
            "      written: [setTo(\"TrUe\"), setTo(false), setTo(\"\")]," ++
            "      afterEmpty: plain.writingSuggestions" ++
            "    });" ++
            "  })();" ++
            "</script>";
        const set_ok = client.setContent(html);
        const ok = set_ok && client.evalTrue(
            "globalThis.__wsReport === JSON.stringify({" ++
            "  computed: ['false', 'false', 'true', 'true']," ++
            "  written: ['TrUe', 'false', '']," ++
            "  afterEmpty: 'true'" ++
            "})",
        );
        checkCase(
            "e2e_writing_suggestions",
            *passed,
            *failed,
            "writingSuggestions returns the computed string value",
            ok,
        );
    }

    std.debug.print("[e2e_writing_suggestions] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
