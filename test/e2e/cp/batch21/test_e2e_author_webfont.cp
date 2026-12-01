import {
    CdpClient,
    checkCase,
    shouldRunCase,
    sleepMs,
    extractJsonString,
    decodePngBboxInRange,
} from "./batch21_helpers";

const FIXTURE_URL = "https://ks.invalid/__fixtures/webfont.html";

struct WebfontBounds {
    wf_top: i32,
    wf_bottom: i32,
    wfpct_top: i32,
    wfpct_bottom: i32,
}

fn settleAndMeasure(client: *CdpClient): (WebfontBounds)? {
    if (!client.waitForTitle("FONTSETTLED", 20000)) return null;
    const res = client.evaluate(
        "(() => {" ++
        "  const r = (id) => document.getElementById(id).getBoundingClientRect();" ++
        "  const fb = r('fallback').width;" ++
        "  const wf = r('wf');" ++
        "  const wfdata = r('wfdata').width;" ++
        "  const wfpct = r('wfpct');" ++
        "  const vals = [fb, wf.width, wfdata, wfpct.width, wf.top, wf.bottom, wfpct.top, wfpct.bottom];" ++
        "  if (!vals.every((v) => typeof v === 'number' && Number.isFinite(v))) return 'bad_num';" ++
        "  if (!(wf.width > fb * 1.1)) return 'bad_wf_width';" ++
        "  if (wfdata !== wf.width) return 'bad_wfdata';" ++
        "  if (wfpct.width !== wf.width) return 'bad_wfpct';" ++
        "  return 'ok|' + Math.floor(wf.top) + '|' + Math.ceil(wf.bottom) + '|' + Math.floor(wfpct.top) + '|' + Math.ceil(wfpct.bottom);" ++
        "})()",
    ) catch return null;
    defer client.alloc.free(res);

    const val = extractJsonString(res, "value") orelse return null;
    if (!std.mem.startsWith(u8, val, "ok|")) return null;

    let it = std.mem.splitScalar(u8, val["ok|".len..], '|');
    const s1 = it.next() orelse return null;
    const s2 = it.next() orelse return null;
    const s3 = it.next() orelse return null;
    const s4 = it.next() orelse return null;

    return WebfontBounds{
        wf_top: std.fmt.parseInt(i32, s1, 10) catch return null,
        wf_bottom: std.fmt.parseInt(i32, s2, 10) catch return null,
        wfpct_top: std.fmt.parseInt(i32, s3, 10) catch return null,
        wfpct_bottom: std.fmt.parseInt(i32, s4, 10) catch return null,
    };
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    if (shouldRunCase(case_filter, "author webfonts shape and paint on a paint session")) {
        let ok = false;
        if (client := CdpClient.launch(alloc, port, dir) catch |e| {
            std.debug.print("[e2e_author_webfont] launch error: {any}\n", .{e});
            null
        }) {
            let c = client;
            defer c.deinit();
            defer c.close();
            if (c.setViewport(600, 300) && c.navigate(FIXTURE_URL)) {
                if (m := settleAndMeasure(*c)) {
                    sleepMs(300);
                    if (png := c.captureScreenshotPng(alloc)) {
                        defer alloc.free(png);
                        const red = decodePngBboxInRange(alloc, png, m.wf_top, m.wf_bottom, 0);
                        const green = decodePngBboxInRange(alloc, png, m.wfpct_top, m.wfpct_bottom, 1);
                        if (red != null && green != null) {
                            ok = red.?.w > 80 && green.?.w > 80;
                        }
                    }
                }
            }
        }
        checkCase(
            "e2e_author_webfont",
            *passed,
            *failed,
            "author webfonts shape and paint on a paint session",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "author webfonts shape identically on a pixel-free CDP session")) {
        let ok = false;
        if (client := CdpClient.launchSkipRaster(alloc, port, dir) catch |e| {
            std.debug.print("[e2e_author_webfont] launchSkipRaster error: {any}\n", .{e});
            null
        }) {
            let c = client;
            defer c.deinit();
            defer c.close();
            if (c.setViewport(600, 300) && c.navigate(FIXTURE_URL)) {
                ok = settleAndMeasure(*c) != null;
            }
        }
        checkCase(
            "e2e_author_webfont",
            *passed,
            *failed,
            "author webfonts shape identically on a pixel-free CDP session",
            ok,
        );
    }

    std.debug.print("[e2e_author_webfont] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
