import {
    CdpClient,
    checkCase,
    extractJsonString,
    nowMs,
    shouldRunCase,
} from "./batch83_helpers";

const FIXTURE: []const u8 = "https://ks.invalid/__fixtures/lifecycle.html";

fn processPausedEvents(client: *CdpClient, abandoned: *bool) {
    for (ev of client.event_frames.items) {
        const req_id = extractJsonString(ev, "requestId") orelse continue;
        const req_url = extractJsonString(ev, "url") orelse "";
        if (std.mem.endsWith(u8, req_url, "/abandoned.json")) {
            abandoned.* = true;
        } else {
            let pbuf: [256]u8 = undefined;
            const params = std.fmt.bufPrint(&pbuf, "{{\"requestId\":\"{s}\"}}", .{req_id}) catch continue;
            * = client.sendAsync("Fetch.continueRequest", params) catch 0;
        }
    }
    for (ev of client.event_frames.items) {
        client.alloc.free(ev);
    }
    client.event_frames.clearRetainingCapacity();
}

fn gotoDomWithFetchPump(client: *CdpClient, url: []const u8, abandoned: *bool, timeout_ms: i64): bool {
    if (!client.ensureLifecycleEnabled()) return false;
    client.clearEvents();
    let ubuf: [512]u8 = undefined;
    const params = std.fmt.bufPrint(&ubuf, "{{\"url\":\"{s}\"}}", .{url}) catch return false;
    * = client.sendAsync("Page.navigate", params) catch return false;

    const t0 = nowMs();
    while (!client.saw_dom_content_event && !client.saw_load_event && (nowMs() - t0) < timeout_ms) {
        client.pumpEvents(25);
        processPausedEvents(client, abandoned);
    }
    return client.saw_dom_content_event || client.saw_load_event;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_interception_abandoned_park] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const c1 = "pages closed with a paused request keep the session usable";
    if (shouldRunCase(case_filter, c1)) {
        let ok = true;
        let i: u32 = 0;
        while (i < 3) : (i += 1) {
            client.newPage() catch {
                ok = false;
                break;
            };
            if (!client.sendOk("Fetch.enable", "{\"patterns\":[{\"urlPattern\":\"*\"}]}")) {
                ok = false;
                break;
            }
            let abandoned = false;
            if (!gotoDomWithFetchPump(*client, FIXTURE, *abandoned, 30000)) {
                ok = false;
                break;
            }
            const ev_res = client.evaluate("fetch(\"/abandoned.json\").catch(() => {}); null") catch "";
            if (ev_res.len > 0) alloc.free(ev_res);

            const t0 = nowMs();
            while (!abandoned && (nowMs() - t0) < 10000) {
                client.pumpEvents(25);
                processPausedEvents(*client, *abandoned);
            }
            if (!abandoned) {
                ok = false;
                break;
            }
            if (!client.closeCurrentPage()) {
                ok = false;
                break;
            }
        }
        if (ok) {
            client.newPage() catch {
                ok = false;
            };
        }
        if (ok) {
            ok = client.gotoDomContentLoaded(FIXTURE, 30000) &&
                client.evalContains("1+1", "\"value\":2");
        }
        checkCase("e2e_interception_abandoned_park", *passed, *failed, c1, ok);
    }

    const c2 = "a route handler that never answers continues instead of hanging";
    if (shouldRunCase(case_filter, c2)) {
        let ok = true;
        client.newPage() catch {
            ok = false;
        };
        if (ok) {
            ok = client.sendOk("Fetch.enable", "{\"patterns\":[{\"urlPattern\":\"*\"}]}") &&
                client.ensureLifecycleEnabled();
            if (ok) {
                client.clearEvents();
                let ubuf: [512]u8 = undefined;
                const params = std.fmt.bufPrint(&ubuf, "{{\"url\":\"{s}\"}}", .{FIXTURE}) catch "";
                * = client.sendAsync("Page.navigate", params) catch {
                    ok = false;
                };
                const t0 = nowMs();
                while (ok && !client.saw_dom_content_event && !client.saw_load_event && (nowMs() - t0) < 60000) {
                    client.pumpEvents(25);
                }
                ok = ok && (client.saw_dom_content_event || client.saw_load_event) &&
                    client.evalContains("1+1", "\"value\":2");
            }
        }
        checkCase("e2e_interception_abandoned_park", *passed, *failed, c2, ok);
    }

    std.debug.print("[e2e_interception_abandoned_park] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
