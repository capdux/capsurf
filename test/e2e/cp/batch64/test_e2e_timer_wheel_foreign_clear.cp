import { CdpClient, checkCase, nowMs, shouldRunCase, sleepMs } from "./batch64_helpers";

const HTML_FOREIGN_CLEAR: []const u8 =
    "<div id=\"n\">0</div><script>" ++
    "  for (let i = 1; i < 500; i++) { clearTimeout(i); clearInterval(i); }" ++
    "  let n = 0;" ++
    "  const el = document.getElementById(\"n\");" ++
    "  setInterval(() => { n++; el.textContent = String(n); }, 20);" ++
    "  setTimeout(() => { el.setAttribute(\"data-timeout\", \"fired\"); }, 50);" ++
    "</script>";

fn waitForTrue(client: *CdpClient, expr: []const u8, timeout_ms: i64): bool {
    const t0 = nowMs();
    while ((nowMs() - t0) < timeout_ms) {
        if (client.evalTrue(expr)) return true;
        sleepMs(20);
    }
    return false;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_timer_wheel_foreign_clear] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "clearTimeout of never-issued ids does not freeze the timer wheel")) {
        let ok = client.setContent(HTML_FOREIGN_CLEAR);
        if (ok) {
            const step1 = waitForTrue(
                *client,
                "Number(document.getElementById('n').textContent) >= 5 && document.getElementById('n').getAttribute('data-timeout') === 'fired'",
                10000,
            );
            let step2 = false;
            if (step1) {
                if (before := client.evalInt("(() => { for (let i = 1; i < 5000; i++) clearTimeout(i); return Number(document.getElementById('n').textContent); })()")) {
                    let expr_buf: [128]u8 = undefined;
                    const expr = std.fmt.bufPrint(
                        &expr_buf,
                        "Number(document.getElementById('n').textContent) >= {d}",
                        .{before + 5},
                    ) catch "";
                    if (expr.len > 0) {
                        step2 = waitForTrue(*client, expr, 10000);
                    }
                }
            }
            ok = step1 && step2;
        }
        checkCase(
            "e2e_timer_wheel_foreign_clear",
            *passed,
            *failed,
            "clearTimeout of never-issued ids does not freeze the timer wheel",
            ok,
        );
    }

    std.debug.print("[e2e_timer_wheel_foreign_clear] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
