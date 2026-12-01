import { CdpClient, checkCase, shouldRunCase } from "./batch62_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_source_dimensions] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const c1 = "source width and height are unsigned long reflections";
    if (shouldRunCase(case_filter, c1)) {
        const html =
            "<picture><source id=\"s\" width=\"320\" height=\"x\"></picture>" ++
            "<script>" ++
            "  (function () {" ++
            "    var s = document.getElementById('s');" ++
            "    var read = [s.width, s.height, document.createElement('source').width];" ++
            "    s.height = 7.9;" ++
            "    globalThis.__sourceReport = JSON.stringify({ read: read, written: s.getAttribute('height') });" ++
            "  })();" ++
            "</script>";
        const set_ok = client.setContent(html);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const r = JSON.parse(globalThis.__sourceReport || 'null');" ++
            "  if (!r) return false;" ++
            "  return JSON.stringify(r.read) === JSON.stringify([320, 0, 0]) && r.written === '7';" ++
            "})()",
        );
        checkCase("e2e_source_dimensions", *passed, *failed, c1, ok);
    }

    std.debug.print("[e2e_source_dimensions] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
