import { CdpClient, checkCase, extractJsonI64, extractJsonString, nowMs, shouldRunCase, sleepMs } from "./batch57_helpers";

const PAGE_URL: []const u8 =
    "data:text/html;charset=utf-8,%3C!doctype%20html%3E%3Chtml%3E%3Chead%3E%3Cmeta%20charset%3D%22utf-8%22%3E%3Ctitle%3Erenderer%20laziness%3C%2Ftitle%3E%3Cstyle%3Ebody%7Bmargin%3A0%3Bfont-family%3Asans-serif%7Dh1%7Bcolor%3A%23204%3Bfont-size%3A24px%7D%3C%2Fstyle%3E%3C%2Fhead%3E%3Cbody%3E%3Ch1%20id%3D%22h%22%3Eno%20pixels%20wanted%3C%2Fh1%3E%3Cp%3Eplain%20content%3C%2Fp%3E%3C%2Fbody%3E%3C%2Fhtml%3E";

fn checkRendererInactive(client: *CdpClient): bool {
    const res = client.send("Kitesurf.getRendererInfo", "{}") catch return false;
    defer client.alloc.free(res);
    const active_false = std.mem.indexOf(u8, res, "\"active\":false") != null;
    const frames = extractJsonI64(res, "framesRendered") orelse -1;
    return active_false && frames == 0;
}

fn checkRendererActive(client: *CdpClient, min_frames: i64, exact: bool): bool {
    const res = client.send("Kitesurf.getRendererInfo", "{}") catch return false;
    defer client.alloc.free(res);
    const active_true = std.mem.indexOf(u8, res, "\"active\":true") != null;
    const frames = extractJsonI64(res, "framesRendered") orelse -1;
    if (!active_true) return false;
    if (exact) return frames == min_frames;
    return frames >= min_frames;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_renderer_laziness] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "no-renderer-isolate-for-an-html-content-session")) {
        let ok = client.gotoLoad(PAGE_URL, 25_000);
        if (ok) {
            const outer = client.send("DOM.getOuterHTML", "{\"nodeId\":0}") catch "";
            if (outer.len > 0) {
                defer alloc.free(outer);
                if (html := extractJsonString(outer, "outerHTML")) {
                    ok = std.mem.indexOf(u8, html, "no pixels wanted") != null;
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        ok = ok && checkRendererInactive(*client);
        checkCase(
            "e2e_renderer_laziness",
            *passed,
            *failed,
            "no-renderer-isolate-for-an-html-content-session",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "page-capturescreenshot-spins-the-renderer-up")) {
        let ok = client.resetTarget() && client.gotoLoad(PAGE_URL, 25_000);
        ok = ok && checkRendererInactive(*client);
        if (ok) {
            if (shot := client.captureScreenshotPng(alloc)) {
                defer alloc.free(shot);
                ok = shot.len > 0;
            } else {
                ok = false;
            }
        }
        ok = ok && checkRendererActive(*client, 1, true);
        checkCase(
            "e2e_renderer_laziness",
            *passed,
            *failed,
            "page-capturescreenshot-spins-the-renderer-up",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "page-printtopdf-spins-the-renderer-up")) {
        let ok = client.resetTarget() && client.gotoLoad(PAGE_URL, 25_000);
        ok = ok && checkRendererInactive(*client);
        if (ok) {
            const pdf = client.send("Page.printToPDF", "{}") catch "";
            if (pdf.len > 0) {
                defer alloc.free(pdf);
                if (data := extractJsonString(pdf, "data")) {
                    ok = data.len > 0;
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        ok = ok && checkRendererActive(*client, 0, false);
        checkCase(
            "e2e_renderer_laziness",
            *passed,
            *failed,
            "page-printtopdf-spins-the-renderer-up",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "page-startscreencast-spins-the-renderer-up")) {
        let ok = false;
        let frames: u32 = 0;
        if (sc_client := CdpClient.launchInitialTarget(alloc, port + 10, dir) catch null) {
            let c4 = sc_client;
            defer c4.deinit();
            defer c4.close();
            ok = c4.gotoLoad(PAGE_URL, 25_000) && checkRendererInactive(*c4);
            if (ok) {
                c4.clearEvents();
                const start_res = c4.send(
                    "Page.startScreencast",
                    "{\"format\":\"jpeg\",\"quality\":60,\"everyNthFrame\":1}",
                ) catch "";
                if (start_res.len > 0) {
                    alloc.free(start_res);
                } else {
                    ok = false;
                }
                if (ok) {
                    const t0 = nowMs();
                    while (frames == 0 && (nowMs() - t0) < 15_000) {
                        frames += c4.ackScreencastFrames();
                        if (frames > 0) break;
                        const probe = c4.evaluate("1") catch "";
                        if (probe.len > 0) alloc.free(probe);
                        frames += c4.ackScreencastFrames();
                        if (frames > 0) break;
                        sleepMs(30);
                    }
                    const stop_res = c4.send("Page.stopScreencast", "{}") catch "";
                    if (stop_res.len > 0) alloc.free(stop_res);
                }
            }
            ok = ok && frames > 0 && checkRendererActive(*c4, 1, false);
        }
        checkCase(
            "e2e_renderer_laziness",
            *passed,
            *failed,
            "page-startscreencast-spins-the-renderer-up",
            ok,
        );
    }

    std.debug.print("[e2e_renderer_laziness] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
