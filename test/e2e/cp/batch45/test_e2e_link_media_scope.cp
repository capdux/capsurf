import { CdpClient, checkCase, shouldRunCase } from "./batch45_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_link_media_scope] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "<link media> scopes external stylesheets to the device")) {
        const nav_ok = client.gotoDomContentLoaded("https://ks.invalid/__fixtures/link-media.html", 30000);
        const ok = nav_ok && client.evalTrue(
            "(() => {" ++
            "  const el = document.getElementById('masthead');" ++
            "  if (!el) return false;" ++
            "  const cs = getComputedStyle(el);" ++
            "  return cs.display === 'block' && cs.backgroundColor === 'rgb(140, 45, 25)';" ++
            "})()",
        );
        checkCase(
            "e2e_link_media_scope",
            *passed,
            *failed,
            "<link media> scopes external stylesheets to the device",
            ok,
        );
    }

    std.debug.print("[e2e_link_media_scope] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
