import { CdpClient, appendUrlEncoded, checkCase, nowMs, shouldRunCase, sleepMs } from "./batch59_helpers";

const LANDING: []const u8 = "http://127.0.0.1:8787/__fixtures/navigation-landing.html";
const RELOADING: []const u8 = "http://127.0.0.1:8787/__fixtures/navigation-reloading.html";

fn waitForUrlOn(client: *CdpClient, sid: []const u8, want: []const u8, timeout_ms: i64): bool {
    const t0 = nowMs();
    let expr_buf: [512]u8 = undefined;
    const expr = std.fmt.bufPrint(&expr_buf, "location.href === '{s}'", .{want}) catch return false;
    while ((nowMs() - t0) < timeout_ms) {
        if (client.evalTrueOn(sid, expr)) return true;
        sleepMs(200);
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
        std.debug.print("[e2e_script_navigation_tab] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // 1
    const c1 = "location.replace navigates the tab whose script called it";
    if (shouldRunCase(case_filter, c1)) {
        let ok = false;
        if (second := client.createTab() catch null) {
            defer client.closeTab(second);
            const sid2 = second.sessionId();
            if (client.gotoLoadOn(sid2, RELOADING, 30000)) {
                if (waitForUrlOn(*client, sid2, LANDING, 15000)) {
                    const btn_ok = client.evalTrueOn(
                        sid2,
                        "(document.querySelector('button')?.textContent ?? '') === 'Continue'",
                    );
                    const first_ok = client.evalTrueOn(
                        client.sessionId(),
                        "location.href !== 'http://127.0.0.1:8787/__fixtures/navigation-landing.html'",
                    );
                    ok = btn_ok && first_ok;
                }
            }
        }
        checkCase("e2e_script_navigation_tab", *passed, *failed, c1, ok);
    }

    // 2
    const c2 = "a script form.submit() navigates the tab that submitted it";
    if (shouldRunCase(case_filter, c2)) {
        let ok = false;
        if (second := client.createTab() catch null) {
            defer client.closeTab(second);
            const sid2 = second.sessionId();
            const body =
                "<form action=\"" ++ LANDING ++ "\" method=\"get\"><input name=\"q\" value=\"x\"></form>" ++
                "<script>setTimeout(() => document.forms[0].submit(), 300);</script>";
            let url_buf: std.ArrayList(u8) = .empty;
            defer url_buf.deinit(alloc);
            let built = true;
            url_buf.appendSlice(alloc, "http://127.0.0.1:8787/__fixtures/policy-doc.html?body=") catch {
                built = false;
            };
            if (built) {
                appendUrlEncoded(alloc, *url_buf, body) catch {
                    built = false;
                };
            }
            if (built && client.gotoLoadOn(sid2, url_buf.items, 30000)) {
                const want = LANDING ++ "?q=x";
                if (waitForUrlOn(*client, sid2, want, 15000)) {
                    const btn_ok = client.evalTrueOn(
                        sid2,
                        "(document.querySelector('button')?.textContent ?? '') === 'Continue'",
                    );
                    const first_ok = client.evalTrueOn(
                        client.sessionId(),
                        "!String(location.href).includes('navigation-landing')",
                    );
                    ok = btn_ok && first_ok;
                }
            }
        }
        checkCase("e2e_script_navigation_tab", *passed, *failed, c2, ok);
    }

    std.debug.print("[e2e_script_navigation_tab] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
