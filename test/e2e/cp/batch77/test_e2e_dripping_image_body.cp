import { CdpClient, checkCase, nowMs, shouldRunCase } from "./batch77_helpers";

fn checkDrippingImage(client: *CdpClient, file: []const u8): bool {
    const t0 = nowMs();
    let html_buf: [512]u8 = undefined;
    const html = std.fmt.bufPrint(
        &html_buf,
        "<!doctype html><title>t</title><p>text</p><img id=\"i\" src=\"https://ks-other.invalid/__fixtures/{s}?ms=45000\">",
        .{file},
    ) catch return false;

    if (!client.setContent(html)) return false;

    const settled_ok = client.evalTrue(
        "new Promise((r) => {" ++
        "  const i = document.getElementById('i');" ++
        "  if (i.complete) return r('complete');" ++
        "  i.onload = () => r('load');" ++
        "  i.onerror = () => r('error');" ++
        "}).then((v) => v === 'complete' || v === 'load' || v === 'error')",
    );
    const elapsed = nowMs() - t0;
    if (!settled_ok || elapsed >= 25_000) return false;

    const t1 = nowMs();
    const alive = client.evalContains("1 + 1", "\"value\":2");
    const alive_ms = nowMs() - t1;
    return alive && alive_ms < 3_000;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_dripping_image_body] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a dribbling image body is cut at the deadline and the page stays reachable")) {
        const ok = checkDrippingImage(*client, "dripping-red.png");
        checkCase(
            "e2e_dripping_image_body",
            *passed,
            *failed,
            "a dribbling image body is cut at the deadline and the page stays reachable",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a dribbling SVG image body is cut at the deadline too")) {
        const ok = checkDrippingImage(*client, "dripping-red.svg");
        checkCase(
            "e2e_dripping_image_body",
            *passed,
            *failed,
            "a dribbling SVG image body is cut at the deadline too",
            ok,
        );
    }

    std.debug.print("[e2e_dripping_image_body] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
