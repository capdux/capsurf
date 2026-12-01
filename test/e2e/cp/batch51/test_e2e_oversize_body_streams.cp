import {
    CdpClient,
    checkCase,
    shouldRunCase,
    extractJsonString,
    extractJsonStringUnescaped,
    sleepMs,
} from "./batch51_helpers";

const BIG_URL: []const u8 = "https://ks.invalid/__fixtures/chatty-json?bytes=900000&seed=7";
const SMALL_URL: []const u8 = "https://ks.invalid/__fixtures/chatty-json?bytes=4096&seed=8";

fn getRequestIdForUrl(client: *CdpClient, target_url: []const u8): ([]const u8)? {
    let i: usize = 0;
    while (i < 20) : (i += 1) {
        if (ev := client.findEvent("\"Network.responseReceived\"", target_url)) {
            if (rid := extractJsonString(ev, "requestId")) {
                return rid;
            }
        }
        const probe = client.evaluate("1") catch "";
        if (probe.len > 0) client.alloc.free(probe);
        sleepMs(50);
    }
    return null;
}

fn getBodyLen(client: *CdpClient, alloc: std.mem.Allocator, request_id: []const u8): usize? {
    let params_buf: [256]u8 = undefined;
    const params = std.fmt.bufPrint(&params_buf, "{{\"requestId\":\"{s}\"}}", .{request_id}) catch return null;
    const res = client.send("Network.getResponseBody", params) catch return null;
    defer alloc.free(res);
    if (std.mem.indexOf(u8, res, "\"error\"") != null) return null;
    const body = extractJsonStringUnescaped(alloc, res, "body") orelse return 0;
    defer alloc.free(body);
    return body.len;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_oversize_body_streams] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "an oversize text body streams through whole; a small one is still captured")) {
        let ok = false;
        const net_en = client.send("Network.enable", "{}") catch "";
        if (net_en.len > 0) alloc.free(net_en);

        if (net_en.len > 0 && client.gotoLoad("https://ks.invalid/__fixtures/lifecycle.html", 60_000)) {
            const big_ok = client.evalTrue(
                "(async () => {" ++
                "  const r = await fetch('" ++ BIG_URL ++ "');" ++
                "  const text = await r.text();" ++
                "  return r.status === 200" ++
                "    && text.length === 900000" ++
                "    && text.slice(0, 12) === '{\"seed\":7,\"f'" ++
                "    && text.slice(-2) === '\"}'" ++
                "    && JSON.parse(text).seed === 7;" ++
                "})()",
            );
            const small_ok = big_ok && client.evalTrue(
                "(async () => {" ++
                "  const r = await fetch('" ++ SMALL_URL ++ "');" ++
                "  const text = await r.text();" ++
                "  return text.length === 4096 && JSON.parse(text).seed === 8;" ++
                "})()",
            );

            if (small_ok) {
                if (small_rid := getRequestIdForUrl(*client, SMALL_URL)) {
                    if (big_rid := getRequestIdForUrl(*client, BIG_URL)) {
                        const small_len = getBodyLen(*client, alloc, small_rid) orelse 0;
                        const big_len = getBodyLen(*client, alloc, big_rid) orelse 999999;
                        ok = small_len == 4096 && big_len == 0;
                    }
                }
            }
        }

        checkCase(
            "e2e_oversize_body_streams",
            *passed,
            *failed,
            "an oversize text body streams through whole; a small one is still captured",
            ok,
        );
    }

    std.debug.print("[e2e_oversize_body_streams] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
