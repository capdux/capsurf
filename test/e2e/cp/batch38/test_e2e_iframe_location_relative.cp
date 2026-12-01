import { CdpClient, checkCase, shouldRunCase } from "./batch38_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_iframe_location_relative] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a relative location write on an about:blank iframe navigates the frame")) {
        const nav_ok = client.gotoLoad("https://ks.invalid/__fixtures/iframe-host.html", 30_000);
        const ok = nav_ok && client.evalTrue(
            "new Promise((resolve, reject) => {" ++
            "  const frame = document.createElement('iframe');" ++
            "  document.body.appendChild(frame);" ++
            "  const frameWindow = frame.contentWindow;" ++
            "  if (!frameWindow) { reject(new Error('about:blank iframe has no window')); return; }" ++
            "  frame.onload = () => {" ++
            "    resolve((frame.contentDocument?.getElementById('hdr')?.textContent ?? null) === 'Child heading');" ++
            "  };" ++
            "  frameWindow.location.replace('/__fixtures/iframe-child.html');" ++
            "})",
        );
        checkCase(
            "e2e_iframe_location_relative",
            *passed,
            *failed,
            "a relative location write on an about:blank iframe navigates the frame",
            ok,
        );
    }

    std.debug.print("[e2e_iframe_location_relative] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
