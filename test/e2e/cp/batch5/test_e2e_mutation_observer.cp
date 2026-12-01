import { CdpClient, checkCase, shouldRunCase } from "./batch5_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_mutation_observer] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: MutationObserver accepts a created document
    if (shouldRunCase(case_filter, "mutation-observer-created-document")) {
        let ok1 = false;
        const html1 =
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
            "</script>";

        if (client.setContent(html1)) {
            ok1 = client.evalTrue(
                "(async () => {" ++
                "  const deadline = Date.now() + 5000;" ++
                "  while (globalThis.__moReport === undefined && Date.now() < deadline) {" ++
                "    await new Promise(r => setTimeout(r, 10));" ++
                "  }" ++
                "  if (!globalThis.__moReport) return false;" ++
                "  const r = JSON.parse(globalThis.__moReport);" ++
                "  return r.threw === null && r.records === 1;" ++
                "})()",
            );
        }
        checkCase("e2e_mutation_observer", *passed, *failed, "mutation-observer-created-document", ok1);
    }

    // Case 2: records for a created document's own children name the document
    if (shouldRunCase(case_filter, "mutation-observer-document-children")) {
        let ok2 = false;
        const html2 =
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
            "</script>";

        if (client.setContent(html2)) {
            ok2 = client.evalTrue(
                "(async () => {" ++
                "  const deadline = Date.now() + 5000;" ++
                "  while (globalThis.__moChildren === undefined && Date.now() < deadline) {" ++
                "    await new Promise(r => setTimeout(r, 10));" ++
                "  }" ++
                "  if (!globalThis.__moChildren) return false;" ++
                "  const r = JSON.parse(globalThis.__moChildren);" ++
                "  return Array.isArray(r.records) && r.records.length === 2" ++
                "    && r.records[0].isDoc === true && r.records[0].nodeName === '#document'" ++
                "    && r.records[1].isDoc === true && r.records[1].nodeName === '#document';" ++
                "})()",
            );
        }
        checkCase("e2e_mutation_observer", *passed, *failed, "mutation-observer-document-children", ok2);
    }

    std.debug.print("[e2e_mutation_observer] SUMMARY: {d}/{d} passed\n", .{ passed, passed + failed });
    return failed == 0;
}
