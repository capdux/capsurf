import { CdpClient, checkCase, shouldRunCase } from "./batch46_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_load_event_propagation] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "element-load-events-stop-at-the-document")) {
        const set_ok = client.setContent(
            "<script>" ++
            "  window.__loadCaptures = { document: 0, window: 0 };" ++
            "  document.addEventListener('load', () => __loadCaptures.document++, true);" ++
            "  window.addEventListener('load', () => __loadCaptures.window++, true);" ++
            "</script>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const captures = window.__loadCaptures;" ++
            "  if (!captures) return false;" ++
            "  const before = { document: captures.document, window: captures.window };" ++
            "  const image = document.createElement('img');" ++
            "  document.documentElement.appendChild(image);" ++
            "  image.dispatchEvent(new Event('load'));" ++
            "  return (captures.document - before.document) === 1 && (captures.window - before.window) === 0;" ++
            "})()",
        );
        checkCase(
            "e2e_load_event_propagation",
            *passed,
            *failed,
            "element-load-events-stop-at-the-document",
            ok,
        );
    }

    std.debug.print("[e2e_load_event_propagation] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
