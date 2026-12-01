import { CdpClient, checkCase, shouldRunCase, sleepMs } from "./batch79_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_fragment_initial_load] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "an-initial-url-fragment-scrolls-its-target-into-view")) {
        const url =
            "data:text/html;charset=utf-8," ++
            "%3C!doctype%20html%3E%3Chtml%3E%3Cbody%3E%0A" ++
            "%3Cdiv%20style%3D%22height%3A2000px%22%3E%3C%2Fdiv%3E%0A" ++
            "%3Cdiv%20id%3D%22target%22%20style%3D%22height%3A100px%22%3Etarget%3C%2Fdiv%3E%0A" ++
            "%3C%2Fbody%3E%3C%2Fhtml%3E#target";
        const nav_ok = client.gotoLoad(url, 30_000);
        sleepMs(300);
        const ok = nav_ok && client.evalTrue(
            "(() => {" ++
            "  const target = document.getElementById('target');" ++
            "  const top = target ? target.getBoundingClientRect().top : -1;" ++
            "  return location.hash === '#target'" ++
            "    && window.scrollY > 0" ++
            "    && top >= 0" ++
            "    && top < 900;" ++
            "})()",
        );
        checkCase(
            "e2e_fragment_initial_load",
            *passed,
            *failed,
            "an-initial-url-fragment-scrolls-its-target-into-view",
            ok,
        );
    }

    std.debug.print("[e2e_fragment_initial_load] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
