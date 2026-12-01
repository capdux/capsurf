import {
    CdpClient,
    checkCase,
    nowMs,
    shouldRunCase,
    sleepMs,
} from "./batch39_helpers";

const TOP: []const u8 = "https://ks.invalid/__fixtures/lifecycle.html";
const FRAME_ORIGIN: []const u8 = "https://ks-other.invalid";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_iframe_samesite] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const case_name = "a cross-site iframe's document request sends only SameSite=None cookies";
    if (shouldRunCase(case_filter, case_name)) {
        let ok = false;
        const cookies: [3][]const u8 = [
            "{\"name\":\"strict\",\"value\":\"1\",\"domain\":\"ks-other.invalid\",\"path\":\"/\",\"secure\":true,\"sameSite\":\"Strict\"}",
            "{\"name\":\"lax\",\"value\":\"1\",\"domain\":\"ks-other.invalid\",\"path\":\"/\",\"secure\":true,\"sameSite\":\"Lax\"}",
            "{\"name\":\"none\",\"value\":\"1\",\"domain\":\"ks-other.invalid\",\"path\":\"/\",\"secure\":true,\"sameSite\":\"None\"}",
        ];
        let cookie_ok = true;
        for (cparams of cookies) {
            const cr = client.send("Network.setCookie", cparams) catch "";
            if (cr.len == 0) {
                cookie_ok = false;
                break;
            }
            alloc.free(cr);
        }

        const rt = client.send("Runtime.enable", "{}") catch "";
        if (rt.len > 0) alloc.free(rt);

        if (cookie_ok && rt.len > 0 && client.gotoLoad(TOP, 30_000)) {
            const ins_ok = client.evalTrue(
                "(() => {" ++
                "  const f = document.createElement('iframe');" ++
                "  f.src = 'https://ks-other.invalid/__fixtures/echo-headers-frame.html';" ++
                "  document.body.appendChild(f);" ++
                "  return true;" ++
                "})()",
            );
            if (ins_ok) {
                let ctx_id: i64? = null;
                const t0 = nowMs();
                while ((nowMs() - t0) < 15_000) {
                    if (cid := client.findContextIdByOrigin(FRAME_ORIGIN)) {
                        ctx_id = cid;
                        break;
                    }
                    const probe = client.evaluate("1") catch "";
                    if (probe.len > 0) alloc.free(probe);
                    sleepMs(20);
                }

                if (cid := ctx_id) {
                    const t1 = nowMs();
                    let body_text_ready = false;
                    while ((nowMs() - t1) < 15_000) {
                        const r = client.evaluateInContext(
                            cid,
                            "(() => { const t = document.body ? document.body.textContent : ''; return t ? JSON.parse(t).cookie ?? '' : null; })()",
                        ) catch "";
                        if (r.len > 0) {
                            defer alloc.free(r);
                            if (std.mem.indexOf(u8, r, "\"value\":\"none=1\"") != null) {
                                ok = true;
                                body_text_ready = true;
                                break;
                            }
                            if (std.mem.indexOf(u8, r, "\"value\":\"") != null) {
                                body_text_ready = true;
                                break;
                            }
                        }
                        sleepMs(20);
                    }
                    * = body_text_ready;
                }
            }
        }
        checkCase("e2e_iframe_samesite", *passed, *failed, case_name, ok);
    }

    std.debug.print("[e2e_iframe_samesite] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
