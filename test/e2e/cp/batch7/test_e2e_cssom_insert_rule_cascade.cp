import { CdpClient, checkCase, shouldRunCase } from "./batch7_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_cssom_insert_rule_cascade] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: insertRule and deleteRule reach the cascade, and a removed <style> drops a queued rule
    if (shouldRunCase(case_filter, "cssom-insert-rule-cascade")) {
        let ok1 = false;
        if (client.setContent("<!doctype html><html><head></head><body></body></html>")) {
            ok1 = client.evalTrue(
                "(() => {" ++
                "  const st = document.createElement('style');" ++
                "  document.head.appendChild(st);" ++
                "  const d = document.createElement('div');" ++
                "  d.className = 'target';" ++
                "  document.body.appendChild(d);" ++
                "  const color = () => getComputedStyle(d).color;" ++
                "  st.sheet.insertRule('.target { color: rgb(1, 2, 3); }', 0);" ++
                "  const first = color();" ++
                "  for (let i = 0; i < 50; i++) st.sheet.insertRule('.filler' + i + ' { color: red; }', st.sheet.cssRules.length);" ++
                "  st.sheet.insertRule('.target { color: rgb(4, 5, 6); }', st.sheet.cssRules.length);" ++
                "  const last = color();" ++
                "  st.sheet.deleteRule(st.sheet.cssRules.length - 1);" ++
                "  const afterDelete = color();" ++
                "  st.sheet.insertRule('.target { color: rgb(7, 8, 9); }', st.sheet.cssRules.length);" ++
                "  st.remove();" ++
                "  const afterRemove = color();" ++
                "  return first === 'rgb(1, 2, 3)'" ++
                "    && last === 'rgb(4, 5, 6)'" ++
                "    && afterDelete === 'rgb(1, 2, 3)'" ++
                "    && afterRemove === 'rgb(0, 0, 0)';" ++
                "})()",
            );
        }
        checkCase(
            "e2e_cssom_insert_rule_cascade",
            *passed,
            *failed,
            "cssom-insert-rule-cascade",
            ok1,
        );
    }

    std.debug.print(
        "[e2e_cssom_insert_rule_cascade] SUMMARY: {d}/{d} passed\n",
        .{ passed, passed + failed },
    );
    return failed == 0;
}
