import { CdpClient, checkCase, shouldRunCase } from "./batch9_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_document_collections] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: A created document's collections are live HTMLCollections
    if (shouldRunCase(case_filter, "created-document-collections-are-live-htmlcollections")) {
        const set_ok = client.setContent(
            "<script>" ++
            "  (function () {" ++
            "    var doc = document.implementation.createHTMLDocument('t');" ++
            "    doc.body.innerHTML = '<img id=\"i\"><a href=\"/x\">x</a><a name=\"n\">n</a><form></form><embed>';" ++
            "    var images = doc.images;" ++
            "    var names = ['images', 'links', 'forms', 'scripts', 'embeds', 'plugins', 'anchors', 'applets'];" ++
            "    var kinds = names.map(function (n) { return doc[n] instanceof HTMLCollection; });" ++
            "    doc.body.appendChild(doc.createElement('img'));" ++
            "    globalThis.__collectionsReport = JSON.stringify({" ++
            "      kinds: kinds," ++
            "      lengths: names.map(function (n) { return doc[n].length; })," ++
            "      live: images.length," ++
            "      named: images.namedItem('i') === doc.getElementById('i')" ++
            "    });" ++
            "  })();" ++
            "</" ++ "script>",
        );
        const ok1 = set_ok && client.evalTrue(
            "(() => {" ++
            "  const r = JSON.parse(String(globalThis.__collectionsReport || 'null'));" ++
            "  if (!r) return false;" ++
            "  return Array.isArray(r.kinds) && r.kinds.length === 8 && r.kinds.every(Boolean)" ++
            "    && JSON.stringify(r.lengths) === '[2,1,1,0,1,1,1,0]'" ++
            "    && r.live === 2" ++
            "    && r.named === true;" ++
            "})()",
        );
        checkCase(
            "e2e_document_collections",
            *passed,
            *failed,
            "created-document-collections-are-live-htmlcollections",
            ok1,
        );
    }

    // Case 2: getElementsByName matches the name literally
    if (shouldRunCase(case_filter, "getElementsByName-matches-name-literally")) {
        const set_ok = client.setContent("<title>names</title>");
        const ok2 = set_ok && client.evalTrue(
            "(() => {" ++
            "  const NAMES = ['a' + String.fromCharCode(92) + 'b', 'q' + String.fromCharCode(34) + 'x', String.fromCharCode(92, 34) + '],*,[x=' + String.fromCharCode(34), String.fromCodePoint(0x1F600), 'a' + String.fromCharCode(10) + 'b', 'a' + String.fromCharCode(13) + 'b', 'a' + String.fromCharCode(12) + 'b', 'ab'];" ++
            "  const lookups = (doc) => {" ++
            "    for (const name of NAMES.filter((n) => !n.includes('*'))) {" ++
            "      const input = doc.createElement('input');" ++
            "      input.setAttribute('name', name);" ++
            "      doc.body.appendChild(input);" ++
            "    }" ++
            "    return NAMES.map((name) => Array.from(doc.getElementsByName(name), (el) => el.getAttribute('name')));" ++
            "  };" ++
            "  const live = lookups(document);" ++
            "  const created = lookups(document.implementation.createHTMLDocument('t'));" ++
            "  const expected = NAMES.map((name) => (name.includes('*') ? [] : [name]));" ++
            "  return JSON.stringify(live) === JSON.stringify(expected)" ++
            "    && JSON.stringify(created) === JSON.stringify(expected);" ++
            "})()",
        );
        checkCase(
            "e2e_document_collections",
            *passed,
            *failed,
            "getElementsByName-matches-name-literally",
            ok2,
        );
    }

    std.debug.print(
        "[e2e_document_collections] SUMMARY: {d}/{d} passed\n",
        .{ passed, passed + failed },
    );
    return failed == 0;
}
