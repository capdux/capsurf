import { CdpClient, checkCase, shouldRunCase } from "./batch17_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_prefixed_attribute_writes] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "writes-and-removals-by-name-update-parsed-xlink-href-in-place")) {
        const set_ok = client.setContent(
            "<svg xmlns:xlink=\"http://www.w3.org/1999/xlink\"><use id=\"u\" xlink:href=\"#a\"></use><use id=\"v\" xlink:href=\"#v\"></use></svg>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const XLINK = 'http://www.w3.org/1999/xlink';" ++
            "  const byId = (id) => {" ++
            "    const el = document.getElementById(id);" ++
            "    if (!el) throw new Error('missing #' + id);" ++
            "    return el;" ++
            "  };" ++
            "  const xlinkCount = (el) => el.getAttributeNames().filter((name) => name === 'xlink:href').length;" ++
            "  const u = byId('u');" ++
            "  const v = byId('v');" ++
            "  const out = [];" ++
            "  u.setAttribute('xlink:href', '#b');" ++
            "  out.push(u.getAttribute('xlink:href'), u.getAttributeNS(XLINK, 'href'));" ++
            "  u.setAttributeNS(XLINK, 'xlink:href', '#c');" ++
            "  out.push(u.getAttributeNS(XLINK, 'href'), u.getAttribute('xlink:href'), xlinkCount(u));" ++
            "  u.removeAttribute('xlink:href');" ++
            "  out.push(u.hasAttribute('xlink:href'), xlinkCount(u));" ++
            "  v.removeAttributeNS(XLINK, 'href');" ++
            "  out.push(v.hasAttribute('xlink:href'), xlinkCount(v));" ++
            "  return JSON.stringify(out) === JSON.stringify(['#b', '#b', '#c', '#c', 1, false, 0, false, 0]);" ++
            "})()",
        );
        checkCase(
            "e2e_prefixed_attribute_writes",
            *passed,
            *failed,
            "writes-and-removals-by-name-update-parsed-xlink-href-in-place",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "setattributens-in-another-namespace-adds-second-xlink-href")) {
        const set_ok = client.setContent(
            "<svg xmlns:xlink=\"http://www.w3.org/1999/xlink\"><use id=\"u\" xlink:href=\"#a\"></use></svg>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const XLINK = 'http://www.w3.org/1999/xlink';" ++
            "  const u = document.getElementById('u');" ++
            "  if (!u) return false;" ++
            "  u.setAttributeNS('urn:other', 'xlink:href', '#z');" ++
            "  const seen = [" ++
            "    u.getAttributeNS(XLINK, 'href')," ++
            "    u.getAttributeNS('urn:other', 'href')," ++
            "    u.getAttributeNames().filter((name) => name === 'xlink:href').length," ++
            "  ];" ++
            "  return JSON.stringify(seen) === JSON.stringify(['#a', '#z', 2]);" ++
            "})()",
        );
        checkCase(
            "e2e_prefixed_attribute_writes",
            *passed,
            *failed,
            "setattributens-in-another-namespace-adds-second-xlink-href",
            ok,
        );
    }

    std.debug.print("[e2e_prefixed_attribute_writes] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
