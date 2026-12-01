import { CdpClient, checkCase, shouldRunCase } from "./batch10_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_checkbox_remove_attribute_ns] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: removeAttributeNS keeps a dirty checkbox's checkedness
    if (shouldRunCase(case_filter, "removeAttributeNS-dirty-checkbox-checkedness")) {
        const set_ok = client.setContent(
            "<input id=\"dirty\" type=\"checkbox\" checked><input id=\"clean\" type=\"checkbox\" checked>",
        );
        const ok1 = set_ok && client.evalTrue(
            "(() => {" ++
            "  const dirty = document.querySelector('#dirty');" ++
            "  const clean = document.querySelector('#clean');" ++
            "  dirty.checked = true;" ++
            "  dirty.removeAttributeNS(null, 'checked');" ++
            "  clean.removeAttributeNS(null, 'checked');" ++
            "  return dirty.checked === true" ++
            "    && dirty.matches(':checked') === true" ++
            "    && clean.checked === false" ++
            "    && clean.matches(':checked') === false;" ++
            "})()",
        );
        checkCase(
            "e2e_checkbox_remove_attribute_ns",
            *passed,
            *failed,
            "removeAttributeNS-dirty-checkbox-checkedness",
            ok1,
        );
    }

    std.debug.print(
        "[e2e_checkbox_remove_attribute_ns] SUMMARY: {d}/{d} passed\n",
        .{ passed, passed + failed },
    );
    return failed == 0;
}
