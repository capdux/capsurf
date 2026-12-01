import { CdpClient, checkCase, shouldRunCase } from "./batch97_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_bridge_heal_at_entry] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "nested boa entries keep their arguments and leave nothing to heal")) {
        const set_ok = client.setContent(
            "<script>" ++
            "  window.apply2 = (f, a, b) => f(a, b);" ++
            "  window.later = (g, y) => new Promise((resolve) => setTimeout(() => resolve(g(y)), 0));" ++
            "</script>",
        );
        const before = client.getBridgeStats();
        const eval_ok = set_ok && before.ok && client.evalTrue(
            "(async () => {" ++
            "  const apply2 = Reflect.get(globalThis, 'apply2');" ++
            "  const later = Reflect.get(globalThis, 'later');" ++
            "  if (typeof apply2 !== 'function' || typeof later !== 'function') return false;" ++
            "  const sum = (a, b) => a + b;" ++
            "  const bound = apply2.bind(null, sum, 5);" ++
            "  const viaTimer = [];" ++
            "  for (let i = 0; i < 50; i++) viaTimer.push(await later(bound, i));" ++
            "  const nested = [1, 2, 3].map((x) => apply2((a, b) => apply2(sum, a, b * 10), x, x));" ++
            "  if (viaTimer.length !== 50) return false;" ++
            "  for (let i = 0; i < 50; i++) { if (viaTimer[i] !== 5 + i) return false; }" ++
            "  return nested.length === 3 && nested[0] === 11 && nested[1] === 22 && nested[2] === 33;" ++
            "})()",
        );
        const after = client.getBridgeStats();
        const ok = eval_ok && after.ok && (after.healed_at_entry == before.healed_at_entry);
        checkCase(
            "e2e_bridge_heal_at_entry",
            *passed,
            *failed,
            "nested boa entries keep their arguments and leave nothing to heal",
            ok,
        );
    }

    std.debug.print("[e2e_bridge_heal_at_entry] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
