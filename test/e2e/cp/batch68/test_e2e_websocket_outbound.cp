import { CdpClient, checkCase, shouldRunCase } from "./batch68_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_websocket_outbound] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a-websocket-resource-type-filter-blocks-the-pages-sockets")) {
        const nav_ok = client.gotoLoad("https://ks.invalid/__fixtures/lifecycle.html", 15000);
        const open_echo =
            "new Promise((resolve) => {" ++
            "  const ws = new WebSocket('wss://ks.invalid/__fixtures/ws-echo');" ++
            "  ws.onmessage = (e) => { resolve(String(e.data)); ws.close(); };" ++
            "  ws.onopen = () => ws.send('ping');" ++
            "  ws.onerror = () => resolve('error');" ++
            "  setTimeout(() => resolve('timeout'), 10000);" ++
            "})";
        const before_ok = nav_ok && client.evalContains(open_echo, "\"value\":\"echo:ping\"");

        let filter_ok = false;
        if (before_ok) {
            const fres = client.send(
                "Kitesurf.setOutboundFilters",
                "{\"rejectResourceTypes\":[\"websocket\"]}",
            ) catch "";
            if (fres.len > 0) {
                filter_ok = std.mem.indexOf(u8, fres, "\"error\"") == null;
                alloc.free(fres);
            }
        }

        const blocked_ok = filter_ok && client.evalContains(open_echo, "\"value\":\"error\"");

        const reset_res = client.send(
            "Kitesurf.setOutboundFilters",
            "{\"rejectResourceTypes\":[]}",
        ) catch "";
        if (reset_res.len > 0) alloc.free(reset_res);

        checkCase(
            "e2e_websocket_outbound",
            *passed,
            *failed,
            "a-websocket-resource-type-filter-blocks-the-pages-sockets",
            before_ok && blocked_ok,
        );
    }

    if (shouldRunCase(case_filter, "a-websocket-handshake-always-carries-the-documents-origin-and-a-user-agent")) {
        const nav_ok = client.gotoLoad("https://ks.invalid/__fixtures/lifecycle.html", 15000);
        const hs_ok = nav_ok && client.evalTrue(
            "(async () => {" ++
            "  const raw = await new Promise((resolve) => {" ++
            "    const ws = new WebSocket('wss://ks.invalid/__fixtures/ws-handshake');" ++
            "    ws.onmessage = (e) => { resolve(String(e.data)); ws.close(); };" ++
            "    ws.onopen = () => ws.send('ping');" ++
            "    ws.onerror = () => resolve('error');" ++
            "    setTimeout(() => resolve('timeout'), 10000);" ++
            "  });" ++
            "  try {" ++
            "    const d = JSON.parse(raw);" ++
            "    return d.origin === 'https://ks.invalid' && typeof d.userAgent === 'string';" ++
            "  } catch (_) { return false; }" ++
            "})()",
        );

        const forged_ok = hs_ok && client.evalTrue(
            "(async () => {" ++
            "  const platformFetch = Object.getPrototypeOf(globalThis).fetch;" ++
            "  if (typeof platformFetch !== 'function') return false;" ++
            "  const resp = await platformFetch.call(globalThis, 'https://ks.invalid/__fixtures/ws-handshake', {" ++
            "    headers: { Upgrade: 'websocket', 'x-kitesurf-page-origin': 'null' }," ++
            "  });" ++
            "  const ws = resp.webSocket;" ++
            "  if (!ws) return false;" ++
            "  const raw = await new Promise((resolve) => {" ++
            "    ws.addEventListener('message', (e) => resolve(String(e.data)));" ++
            "    ws.accept();" ++
            "  });" ++
            "  try {" ++
            "    const d = JSON.parse(String(raw));" ++
            "    return d.origin === 'https://ks.invalid' && typeof d.userAgent === 'string';" ++
            "  } catch (_) { return false; }" ++
            "})()",
        );

        checkCase(
            "e2e_websocket_outbound",
            *passed,
            *failed,
            "a-websocket-handshake-always-carries-the-documents-origin-and-a-user-agent",
            forged_ok,
        );
    }

    std.debug.print("[e2e_websocket_outbound] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
