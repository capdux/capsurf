import { CdpClient, checkCase, shouldRunCase } from "./batch85_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_mutation_observer_created_document] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "mutation-observer-accepts-created-document")) {
        const set_ok = client.setContent(
            "<script>" ++
            "  (function () {" ++
            "    var doc = document.implementation.createHTMLDocument(\"t\");" ++
            "    var mo = new MutationObserver(function (list) {" ++
            "      globalThis.__moReport = JSON.stringify({ threw: null, records: list.length });" ++
            "    });" ++
            "    try {" ++
            "      mo.observe(doc, { childList: true, subtree: true });" ++
            "      doc.body.appendChild(doc.createElement(\"div\"));" ++
            "    } catch (e) {" ++
            "      globalThis.__moReport = JSON.stringify({" ++
            "        threw: String((e && e.message) || e)," ++
            "        records: 0," ++
            "      });" ++
            "    }" ++
            "  })();" ++
            "</script>",
        );
        const ok = set_ok && client.evalTrue(
            "(async () => {" ++
            "  for (let i = 0; i < 40; i++) {" ++
            "    if (globalThis.__moReport !== undefined) break;" ++
            "    await new Promise(r => setTimeout(r, 25));" ++
            "  }" ++
            "  const r = JSON.parse(globalThis.__moReport || 'null');" ++
            "  return !!r && r.threw === null && r.records === 1;" ++
            "})()",
        );
        checkCase(
            "e2e_mutation_observer_created_document",
            *passed,
            *failed,
            "mutation-observer-accepts-created-document",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "records-for-created-document-children-name-document")) {
        const set_ok = client.setContent(
            "<script>" ++
            "  (function () {" ++
            "    var doc = document.implementation.createHTMLDocument(\"t\");" ++
            "    var seen = [];" ++
            "    var mo = new MutationObserver(function (list) {" ++
            "      for (var i = 0; i < list.length; i++) {" ++
            "        seen.push({" ++
            "          isDoc: list[i].target === doc," ++
            "          nodeName: String(list[i].target && list[i].target.nodeName)," ++
            "        });" ++
            "      }" ++
            "      globalThis.__moChildren = JSON.stringify({ records: seen });" ++
            "    });" ++
            "    mo.observe(doc, { childList: true });" ++
            "    doc.removeChild(doc.documentElement);" ++
            "    doc.appendChild(doc.createElement(\"html\"));" ++
            "  })();" ++
            "</script>",
        );
        const ok = set_ok && client.evalTrue(
            "(async () => {" ++
            "  for (let i = 0; i < 40; i++) {" ++
            "    if (globalThis.__moChildren !== undefined) break;" ++
            "    await new Promise(r => setTimeout(r, 25));" ++
            "  }" ++
            "  const r = JSON.parse(globalThis.__moChildren || 'null');" ++
            "  if (!r || !Array.isArray(r.records) || r.records.length !== 2) return false;" ++
            "  return r.records[0].isDoc === true && r.records[0].nodeName === '#document'" ++
            "    && r.records[1].isDoc === true && r.records[1].nodeName === '#document';" ++
            "})()",
        );
        checkCase(
            "e2e_mutation_observer_created_document",
            *passed,
            *failed,
            "records-for-created-document-children-name-document",
            ok,
        );
    }

    std.debug.print("[e2e_mutation_observer_created_document] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
