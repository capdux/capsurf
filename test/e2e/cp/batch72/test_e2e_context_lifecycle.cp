import { CdpClient, checkCase, shouldRunCase, extractJsonInt, extractJsonString } from "./batch72_helpers";

const FIXTURE: []const u8 = "https://ks.invalid/__fixtures/lifecycle.html";
const FIXTURE_SECOND: []const u8 = "https://ks.invalid/__fixtures/lifecycle.html?second";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_context_lifecycle] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "default-world-id-1-cleared-precedes-created")) {
        let ok = client.enableRuntime();
        client.clearEvents();
        if (ok) {
            ok = client.gotoDomContentLoaded(FIXTURE, 30_000) &&
                client.gotoDomContentLoaded(FIXTURE_SECOND, 30_000);
        }
        if (ok) {
            let created_count: usize = 0;
            let all_id_one = true;
            let last_created_idx: usize = 0;
            let idx: usize = 0;
            while (idx < client.events.items.len) : (idx += 1) {
                const ev = client.events.items[idx];
                if (std.mem.indexOf(u8, ev, "\"Runtime.executionContextCreated\"") != null &&
                    std.mem.indexOf(u8, ev, "\"isDefault\":true") != null)
                {
                    created_count += 1;
                    last_created_idx = idx;
                    const cid = extractJsonInt(ev, "id") orelse -1;
                    if (cid != 1) {
                        all_id_one = false;
                    }
                }
            }
            let cleared_before = false;
            let j: usize = 0;
            while (j < last_created_idx) : (j += 1) {
                if (std.mem.indexOf(u8, client.events.items[j], "\"Runtime.executionContextsCleared\"") != null) {
                    cleared_before = true;
                    break;
                }
            }
            ok = created_count >= 2 && all_id_one && cleared_before;
        }
        checkCase(
            "e2e_context_lifecycle",
            *passed,
            *failed,
            "default-world-id-1-cleared-precedes-created",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "retired-world-contextid-evaluate-fails")) {
        let ok = client.resetTarget() && client.gotoDomContentLoaded(FIXTURE, 30_000);
        let stale_id: i64 = 0;
        if (ok) {
            const ft_res = client.send("Page.getFrameTree", "{}") catch "";
            defer if (ft_res.len > 0) alloc.free(ft_res);
            if (fid := extractJsonString(ft_res, "id")) {
                let cw_buf: [256]u8 = undefined;
                if (cw_params := std.fmt.bufPrint(&cw_buf, "{{\"frameId\":\"{s}\",\"worldName\":\"ks_stale_probe\"}}", .{fid}) catch null) {
                    const cw_res = client.send("Page.createIsolatedWorld", cw_params) catch "";
                    defer if (cw_res.len > 0) alloc.free(cw_res);
                    stale_id = extractJsonInt(cw_res, "executionContextId") orelse 0;
                    ok = stale_id > 2;
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        if (ok) {
            let ev_buf: [256]u8 = undefined;
            if (ev_params := std.fmt.bufPrint(&ev_buf, "{{\"expression\":\"1+1\",\"contextId\":{d},\"returnByValue\":true}}", .{stale_id}) catch null) {
                const ev_res = client.send("Runtime.evaluate", ev_params) catch "";
                defer if (ev_res.len > 0) alloc.free(ev_res);
                ok = std.mem.indexOf(u8, ev_res, "\"value\":2") != null;
            } else {
                ok = false;
            }
        }
        if (ok) {
            ok = client.gotoDomContentLoaded(FIXTURE_SECOND, 30_000);
        }
        if (ok) {
            let ev2_buf: [256]u8 = undefined;
            if (ev2_params := std.fmt.bufPrint(&ev2_buf, "{{\"expression\":\"1+1\",\"contextId\":{d}}}", .{stale_id}) catch null) {
                const ev2_res = client.send("Runtime.evaluate", ev2_params) catch "";
                defer if (ev2_res.len > 0) alloc.free(ev2_res);
                ok = std.mem.indexOf(u8, ev2_res, "\"error\"") != null &&
                    std.mem.indexOf(u8, ev2_res, "Cannot find context with specified id") != null;
            } else {
                ok = false;
            }
        }
        if (ok) {
            let cf_buf: [256]u8 = undefined;
            if (cf_params := std.fmt.bufPrint(&cf_buf, "{{\"functionDeclaration\":\"() => 1\",\"executionContextId\":{d}}}", .{stale_id}) catch null) {
                const cf_res = client.send("Runtime.callFunctionOn", cf_params) catch "";
                defer if (cf_res.len > 0) alloc.free(cf_res);
                ok = std.mem.indexOf(u8, cf_res, "\"error\"") != null &&
                    std.mem.indexOf(u8, cf_res, "Cannot find context with specified id") != null;
            } else {
                ok = false;
            }
        }
        checkCase(
            "e2e_context_lifecycle",
            *passed,
            *failed,
            "retired-world-contextid-evaluate-fails",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "isolated-worlds-per-name-dedupe-fresh-per-navigate")) {
        let ok = client.resetTarget() && client.enableRuntime();
        client.clearEvents();
        if (ok) {
            ok = client.gotoDomContentLoaded(FIXTURE, 30_000);
        }
        let w1_id: i64 = 0;
        let w2_id: i64 = 0;
        if (ok) {
            const ft_res = client.send("Page.getFrameTree", "{}") catch "";
            defer if (ft_res.len > 0) alloc.free(ft_res);
            if (fid := extractJsonString(ft_res, "id")) {
                let p1_buf: [256]u8 = undefined;
                let p2_buf: [256]u8 = undefined;
                const p1 = std.fmt.bufPrint(&p1_buf, "{{\"frameId\":\"{s}\",\"worldName\":\"ks_world_a\"}}", .{fid}) catch "";
                const p2 = std.fmt.bufPrint(&p2_buf, "{{\"frameId\":\"{s}\",\"worldName\":\"ks_world_b\"}}", .{fid}) catch "";
                if (p1.len > 0 && p2.len > 0) {
                    const r1 = client.send("Page.createIsolatedWorld", p1) catch "";
                    defer if (r1.len > 0) alloc.free(r1);
                    w1_id = extractJsonInt(r1, "executionContextId") orelse 0;

                    const r1_again = client.send("Page.createIsolatedWorld", p1) catch "";
                    defer if (r1_again.len > 0) alloc.free(r1_again);
                    const w1_again_id = extractJsonInt(r1_again, "executionContextId") orelse 0;

                    const r2 = client.send("Page.createIsolatedWorld", p2) catch "";
                    defer if (r2.len > 0) alloc.free(r2);
                    w2_id = extractJsonInt(r2, "executionContextId") orelse 0;

                    ok = w1_id > 0 && w1_again_id == w1_id && w2_id > 0 && w2_id != w1_id;
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        if (ok) {
            ok = client.gotoDomContentLoaded(FIXTURE_SECOND, 30_000);
        }
        if (ok) {
            let latest_a: i64 = 0;
            let latest_b: i64 = 0;
            for (ev of client.events.items) {
                if (std.mem.indexOf(u8, ev, "\"Runtime.executionContextCreated\"") != null &&
                    std.mem.indexOf(u8, ev, "\"type\":\"isolated\"") != null)
                {
                    if (std.mem.indexOf(u8, ev, "\"name\":\"ks_world_a\"") != null) {
                        if (id := extractJsonInt(ev, "id")) {
                            latest_a = id;
                        }
                    } else if (std.mem.indexOf(u8, ev, "\"name\":\"ks_world_b\"") != null) {
                        if (id := extractJsonInt(ev, "id")) {
                            latest_b = id;
                        }
                    }
                }
            }
            ok = latest_a > w2_id && latest_b > w2_id && latest_a != latest_b;
        }
        checkCase(
            "e2e_context_lifecycle",
            *passed,
            *failed,
            "isolated-worlds-per-name-dedupe-fresh-per-navigate",
            ok,
        );
    }

    std.debug.print("[e2e_context_lifecycle] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
