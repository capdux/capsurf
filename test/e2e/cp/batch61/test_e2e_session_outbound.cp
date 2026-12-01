import { CdpClient, checkCase, shouldRunCase } from "./batch61_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_session_outbound] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    let page_buf: [128]u8 = undefined;
    const page_url = std.fmt.bufPrint(&page_buf, "http://127.0.0.1:{d}/__fixtures/xhr-boot.html", .{port}) catch "";
    if (page_url.len == 0) return false;

    if (shouldRunCase(case_filter, "a page fetch with a live signal still completes")) {
        const ok = client.gotoDomContentLoaded(page_url, 30000) && client.evalTrue(
            "(async () => {" ++
            "  const ctrl = new AbortController();" ++
            "  const res = await fetch('/__fixtures/slow-red.png?ms=0', { signal: ctrl.signal });" ++
            "  const bytes = (await res.arrayBuffer()).byteLength;" ++
            "  return res.status === 200 && bytes > 0;" ++
            "})()",
        );
        checkCase(
            "e2e_session_outbound",
            *passed,
            *failed,
            "a page fetch with a live signal still completes",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "aborting a page fetch mid-flight rejects with AbortError")) {
        const ok = client.gotoDomContentLoaded(page_url, 30000) && client.evalTrue(
            "(async () => {" ++
            "  const ctrl = new AbortController();" ++
            "  const p = fetch('/__fixtures/slow-headers-red.png?ms=5000', { signal: ctrl.signal });" ++
            "  setTimeout(() => ctrl.abort(), 50);" ++
            "  try { await p; return false; } catch (e) { return !!(e && e.name === 'AbortError'); }" ++
            "})()",
        );
        checkCase(
            "e2e_session_outbound",
            *passed,
            *failed,
            "aborting a page fetch mid-flight rejects with AbortError",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a page fetch keeps Response.url")) {
        let js_buf: [512]u8 = undefined;
        const js = std.fmt.bufPrint(
            &js_buf,
            "(async () => {{ const res = await fetch('/__fixtures/slow-red.png?ms=0'); await res.arrayBuffer(); return res.url === 'http://127.0.0.1:{d}/__fixtures/slow-red.png?ms=0' && res.redirected === false; }})()",
            .{port},
        ) catch "";
        const ok = js.len > 0 && client.gotoDomContentLoaded(page_url, 30000) && client.evalTrue(js);
        checkCase(
            "e2e_session_outbound",
            *passed,
            *failed,
            "a page fetch keeps Response.url",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a data: fetch resolves without the gateway")) {
        const ok = client.gotoDomContentLoaded(page_url, 30000) && client.evalTrue(
            "(async () => {" ++
            "  const res = await fetch('data:text/plain,hello');" ++
            "  return (await res.text()) === 'hello';" ++
            "})()",
        );
        checkCase(
            "e2e_session_outbound",
            *passed,
            *failed,
            "a data: fetch resolves without the gateway",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a page POST keeps its Content-Length")) {
        const ok = client.gotoDomContentLoaded(page_url, 30000) && client.evalTrue(
            "(async () => {" ++
            "  const res = await fetch('/__fixtures/echo-headers.json', {" ++
            "    method: 'POST'," ++
            "    body: \"Request's body\"," ++
            "  });" ++
            "  const j = await res.json();" ++
            "  return (j['content-length'] ?? null) === '14';" ++
            "})()",
        );
        checkCase(
            "e2e_session_outbound",
            *passed,
            *failed,
            "a page POST keeps its Content-Length",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "the cache mode reaches the origin as headers")) {
        const ok = client.gotoDomContentLoaded(page_url, 30000) && client.evalTrue(
            "(async () => {" ++
            "  const echo = async (cache) => {" ++
            "    const res = await fetch('/__fixtures/echo-headers.json', { cache });" ++
            "    const h = await res.json();" ++
            "    return [h['cache-control'] ?? null, h['pragma'] ?? null];" ++
            "  };" ++
            "  const got = { noStore: await echo('no-store'), noCache: await echo('no-cache') };" ++
            "  return JSON.stringify(got) === JSON.stringify({ noStore: ['no-cache', 'no-cache'], noCache: ['max-age=0', null] });" ++
            "})()",
        );
        checkCase(
            "e2e_session_outbound",
            *passed,
            *failed,
            "the cache mode reaches the origin as headers",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a fetched Response has immutable headers and no url fragment")) {
        let js_buf: [512]u8 = undefined;
        const js = std.fmt.bufPrint(
            &js_buf,
            "(async () => {{ const res = await fetch('/__fixtures/slow-red.png?ms=0#frag'); await res.arrayBuffer(); let append; try {{ res.headers.append('x-page', '1'); append = 'allowed'; }} catch (e) {{ append = e && e.name; }} return res.url === 'http://127.0.0.1:{d}/__fixtures/slow-red.png?ms=0' && append === 'TypeError'; }})()",
            .{port},
        ) catch "";
        const ok = js.len > 0 && client.gotoDomContentLoaded(page_url, 30000) && client.evalTrue(js);
        checkCase(
            "e2e_session_outbound",
            *passed,
            *failed,
            "a fetched Response has immutable headers and no url fragment",
            ok,
        );
    }

    std.debug.print("[e2e_session_outbound] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
