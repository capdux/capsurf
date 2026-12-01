import { CdpClient, checkCase, nowMs, shouldRunCase, sleepMs } from "./batch56_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_raf_wrap_reentrancy] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const case_name = "boa-wrapped requestAnimationFrame fires instead of re-entering";
    if (shouldRunCase(case_filter, case_name)) {
        let ok = client.gotoLoad("http://127.0.0.1:8787/__fixtures/dynprobe-raf.html", 30000);
        if (ok) {
            const t0 = nowMs();
            while ((nowMs() - t0) < 30000) {
                if (client.evalTrue("document.getElementById('results')?.getAttribute('data-done') === '1'")) {
                    break;
                }
                sleepMs(25);
            }
            ok = client.evalTrue(
                "(() => {" ++
                "  const el = document.getElementById('results');" ++
                "  if (!el || el.getAttribute('data-done') !== '1') return false;" ++
                "  const out = JSON.parse(el.textContent || '{}');" ++
                "  return out.status === 'raf-fired' && out.raf === 'ok';" ++
                "})()",
            );
        }
        checkCase("e2e_raf_wrap_reentrancy", *passed, *failed, case_name, ok);
    }

    std.debug.print("[e2e_raf_wrap_reentrancy] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
