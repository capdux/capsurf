import { CdpClient, checkCase, shouldRunCase } from "./batch29_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_document_created_legacy_members] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a created document has the live document's legacy members")) {
        const set_ok = client.setContent(
            "<script>" ++
            "  (function () {" ++
            "    var doc = document.implementation.createHTMLDocument(\"t\");" ++
            "    doc.body.setAttribute(\"link\", \"red\");" ++
            "    doc.bgColor = \"blue\";" ++
            "    globalThis.__createdReport = JSON.stringify({" ++
            "      colors: [doc.linkColor, doc.body.getAttribute(\"bgcolor\"), doc.fgColor]," ++
            "      lastModified: /^\\d\\d\\/\\d\\d\\/\\d\\d\\d\\d \\d\\d:\\d\\d:\\d\\d$/.test(doc.lastModified)," ++
            "    });" ++
            "  })();" ++
            "</script>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  if (typeof globalThis.__createdReport !== 'string') return false;" ++
            "  const r = JSON.parse(globalThis.__createdReport);" ++
            "  return Array.isArray(r.colors)" ++
            "    && r.colors.length === 3" ++
            "    && r.colors[0] === 'red'" ++
            "    && r.colors[1] === 'blue'" ++
            "    && r.colors[2] === ''" ++
            "    && r.lastModified === true;" ++
            "})()",
        );
        checkCase(
            "e2e_document_created_legacy_members",
            *passed,
            *failed,
            "a created document has the live document's legacy members",
            ok,
        );
    }

    std.debug.print("[e2e_document_created_legacy_members] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
