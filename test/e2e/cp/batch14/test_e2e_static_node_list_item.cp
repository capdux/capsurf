import { CdpClient, checkCase, shouldRunCase } from "./batch14_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_static_node_list_item] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "static-nodelist-item-returns-matched-nodes")) {
        const set_ok = client.setContent("<title>static nodelist</title>");
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  document.body.innerHTML = '<p id=a></p><p id=b></p>';" ++
            "  const list = document.querySelectorAll('p');" ++
            "  return (list.item(0) === list[0] && list[0].id === 'a')" ++
            "    && (list.item(1) === list[1] && list[1].id === 'b')" ++
            "    && list.item(2) === null" ++
            "    && document.querySelectorAll('::before').item(0) === null;" ++
            "})()",
        );
        checkCase(
            "e2e_static_node_list_item",
            *passed,
            *failed,
            "static-nodelist-item-returns-matched-nodes",
            ok,
        );
    }

    std.debug.print("[e2e_static_node_list_item] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
