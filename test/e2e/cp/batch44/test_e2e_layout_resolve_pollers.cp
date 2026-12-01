import {
    CdpClient,
    checkCase,
    extractJsonI64,
    shouldRunCase,
    sleepMs,
} from "./batch44_helpers";

struct ResolveCounts {
    mutation: i64,
    animation: i64,
}

fn getResolveCounts(client: *CdpClient): ResolveCounts? {
    let params_buf: [256]u8 = undefined;
    const params = std.fmt.bufPrint(
        &params_buf,
        "{{\"targetId\":\"{s}\"}}",
        .{client.targetId()},
    ) catch return null;
    const res = client.send("Kitesurf.getMemoryStats", params) catch return null;
    defer client.alloc.free(res);
    if (std.mem.indexOf(u8, res, "\"layout\"") == null) return null;
    const mut_res = extractJsonI64(res, "mutationResolves") orelse return null;
    const anim_res = extractJsonI64(res, "animationResolves") orelse return null;
    return ResolveCounts{ mutation: mut_res, animation: anim_res };
}

fn resolvesOver(client: *CdpClient, ms: u32): i64? {
    const before = getResolveCounts(client) orelse return null;
    sleepMs(ms);
    const after = getResolveCounts(client) orelse return null;
    return (after.mutation - before.mutation) + (after.animation - before.animation);
}

const SPIN: []const u8 =
    "@keyframes spin { from { transform: rotate(0deg) } to { transform: rotate(360deg) } } " ++
    "#spin { width: 20px; height: 20px; animation: spin 400ms linear infinite }";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    const suite = "layout_resolve_pollers";
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let client = CdpClient.launch(alloc, port, dir) catch {
        std.debug.print("[{s}] FAIL: launch\n", .{suite});
        return false;
    };
    defer client.deinit();
    defer client.close();

    let passed: u32 = 0;
    let failed: u32 = 0;

    const c1 = "a page that mutates nonstop does not pull the animation drain to frame rate";
    if (shouldRunCase(case_filter, c1)) {
        * = client.navigate("about:blank");
        const html1 =
            "<style>" ++ SPIN ++ "</style><div id=\"spin\"></div><div id=\"out\"></div><script>" ++
            "globalThis.__iterations = 0;" ++
            "document.addEventListener('animationiteration', () => { globalThis.__iterations++; });" ++
            "let n = 0;" ++
            "setInterval(() => { document.getElementById('out').setAttribute('data-n', String(n++)); }, 8);" ++
            "</script>";
        let ok = client.setContent(html1);
        if (ok) {
            sleepMs(300);
            if (iter_before := client.evalI64("globalThis.__iterations")) {
                if (resolves := resolvesOver(*client, 1500)) {
                    if (iter_after := client.evalI64("globalThis.__iterations")) {
                        ok = resolves < 45 && (iter_after - iter_before) >= 2;
                    } else {
                        ok = false;
                    }
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        checkCase(suite, *passed, *failed, c1, ok);
    }

    const c2 = "the ResizeObserver poll reads a clean layout without resolving";
    if (shouldRunCase(case_filter, c2)) {
        * = client.navigate("about:blank");
        const html2 =
            "<style>" ++ SPIN ++ " #box { width: 100px; height: 50px }</style>" ++
            "<div id=\"spin\"></div><div id=\"box\"></div><script>" ++
            "globalThis.__entries = 0;" ++
            "new ResizeObserver(() => { globalThis.__entries++; }).observe(document.getElementById('box'));" ++
            "</script>";
        let ok = client.setContent(html2);
        if (ok) {
            sleepMs(300);
            if (resolves := resolvesOver(*client, 2000)) {
                if (entries := client.evalI64("globalThis.__entries")) {
                    ok = resolves <= 4 && entries == 1;
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        checkCase(suite, *passed, *failed, c2, ok);
    }

    const c3 = "a ResizeObserver still sees a size that only an animation changes";
    if (shouldRunCase(case_filter, c3)) {
        * = client.navigate("about:blank");
        const html3 =
            "<style>" ++
            "@keyframes grow { from { width: 100px } to { width: 300px } } " ++
            "#box { height: 20px; animation: grow 2s linear infinite alternate }" ++
            "</style><div id=\"box\"></div><script>" ++
            "globalThis.__widths = [];" ++
            "new ResizeObserver((entries) => {" ++
            "  for (const e of entries) globalThis.__widths.push(Math.round(e.contentRect.width));" ++
            "}).observe(document.getElementById('box'));" ++
            "</script>";
        let ok = client.setContent(html3);
        if (ok) {
            ok = client.waitForTrue("new Set(globalThis.__widths).size >= 3", 10000);
            if (ok) {
                ok = client.evalTrue(
                    "globalThis.__widths.length > 0 && globalThis.__widths.every((w) => w >= 100 && w <= 300)",
                );
            }
        }
        checkCase(suite, *passed, *failed, c3, ok);
    }

    std.debug.print("[{s}] SUMMARY: {d} passed, {d} failed\n", .{ suite, passed, failed });
    return failed == 0;
}
