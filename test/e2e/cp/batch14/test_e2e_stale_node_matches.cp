import { CdpClient, checkCase, shouldRunCase } from "./batch14_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_stale_node_matches] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "matches-closest-on-dropped-node-no-throw")) {
        const set_ok = client.setContent("<div id=\"host\"><a id=\"link\" href=\"/x\">x</a></div>");
        const ok1 = set_ok && client.evalTrue(
            "(() => {" ++
            "  const link = document.getElementById('link');" ++
            "  const host = document.getElementById('host');" ++
            "  const before = link.matches('a');" ++
            "  host.innerHTML = '<span>replaced</span>';" ++
            "  const out = { before };" ++
            "  try {" ++
            "    out.matchesTag = link.matches('actions-caches-filter');" ++
            "    out.closest = link.closest('div');" ++
            "  } catch (e) {" ++
            "    out.threw = String(e);" ++
            "  }" ++
            "  try {" ++
            "    link.matches('');" ++
            "    out.invalidThrew = false;" ++
            "  } catch (e) {" ++
            "    out.invalidThrew = e && e.name === 'SyntaxError';" ++
            "  }" ++
            "  return out.before === true" ++
            "    && out.threw === undefined" ++
            "    && out.matchesTag === false" ++
            "    && out.closest === null" ++
            "    && out.invalidThrew === true;" ++
            "})()",
        );
        checkCase(
            "e2e_stale_node_matches",
            *passed,
            *failed,
            "matches-closest-on-dropped-node-no-throw",
            ok1,
        );
    }

    if (shouldRunCase(case_filter, "querySelectorAll-on-mutation-observer-removed-node")) {
        const set_ok = client.setContent("<div id=\"host\"><a id=\"link\" href=\"/x\"><b>x</b></a></div>");
        const ok2 = set_ok && client.evalTrue(
            "(async () => {" ++
            "  const host = document.getElementById('host');" ++
            "  const out = {};" ++
            "  const done = new Promise((resolve) => {" ++
            "    new MutationObserver((records, mo) => {" ++
            "      mo.disconnect();" ++
            "      for (const r of records) {" ++
            "        for (const n of r.removedNodes) {" ++
            "          if (n.nodeType !== 1) continue;" ++
            "          try {" ++
            "            out.count = n.querySelectorAll('*').length;" ++
            "            out.selfMatch = n.querySelectorAll('a').length;" ++
            "          } catch (e) {" ++
            "            out.threw = String(e);" ++
            "          }" ++
            "          try {" ++
            "            n.querySelectorAll('');" ++
            "            out.invalidThrew = false;" ++
            "          } catch (e) {" ++
            "            out.invalidThrew = e && e.name === 'SyntaxError';" ++
            "          }" ++
            "        }" ++
            "      }" ++
            "      resolve();" ++
            "    }).observe(host, { childList: true });" ++
            "  });" ++
            "  host.innerHTML = '<span>replaced</span>';" ++
            "  await done;" ++
            "  return out.threw === undefined" ++
            "    && typeof out.count === 'number'" ++
            "    && out.invalidThrew === true;" ++
            "})()",
        );
        checkCase(
            "e2e_stale_node_matches",
            *passed,
            *failed,
            "querySelectorAll-on-mutation-observer-removed-node",
            ok2,
        );
    }

    std.debug.print("[e2e_stale_node_matches] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
