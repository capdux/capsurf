import { CdpClient, checkCase, shouldRunCase } from "./batch68_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_white_space_pre_line] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "pre-line-collapses-edge-spaces-instead-of-wrapping-snug-labels")) {
        const html =
            "<!doctype html><html><body style=\"margin:20px;font:16px/20px sans-serif\">\n" ++
            "<a id=\"pill\" style=\"display:inline-flex;align-items:center;justify-content:center;padding:12px 24px;border:1px solid #000;border-radius:9999px\">\n" ++
            "<span id=\"label\" style=\"white-space:pre-line\"> Start building for free </span></a>\n" ++
            "</body></html>";

        const nav_ok = client.gotoDataHtml(html, 15000);
        const ok = nav_ok && client.evalTrue(
            "(() => {" ++
            "  const a = document.getElementById('pill').getBoundingClientRect();" ++
            "  const s = document.getElementById('label').getBoundingClientRect();" ++
            "  const pill = Math.round(a.height);" ++
            "  const label = Math.round(s.height);" ++
            "  return label <= 20 && pill <= 48;" ++
            "})()",
        );

        checkCase(
            "e2e_white_space_pre_line",
            *passed,
            *failed,
            "pre-line-collapses-edge-spaces-instead-of-wrapping-snug-labels",
            ok,
        );
    }

    std.debug.print("[e2e_white_space_pre_line] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
