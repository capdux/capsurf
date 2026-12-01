import { CdpClient, checkCase, shouldRunCase, extractJsonString } from "./batch33_helpers";

const FIXTURE: []const u8 = "https://ks.invalid/__fixtures/fetch-priority-probe.html";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_fetch_slot_order] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a late body stylesheet is admitted ahead of queued tarpit images")) {
        let ok = false;
        client.clearEvents();
        const en = client.send("Network.enable", "{}") catch "";
        if (en.len > 0) {
            alloc.free(en);
            if (client.navigate(FIXTURE)) {
                let count: usize = 0;
                let css_index: isize = -1;
                for (ev of client.events.items) {
                    if (std.mem.indexOf(u8, ev, "\"Network.requestWillBeSent\"") != null) {
                        if (u := extractJsonString(ev, "url")) {
                            if (std.mem.indexOf(u8, u, "slow-headers-red.png") != null ||
                                std.mem.indexOf(u8, u, "probe-late.css") != null)
                            {
                                if (css_index < 0 && std.mem.indexOf(u8, u, "probe-late.css") != null) {
                                    css_index = @as(isize, @intCast(count));
                                }
                                count += 1;
                            }
                        }
                    }
                }
                const color_ok = client.evalContains(
                    "getComputedStyle(document.getElementById('probe')).color",
                    "rgb(0, 128, 0)",
                );
                ok = (count == 9 && css_index >= 0 && css_index <= 5 && color_ok);
            }
        }
        checkCase(
            "e2e_fetch_slot_order",
            *passed,
            *failed,
            "a late body stylesheet is admitted ahead of queued tarpit images",
            ok,
        );
    }

    std.debug.print("[e2e_fetch_slot_order] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
