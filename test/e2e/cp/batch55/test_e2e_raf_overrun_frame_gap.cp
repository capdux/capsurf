import { CdpClient, checkCase, shouldRunCase, nowMs, sleepMs } from "./batch55_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launchInitialTarget(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_raf_overrun_frame_gap] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "an overrunning rAF frame waits a full frame before the next")) {
        const html =
            "<canvas id=\"c\" width=\"200\" height=\"100\"></canvas>" ++
            "<script>" ++
            "  window.__gaps = [];" ++
            "  let lastEnd = 0;" ++
            "  const ctx = document.getElementById(\"c\").getContext(\"2d\");" ++
            "  function frame() {" ++
            "    const start = Date.now();" ++
            "    if (lastEnd) window.__gaps.push(start - lastEnd);" ++
            "    while (Date.now() - start < 30) {}" ++
            "    ctx.fillStyle = window.__gaps.length % 2 ? \"#f00\" : \"#00f\";" ++
            "    ctx.fillRect(0, 0, 200, 100);" ++
            "    lastEnd = Date.now();" ++
            "    if (window.__gaps.length < 30) requestAnimationFrame(frame);" ++
            "  }" ++
            "  requestAnimationFrame(frame);" ++
            "</script>";

        let ok = false;
        const en_res = client.send("Page.enable", "{}") catch "";
        if (en_res.len > 0) alloc.free(en_res);
        if (client.setContent(html)) {
            client.clearEvents();
            const start_res = client.send("Page.startScreencast", "{\"format\":\"jpeg\",\"everyNthFrame\":1}") catch "";
            if (start_res.len > 0) alloc.free(start_res);

            let frames: u32 = 0;
            let done = false;
            const t0 = nowMs();
            while ((nowMs() - t0) < 20000) {
                frames += client.ackScreencastFrames();
                if (client.evalTrue("(window.__gaps || []).length >= 30")) {
                    done = true;
                    break;
                }
                sleepMs(30);
            }
            frames += client.ackScreencastFrames();

            const stop_res = client.send("Page.stopScreencast", "{}") catch "";
            if (stop_res.len > 0) alloc.free(stop_res);

            if (done && frames > 0) {
                ok = client.evalTrue("(window.__gaps || []).length >= 30 && Math.min(...window.__gaps) >= 15");
            }
        }

        checkCase(
            "e2e_raf_overrun_frame_gap",
            *passed,
            *failed,
            "an overrunning rAF frame waits a full frame before the next",
            ok,
        );
    }

    std.debug.print("[e2e_raf_overrun_frame_gap] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
