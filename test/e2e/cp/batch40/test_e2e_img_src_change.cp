import { CdpClient, checkCase, shouldRunCase } from "./batch40_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_img_src_change] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const case_name = "a stale 404 does not swallow the next src's load event";
    if (shouldRunCase(case_filter, case_name)) {
        const nav_ok = client.gotoLoad("https://ks.invalid/__fixtures/xhr-boot.html", 30_000);
        const ok = nav_ok && client.evalTrue(
            "new Promise((resolve) => {" ++
            "  const img = document.createElement('img');" ++
            "  document.body.appendChild(img);" ++
            "  const events = [];" ++
            "  const done = () => resolve(" ++
            "    events.length === 1 && events[0] === 'load' && img.complete === true && img.naturalWidth > 0" ++
            "  );" ++
            "  img.onload = () => { events.push('load'); done(); };" ++
            "  img.onerror = () => { events.push('error'); };" ++
            "  img.src = '/__fixtures/no-such-image.png';" ++
            "  img.src = '/__fixtures/slow-headers-red.png?ms=300';" ++
            "  setTimeout(done, 5000);" ++
            "})",
        );
        checkCase("e2e_img_src_change", *passed, *failed, case_name, ok);
    }

    std.debug.print("[e2e_img_src_change] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
