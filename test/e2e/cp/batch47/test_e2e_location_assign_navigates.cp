import { CdpClient, checkCase, shouldRunCase, sleepMs } from "./batch47_helpers";

const FROM: []const u8 = "https://ks.invalid/__fixtures/events.html";
const TO: []const u8 = "https://ks.invalid/__fixtures/keyboard.html";
const LOOP: []const u8 = "https://ks.invalid/__fixtures/reload-loop.html";

fn countLoopDocLoads(client: *CdpClient): u32 {
    let n: u32 = 0;
    for (ev of client.events.items) {
        if (std.mem.indexOf(u8, ev, "\"Network.requestWillBeSent\"") != null &&
            std.mem.indexOf(u8, ev, "\"type\":\"Document\"") != null &&
            std.mem.indexOf(u8, ev, LOOP) != null)
        {
            n += 1;
        }
    }
    return n;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_location_assign_navigates] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "location.assign refetches the document, not just the URL")) {
        let ok = client.gotoDomContentLoaded(FROM, 30_000);
        if (ok) {
            const r = client.evaluate("globalThis.__ks_realm = 'first'; true") catch "";
            if (r.len > 0) {
                alloc.free(r);
            } else {
                ok = false;
            }
        }
        if (ok) {
            const nav_r = client.evaluate("location.assign('https://ks.invalid/__fixtures/keyboard.html')") catch "";
            if (nav_r.len > 0) alloc.free(nav_r);
            const waited1 = client.waitForFunction("!!document.querySelector('#i')", 15_000);
            const landed_ok = waited1 && client.evalTrue(
                "(() => {" ++
                "  const u = location.href;" ++
                "  const hasInput = !!document.querySelector('#i');" ++
                "  const h1 = (document.querySelector('h1')?.textContent || '').trim();" ++
                "  const realm = globalThis.__ks_realm ?? '(fresh)';" ++
                "  return u === 'https://ks.invalid/__fixtures/keyboard.html'" ++
                "    && hasInput === true" ++
                "    && h1 === 'keyboard'" ++
                "    && realm === '(fresh)';" ++
                "})()",
            );
            if (!landed_ok) ok = false;
        }
        if (ok) {
            const back_r = client.evaluate("location.href = 'https://ks.invalid/__fixtures/events.html'") catch "";
            if (back_r.len > 0) alloc.free(back_r);
            const waited2 = client.waitForFunction("!document.querySelector('#i')", 15_000);
            const back_ok = waited2 && client.evalTrue(
                "location.href === 'https://ks.invalid/__fixtures/events.html' && !document.querySelector('#i')",
            );
            if (!back_ok) ok = false;
        }
        checkCase(
            "e2e_location_assign_navigates",
            *passed,
            *failed,
            "location.assign refetches the document, not just the URL",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "location.reload() refetches the same URL")) {
        let ok = client.gotoDomContentLoaded(TO, 30_000);
        if (ok) {
            const r = client.evaluate("globalThis.__ks_realm = 'first'; true") catch "";
            if (r.len > 0) {
                alloc.free(r);
            } else {
                ok = false;
            }
        }
        if (ok) {
            const rel_r = client.evaluate("location.reload()") catch "";
            if (rel_r.len > 0) alloc.free(rel_r);
            const waited = client.waitForFunction("globalThis.__ks_realm === undefined", 15_000);
            ok = waited && client.evalTrue(
                "(() => {" ++
                "  return location.href === 'https://ks.invalid/__fixtures/keyboard.html'" ++
                "    && (globalThis.__ks_realm ?? '(fresh)') === '(fresh)'" ++
                "    && !!document.querySelector('#i');" ++
                "})()",
            );
        }
        checkCase(
            "e2e_location_assign_navigates",
            *passed,
            *failed,
            "location.reload() refetches the same URL",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a self-reload loop is capped and leaves the last document live")) {
        let ok = false;
        const en = client.send("Network.enable", "{}") catch "";
        if (en.len > 0) {
            alloc.free(en);
            client.clearEvents();
            * = client.gotoDomContentLoaded(LOOP, 15_000);

            let stable_for: i64 = 0;
            let last: i64 = -1;
            let waited: i64 = 0;
            while (waited < 20_000 && stable_for < 3_000) : (waited += 500) {
                sleepMs(500);
                const probe = client.evaluate("1") catch "";
                if (probe.len > 0) alloc.free(probe);
                const loads: i64 = @as(i64, @intCast(countLoopDocLoads(*client)));
                if (loads == last) {
                    stable_for += 500;
                } else {
                    stable_for = 0;
                }
                last = loads;
            }
            const total_loads = countLoopDocLoads(*client);
            const hdr_ok = client.evalTrue("(document.querySelector('#hdr')?.textContent ?? '') === 'reload-loop'");
            ok = (total_loads == 4) && hdr_ok;
        }
        checkCase(
            "e2e_location_assign_navigates",
            *passed,
            *failed,
            "a self-reload loop is capped and leaves the last document live",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a hash-only location write stays same-document")) {
        let ok = client.gotoDomContentLoaded(FROM, 30_000);
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  globalThis.__ks_realm = 'first';" ++
                "  location.hash = '#frag';" ++
                "  return location.hash === '#frag' && (globalThis.__ks_realm ?? '(fresh)') === 'first';" ++
                "})()",
            );
        }
        checkCase(
            "e2e_location_assign_navigates",
            *passed,
            *failed,
            "a hash-only location write stays same-document",
            ok,
        );
    }

    std.debug.print("[e2e_location_assign_navigates] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
