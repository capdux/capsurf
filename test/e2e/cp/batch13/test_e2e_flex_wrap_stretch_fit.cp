import { CdpClient, checkCase, shouldRunCase } from "./batch13_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_flex_wrap_stretch_fit] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: a wrapping inline-flex fills the available space across its padding
    if (shouldRunCase(case_filter, "wrapping-inline-flex-padding")) {
        const set_ok = client.setContent(
            "<style>" ++
            "  html, body { margin: 0; }" ++
            "  body { width: 300px; }" ++
            "  .row { display: inline-flex; flex-wrap: wrap; padding: 0 20px; }" ++
            "  .row > i { display: block; width: 100px; height: 20px; }" ++
            "</style>" ++
            "<span class=\"row\"><i></i><i></i><i></i><i></i></span>",
        );
        const ok1 = set_ok && client.evalTrue(
            "(() => {" ++
            "  const rect = document.querySelector('.row').getBoundingClientRect();" ++
            "  return rect.width === 300 && rect.height === 40;" ++
            "})()",
        );
        checkCase(
            "e2e_flex_wrap_stretch_fit",
            *passed,
            *failed,
            "wrapping-inline-flex-padding",
            ok1,
        );
    }

    // Case 2: a wrapping inline-flex fills the available space across its border
    if (shouldRunCase(case_filter, "wrapping-inline-flex-border")) {
        const set_ok = client.setContent(
            "<style>" ++
            "  html, body { margin: 0; }" ++
            "  body { width: 300px; }" ++
            "  .row {" ++
            "    display: inline-flex;" ++
            "    flex-wrap: wrap;" ++
            "    box-sizing: border-box;" ++
            "    padding: 0 20px;" ++
            "    border: 10px solid;" ++
            "  }" ++
            "  .row > i { display: block; width: 100px; height: 20px; }" ++
            "</style>" ++
            "<span class=\"row\"><i></i><i></i><i></i><i></i></span>",
        );
        const ok2 = set_ok && client.evalTrue(
            "(() => {" ++
            "  const rect = document.querySelector('.row').getBoundingClientRect();" ++
            "  return rect.width === 300 && rect.height === 60;" ++
            "})()",
        );
        checkCase(
            "e2e_flex_wrap_stretch_fit",
            *passed,
            *failed,
            "wrapping-inline-flex-border",
            ok2,
        );
    }

    std.debug.print(
        "[e2e_flex_wrap_stretch_fit] SUMMARY: {d}/{d} passed\n",
        .{ passed, passed + failed },
    );
    return failed == 0;
}
