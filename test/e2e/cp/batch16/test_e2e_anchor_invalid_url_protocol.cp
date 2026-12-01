import { CdpClient, checkCase, shouldRunCase } from "./batch16_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_anchor_invalid_url_protocol] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "anchor-and-area-protocol-return-colon-when-href-invalid")) {
        const set_ok = client.setContent("<p>Invalid URL components</p>");
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const href = 'http://example.com:80:';" ++
            "  const anchor = document.createElement('a');" ++
            "  const area = document.createElement('area');" ++
            "  anchor.setAttribute('href', href);" ++
            "  area.setAttribute('href', href);" ++
            "  return anchor.protocol === ':' && area.protocol === ':';" ++
            "})()",
        );
        checkCase(
            "e2e_anchor_invalid_url_protocol",
            *passed,
            *failed,
            "anchor-and-area-protocol-return-colon-when-href-invalid",
            ok,
        );
    }

    std.debug.print("[e2e_anchor_invalid_url_protocol] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
