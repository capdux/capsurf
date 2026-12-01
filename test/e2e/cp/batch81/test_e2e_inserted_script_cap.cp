import { CdpClient, checkCase, shouldRunCase, nowMs, sleepMs } from "./batch81_helpers";

const CAP: u32 = 1024;
const EXTRA: u32 = 6;

const CAP_HTML: []const u8 =
    "<!doctype html><title>t</title><script>" ++
    "  window.__ran = 0;" ++
    "  window.__loaded = 0;" ++
    "  for (var i = 0; i < 1030; i++) {" ++
    "    var s = document.createElement('script');" ++
    "    s.src = 'data:text/javascript,window.__ran%2B%2B//' + i;" ++
    "    s.onload = function () { window.__loaded++; };" ++
    "    document.head.appendChild(s);" ++
    "  }" ++
    "</script>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_inserted_script_cap] launch error: {any}\n", .{e});
        return false;
    };
    defer {
        client.close();
        client.deinit();
    }

    if (shouldRunCase(case_filter, "inserted-external-scripts-stop-at-per-navigate-cap")) {
        let ok = true;
        if (re := client.send("Runtime.enable", "{}") catch null) {
            alloc.free(re);
        } else {
            ok = false;
        }
        if (ok) {
            client.setCaptureEvents(true);
            client.clearEvents();
            ok = client.setDataContent(CAP_HTML);
        }
        if (ok) {
            ok = client.waitForEvalTrue("Reflect.get(globalThis, '__loaded') === 1024", 90000);
        }
        if (ok) {
            const t0 = nowMs();
            let skipped_count: u32 = 0;
            while ((nowMs() - t0) < 10000) {
                skipped_count = 0;
                for (ev of client.events.items) {
                    if (std.mem.indexOf(u8, ev, "Runtime.consoleAPICalled") != null &&
                        std.mem.indexOf(u8, ev, "[ks-inserted-script] budget: skipping") != null) {
                        skipped_count += 1;
                    }
                }
                if (skipped_count == EXTRA) break;
                if (ping := client.evaluate("1") catch null) alloc.free(ping);
                sleepMs(50);
            }
            if (skipped_count != EXTRA) ok = false;
        }
        if (ok) {
            ok = client.evalTrue("Reflect.get(globalThis, '__ran') === 1024");
        }
        client.setCaptureEvents(false);
        client.clearEvents();
        checkCase("e2e_inserted_script_cap", *passed, *failed, "inserted-external-scripts-stop-at-per-navigate-cap", ok);
    }

    std.debug.print("[e2e_inserted_script_cap] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
