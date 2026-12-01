import { CdpClient, checkCase, shouldRunCase } from "./batch7_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_document_node_members] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: a created document has Node's root, connected and normalize members
    if (shouldRunCase(case_filter, "document-node-members")) {
        const html =
            "<script>" ++
            "  (function () {" ++
            "    var doc = document.implementation.createHTMLDocument(\"t\");" ++
            "    doc.body.appendChild(doc.createTextNode(\"a\"));" ++
            "    doc.body.appendChild(doc.createTextNode(\"b\"));" ++
            "    doc.normalize();" ++
            "    var bare = new Document();" ++
            "    globalThis.__nodeReport = JSON.stringify({" ++
            "      root: [doc.getRootNode() === doc, bare.getRootNode({ composed: true }) === bare]," ++
            "      connected: [doc.isConnected, bare.isConnected]," ++
            "      normalized: [doc.body.childNodes.length, doc.body.textContent]," ++
            "    });" ++
            "  })();" ++
            "</script>";

        let ok1 = false;
        if (client.setContent(html)) {
            ok1 = client.evalTrue(
                "(() => {" ++
                "  const r = JSON.parse(globalThis.__nodeReport);" ++
                "  return r.root[0] === true && r.root[1] === true" ++
                "    && r.connected[0] === true && r.connected[1] === true" ++
                "    && r.normalized[0] === 1 && r.normalized[1] === 'ab';" ++
                "})()",
            );
        }
        checkCase(
            "e2e_document_node_members",
            *passed,
            *failed,
            "document-node-members",
            ok1,
        );
    }

    std.debug.print(
        "[e2e_document_node_members] SUMMARY: {d}/{d} passed\n",
        .{ passed, passed + failed },
    );
    return failed == 0;
}
