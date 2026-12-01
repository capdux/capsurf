import {
    CdpClient,
    checkCase,
    shouldRunCase,
    nowMs,
    sleepMs,
} from "./batch36_helpers";

const FIXTURE: []const u8 = "https://ks.invalid/__fixtures/hostile-timers.html";

fn hasLoadEvent(client: *CdpClient): bool {
    for (ev of client.events.items) {
        if (std.mem.indexOf(u8, ev, "\"Page.lifecycleEvent\"") != null &&
            std.mem.indexOf(u8, ev, "\"name\":\"load\"") != null)
        {
            return true;
        }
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
        std.debug.print("[e2e_hostile_global_timers] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const case_name = "load fires promptly when page JS breaks globalThis timers";
    if (shouldRunCase(case_filter, case_name)) {
        let ok = false;
        client.clearEvents();
        const en = client.send("Page.enable", "{}") catch "";
        if (en.len > 0) {
            alloc.free(en);
            const lc = client.send("Page.setLifecycleEventsEnabled", "{\"enabled\":true}") catch "";
            if (lc.len > 0) {
                alloc.free(lc);
                const t0 = nowMs();
                if (client.navigate(FIXTURE)) {
                    let load_seen = hasLoadEvent(*client);
                    while (!load_seen && (nowMs() - t0) < 15_000) {
                        const probe = client.evaluate("document.readyState") catch "";
                        if (probe.len > 0) alloc.free(probe);
                        load_seen = hasLoadEvent(*client);
                        if (!load_seen) sleepMs(20);
                    }
                    const elapsed = nowMs() - t0;
                    const title_ok = client.evalContains("document.title", "\"HOSTILE_TIMERS_INSTALLED\"");
                    ok = load_seen && elapsed < 15_000 && title_ok;
                }
            }
        }
        checkCase("e2e_hostile_global_timers", *passed, *failed, case_name, ok);
    }

    std.debug.print("[e2e_hostile_global_timers] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
