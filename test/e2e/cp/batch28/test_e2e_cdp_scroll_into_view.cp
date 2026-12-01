import { CdpClient, checkCase, shouldRunCase } from "./batch28_helpers";

const PAGE =
    "<button id=top>Top</button><div style=\"height:3000px\"></div><button id=far>Far</button><div style=\"height:3000px\"></div>";

const BOXED =
    "<div id=box style=\"height:200px;overflow:auto\"><div style=\"height:400px\"></div><button id=inner>Inner</button></div>";

fn scrollIntoViewNode(client: *CdpClient, node_id: i64): bool {
    let buf: [64]u8 = undefined;
    const params = std.fmt.bufPrint(&buf, "{{\"nodeId\":{d}}}", .{node_id}) catch return false;
    const res = client.send("DOM.scrollIntoViewIfNeeded", params) catch return false;
    defer client.alloc.free(res);
    return std.mem.indexOf(u8, res, "\"error\"") == null;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_cdp_scroll_into_view] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "DOM.scrollIntoViewIfNeeded-centres-off-screen-node")) {
        let ok = client.setContent(PAGE);
        if (ok) {
            if (root_id := client.getDocumentRootId()) {
                const top_id = client.querySelector(root_id, "#top") orelse 0;
                const far_id = client.querySelector(root_id, "#far") orelse 0;
                ok = top_id > 0 && far_id > 0;
                if (ok) {
                    ok = scrollIntoViewNode(*client, top_id);
                }
                if (ok) {
                    ok = client.evalTrue("window.scrollY === 0");
                }
                if (ok) {
                    ok = scrollIntoViewNode(*client, far_id);
                }
                if (ok) {
                    ok = client.evalTrue(
                        "(() => {" ++
                        "  const el = document.getElementById('far');" ++
                        "  if (!el) return false;" ++
                        "  const r = el.getBoundingClientRect();" ++
                        "  const vp = window.innerHeight;" ++
                        "  return window.scrollY > 0 && r.top >= 0 && r.bottom <= vp && Math.abs((r.top + r.bottom) / 2 - vp / 2) < vp / 4;" ++
                        "})()",
                    );
                }
                if (ok) {
                    // Invalid nodeId should return an error
                    ok = !scrollIntoViewNode(*client, 987654);
                }
            } else {
                ok = false;
            }
        }
        checkCase(
            "e2e_cdp_scroll_into_view",
            *passed,
            *failed,
            "DOM.scrollIntoViewIfNeeded-centres-off-screen-node",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "ElementHandle.scrollIntoView-brings-node-into-viewport")) {
        let ok = client.setContent(PAGE);
        if (ok) {
            ok = client.evalTrue(
                "new Promise((resolve) => {" ++
                "  const el = document.getElementById('far');" ++
                "  if (!el) return resolve(false);" ++
                "  const io = new IntersectionObserver((entries) => {" ++
                "    io.disconnect();" ++
                "    resolve(entries.length > 0 && entries[0].isIntersecting === false);" ++
                "  });" ++
                "  io.observe(el);" ++
                "})",
            );
        }
        if (ok) {
            if (root_id := client.getDocumentRootId()) {
                const far_id = client.querySelector(root_id, "#far") orelse 0;
                ok = far_id > 0 && scrollIntoViewNode(*client, far_id);
            } else {
                ok = false;
            }
        }
        if (ok) {
            ok = client.evalTrue(
                "new Promise((resolve) => {" ++
                "  const el = document.getElementById('far');" ++
                "  if (!el) return resolve(false);" ++
                "  const io = new IntersectionObserver((entries) => {" ++
                "    io.disconnect();" ++
                "    resolve(entries.length > 0 && entries[0].isIntersecting === true);" ++
                "  });" ++
                "  io.observe(el);" ++
                "})",
            );
        }
        checkCase(
            "e2e_cdp_scroll_into_view",
            *passed,
            *failed,
            "ElementHandle.scrollIntoView-brings-node-into-viewport",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "DOM.scrollIntoViewIfNeeded-scrolls-container-hidden-node")) {
        let ok = client.setContent(BOXED);
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const box = document.getElementById('box');" ++
                "  const inner = document.getElementById('inner');" ++
                "  if (!box || !inner) return false;" ++
                "  const b = box.getBoundingClientRect();" ++
                "  const r = inner.getBoundingClientRect();" ++
                "  const inBox = r.top >= b.top && r.bottom <= b.top + box.clientHeight;" ++
                "  const inWindow = r.top >= 0 && r.bottom <= window.innerHeight;" ++
                "  return box.scrollTop === 0 && inBox === false && inWindow === true;" ++
                "})()",
            );
        }
        if (ok) {
            if (root_id := client.getDocumentRootId()) {
                const inner_id = client.querySelector(root_id, "#inner") orelse 0;
                ok = inner_id > 0 && scrollIntoViewNode(*client, inner_id);
            } else {
                ok = false;
            }
        }
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const box = document.getElementById('box');" ++
                "  const inner = document.getElementById('inner');" ++
                "  if (!box || !inner) return false;" ++
                "  const b = box.getBoundingClientRect();" ++
                "  const r = inner.getBoundingClientRect();" ++
                "  const inBox = r.top >= b.top && r.bottom <= b.top + box.clientHeight;" ++
                "  return box.scrollTop > 0 && inBox === true;" ++
                "})()",
            );
        }
        if (ok) {
            ok = client.evalTrue(
                "new Promise((resolve) => {" ++
                "  const el = document.getElementById('inner');" ++
                "  if (!el) return resolve(false);" ++
                "  const io = new IntersectionObserver((entries) => {" ++
                "    io.disconnect();" ++
                "    resolve(entries.length > 0 && entries[0].isIntersecting === true);" ++
                "  });" ++
                "  io.observe(el);" ++
                "})",
            );
        }
        checkCase(
            "e2e_cdp_scroll_into_view",
            *passed,
            *failed,
            "DOM.scrollIntoViewIfNeeded-scrolls-container-hidden-node",
            ok,
        );
    }

    std.debug.print("[e2e_cdp_scroll_into_view] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
