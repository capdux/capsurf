import { CdpClient, checkCase, shouldRunCase } from "./batch16_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_attr_type_url] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "attr-with-type-url-does-not-produce-a-url")) {
        const set_ok = client.setContent(
            "<style>" ++
            "  #t {" ++
            "    --url: attr(data-u type(<url>));" ++
            "    --url-fallback: attr(data-u type(<url>), none);" ++
            "    --number: attr(data-n type(<number>));" ++
            "  }" ++
            "</style><div id=t data-u='url(\"https://example.test/a.png\")' data-n=\"3\"></div>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const el = document.getElementById('t');" ++
            "  if (!el) return false;" ++
            "  const cs = getComputedStyle(el);" ++
            "  return cs.getPropertyValue('--url') === ''" ++
            "    && cs.getPropertyValue('--url-fallback') === 'none'" ++
            "    && cs.getPropertyValue('--number') === '3';" ++
            "})()",
        );
        checkCase(
            "e2e_attr_type_url",
            *passed,
            *failed,
            "attr-with-type-url-does-not-produce-a-url",
            ok,
        );
    }

    std.debug.print("[e2e_attr_type_url] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
