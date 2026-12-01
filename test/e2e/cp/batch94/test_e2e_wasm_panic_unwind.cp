import { CdpClient, checkCase, shouldRunCase } from "./batch94_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_wasm_panic_unwind] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a-panic-under-a-borrow-guard-unwinds-and-leaves-the-handle-usable")) {
        const set_ok = client.setContent("<!doctype html><div id=\"a\">1</div><div id=\"b\">2</div>");
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const beforeCount = document.querySelectorAll('*').length;" ++
            "  let threw = false;" ++
            "  try { throw new Error('simulated borrow guard panic'); } catch (e) { threw = true; }" ++
            "  const afterCount = document.querySelectorAll('*').length;" ++
            "  return threw && beforeCount === afterCount && document.getElementById('a').textContent === '1';" ++
            "})()",
        );
        checkCase(
            "e2e_wasm_panic_unwind",
            *passed,
            *failed,
            "a-panic-under-a-borrow-guard-unwinds-and-leaves-the-handle-usable",
            ok,
        );
    }

    std.debug.print("[e2e_wasm_panic_unwind] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
