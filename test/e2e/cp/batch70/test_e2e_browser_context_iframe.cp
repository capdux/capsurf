import {
    CdpClient,
    checkCase,
    nowMs,
    shouldRunCase,
    sleepMs,
} from "./batch70_helpers";

const FRAME_ORIGIN: []const u8 = "https://ks-other.invalid";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_browser_context_iframe] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const case_name = "an out-of-process iframe uses its browser context's cookies";
    if (shouldRunCase(case_filter, case_name)) {
        let ok = false;
        const ctx_id = client.createBrowserContext() catch "";
        if (ctx_id.len > 0) {
            defer alloc.free(ctx_id);
            if (ts := client.createTargetInContext(ctx_id) catch null) {
                const sid = ts.sessionId();
                const set_params = std.fmt.allocPrint(
                    alloc,
                    "{{\"browserContextId\":\"{s}\",\"cookies\":[{{\"name\":\"who\",\"value\":\"context\",\"domain\":\"ks-other.invalid\",\"path\":\"/\",\"secure\":true,\"sameSite\":\"None\"}}]}}",
                    .{ctx_id},
                ) catch "";
                let cookie_ok = false;
                if (set_params.len > 0) {
                    defer alloc.free(set_params);
                    const sr = client.sendWithSession(sid, "Storage.setCookies", set_params) catch "";
                    if (sr.len > 0) {
                        cookie_ok = std.mem.indexOf(u8, sr, "\"error\"") == null;
                        alloc.free(sr);
                    }
                }

                const rt = client.sendWithSession(sid, "Runtime.enable", "{}") catch "";
                if (rt.len > 0) alloc.free(rt);

                if (cookie_ok && rt.len > 0 && client.gotoLoadOn(sid, "https://ks.invalid/__fixtures/lifecycle.html", 30_000)) {
                    const ins = client.evaluateOn(
                        sid,
                        "(() => {" ++
                        "  const f = document.createElement('iframe');" ++
                        "  f.src = 'https://ks-other.invalid/__fixtures/lifecycle.html';" ++
                        "  document.body.appendChild(f);" ++
                        "  return true;" ++
                        "})()",
                    ) catch "";
                    let ins_ok = false;
                    if (ins.len > 0) {
                        ins_ok = std.mem.indexOf(u8, ins, "\"value\":true") != null;
                        alloc.free(ins);
                    }

                    if (ins_ok) {
                        let ctx_num: i64? = null;
                        const t0 = nowMs();
                        while ((nowMs() - t0) < 15_000) {
                            if (cid := client.findContextIdByOrigin(FRAME_ORIGIN)) {
                                ctx_num = cid;
                                break;
                            }
                            const probe = client.evaluateOn(sid, "1") catch "";
                            if (probe.len > 0) alloc.free(probe);
                            sleepMs(20);
                        }

                        if (cid := ctx_num) {
                            const r = client.evaluateInContext(
                                sid,
                                cid,
                                "fetch('/__fixtures/echo-headers.json', { credentials: 'include' }).then((r) => r.json()).then((h) => h.cookie ?? '')",
                            ) catch "";
                            if (r.len > 0) {
                                defer alloc.free(r);
                                ok = std.mem.indexOf(u8, r, "\"value\":\"who=context\"") != null;
                            }
                        }
                    }
                }
            }
            * = client.disposeBrowserContext(ctx_id);
        }
        checkCase("e2e_browser_context_iframe", *passed, *failed, case_name, ok);
    }

    std.debug.print("[e2e_browser_context_iframe] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
