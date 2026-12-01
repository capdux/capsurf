import { CdpClient, checkCase, shouldRunCase } from "./batch57_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_replaced_display_table] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "replaced-elements-with-display-table-keep-their-replaced-size")) {
        const set_ok = client.setContent(
            "<!doctype html><title>t</title>" ++
            "<canvas id=\"c\" style=\"display:table\">fallback</canvas>" ++
            "<video id=\"v\" style=\"display:table\"><source src=\"x.mp4\"></video>" ++
            "<iframe id=\"f\" style=\"display:table\">fallback</iframe>",
        );
        const ok = set_ok && client.evalContains(
            "[\"c\", \"v\", \"f\"].map((id) => {" ++
            "  const r = document.getElementById(id).getBoundingClientRect();" ++
            "  return id + \":\" + Math.round(r.width) + \"x\" + Math.round(r.height);" ++
            "}).join(\" \")",
            "\"c:300x150 v:300x150 f:304x154\"",
        );
        checkCase(
            "e2e_replaced_display_table",
            *passed,
            *failed,
            "replaced-elements-with-display-table-keep-their-replaced-size",
            ok,
        );
    }

    std.debug.print("[e2e_replaced_display_table] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
