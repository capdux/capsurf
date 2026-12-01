import { CdpClient, checkCase, shouldRunCase } from "./batch2_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_attributes_namednodemap] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: el.attributes is a live NamedNodeMap across mutations
    if (shouldRunCase(case_filter, "attributes-live-namednodemap-mutations")) {
        let ok1 = false;
        const markup =
            "<div id=\"t\" class=\"c\" data-x=\"1\">x</div>" ++
            "<script>" ++
            "  const el = document.getElementById(\"t\");" ++
            "  const out = {};" ++
            "  const attrs = el.attributes;" ++
            "  out.initial = Array.prototype.map.call(attrs, (a) => a.name);" ++
            "  out.initialLength = attrs.length;" ++
            "  el.removeAttribute(\"id\");" ++
            "  out.afterRemoveLength = attrs.length;" ++
            "  out.afterRemoveFirst = attrs[0] && attrs[0].name;" ++
            "  out.afterRemoveGetNamed = attrs.getNamedItem(\"id\");" ++
            "  out.afterRemoveItem = Array.prototype.map.call(attrs, (a) => a.name);" ++
            "  el.setAttribute(\"data-y\", \"z\");" ++
            "  out.afterAddLength = attrs.length;" ++
            "  out.afterAddGetNamed = attrs.getNamedItem(\"data-y\") && attrs.getNamedItem(\"data-y\").value;" ++
            "  out.afterAddKeys = Object.keys(attrs).length;" ++
            "  let iterations = 0;" ++
            "  out.drainError = null;" ++
            "  try {" ++
            "    while (attrs.length) {" ++
            "      if (++iterations > 20) break;" ++
            "      el.removeAttributeNode(attrs[0]);" ++
            "    }" ++
            "  } catch (e) {" ++
            "    out.drainError = String(e && e.name);" ++
            "  }" ++
            "  out.drainIterations = iterations;" ++
            "  out.remaining = attrs.length;" ++
            "  out.elementAttrNames = Array.prototype.map.call(el.attributes, (a) => a.name);" ++
            "  window.__out = out;" ++
            "</script>";

        if (client.setContent(markup)) {
            ok1 = client.evalTrue(
                "(() => {" ++
                "  const r = window.__out;" ++
                "  return r" ++
                "    && JSON.stringify(r.initial) === '[\"id\",\"class\",\"data-x\"]'" ++
                "    && r.initialLength === 3" ++
                "    && r.afterRemoveLength === 2" ++
                "    && r.afterRemoveFirst === 'class'" ++
                "    && r.afterRemoveGetNamed === null" ++
                "    && JSON.stringify(r.afterRemoveItem) === '[\"class\",\"data-x\"]'" ++
                "    && r.afterAddLength === 3" ++
                "    && r.afterAddGetNamed === 'z'" ++
                "    && r.afterAddKeys === 3" ++
                "    && r.drainError === null" ++
                "    && r.drainIterations === 3" ++
                "    && r.remaining === 0" ++
                "    && JSON.stringify(r.elementAttrNames) === '[]';" ++
                "})()",
            );
        }
        checkCase("e2e_attributes_namednodemap", *passed, *failed, "attributes-live-namednodemap-mutations", ok1);
    }

    std.debug.print("[e2e_attributes_namednodemap] SUMMARY: {d}/{d} passed\n", .{ passed, passed + failed });
    return failed == 0;
}
