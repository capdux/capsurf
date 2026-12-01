import {
    CdpClient,
    checkCase,
    containsIgnoreCase,
    extractJsonString,
    nowMs,
    shouldRunCase,
    sleepMs,
} from "./batch70_helpers";

fn findEventField(
    client: *CdpClient,
    sid: []const u8,
    method_pat: []const u8,
    url: []const u8,
    key: []const u8,
    out_buf: []u8,
): ([]const u8)? {
    let sid_buf: [160]u8 = undefined;
    const sid_pat = std.fmt.bufPrint(&sid_buf, "\"sessionId\":\"{s}\"", .{sid}) catch return null;
    for (ev of client.events.items) {
        if (std.mem.indexOf(u8, ev, sid_pat) != null &&
            std.mem.indexOf(u8, ev, method_pat) != null &&
            std.mem.indexOf(u8, ev, url) != null)
        {
            if (val := extractJsonString(ev, key)) {
                const n = @min(val.len, out_buf.len);
                @memcpy(out_buf[0..n], val[0..n]);
                return out_buf[0..n];
            }
        }
    }
    return null;
}

fn hasEventFor(
    client: *CdpClient,
    sid: []const u8,
    method_pat: []const u8,
    url: []const u8,
): bool {
    let sid_buf: [160]u8 = undefined;
    const sid_pat = std.fmt.bufPrint(&sid_buf, "\"sessionId\":\"{s}\"", .{sid}) catch return false;
    for (ev of client.events.items) {
        if (std.mem.indexOf(u8, ev, sid_pat) != null &&
            std.mem.indexOf(u8, ev, method_pat) != null &&
            std.mem.indexOf(u8, ev, url) != null)
        {
            return true;
        }
    }
    return false;
}

fn setStorageCookie(
    client: *CdpClient,
    alloc: std.mem.Allocator,
    sid: []const u8,
    ctx_id: []const u8,
    val: []const u8,
    secure: bool,
): bool {
    const params = if (secure)
        std.fmt.allocPrint(
            alloc,
            "{{\"browserContextId\":\"{s}\",\"cookies\":[{{\"name\":\"who\",\"value\":\"{s}\",\"domain\":\"ks.invalid\",\"path\":\"/\",\"secure\":true,\"sameSite\":\"None\"}}]}}",
            .{ ctx_id, val },
        ) catch return false
    else
        std.fmt.allocPrint(
            alloc,
            "{{\"browserContextId\":\"{s}\",\"cookies\":[{{\"name\":\"who\",\"value\":\"{s}\",\"domain\":\"ks.invalid\",\"path\":\"/\"}}]}}",
            .{ ctx_id, val },
        ) catch return false;
    defer alloc.free(params);
    const res = client.sendWithSession(sid, "Storage.setCookies", params) catch return false;
    defer alloc.free(res);
    return std.mem.indexOf(u8, res, "\"error\"") == null;
}

fn getStorageCookies(
    client: *CdpClient,
    alloc: std.mem.Allocator,
    sid: []const u8,
    ctx_id: []const u8,
): ([]u8)? {
    const params = std.fmt.allocPrint(alloc, "{{\"browserContextId\":\"{s}\"}}", .{ctx_id}) catch return null;
    defer alloc.free(params);
    return client.sendWithSession(sid, "Storage.getCookies", params) catch null;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_browser_context] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: browser contexts isolate cookies (CDP + subresource fetch)
    const c1_name = "browser contexts isolate cookies (CDP + subresource fetch)";
    if (shouldRunCase(case_filter, c1_name)) {
        let ok = false;
        const c1 = client.createBrowserContext() catch "";
        const c2 = client.createBrowserContext() catch "";
        if (c1.len > 0 && c2.len > 0 && !std.mem.eql(u8, c1, c2)) {
            if (ts1 := client.createTargetInContext(c1) catch null) {
                if (ts2 := client.createTargetInContext(c2) catch null) {
                    const sid1 = ts1.sessionId();
                    const sid2 = ts2.sessionId();
                    const nav1 = client.gotoDomContentLoadedOn(sid1, "https://ks.invalid/__fixtures/lifecycle.html", 30_000);
                    const sc1 = setStorageCookie(*client, alloc, sid1, c1, "ctx1", false);
                    const nav2 = client.gotoDomContentLoadedOn(sid2, "https://ks.invalid/__fixtures/lifecycle.html", 30_000);
                    const sc2 = setStorageCookie(*client, alloc, sid2, c2, "ctx2", false);

                    let storage_ok = false;
                    if (g1 := getStorageCookies(*client, alloc, sid1, c1)) {
                        defer alloc.free(g1);
                        if (g2 := getStorageCookies(*client, alloc, sid2, c2)) {
                            defer alloc.free(g2);
                            storage_ok = std.mem.indexOf(u8, g1, "\"value\":\"ctx1\"") != null &&
                                std.mem.indexOf(u8, g2, "\"value\":\"ctx2\"") != null;
                        }
                    }

                    let fetch_ok = false;
                    const e1 = client.evaluateOn(sid1, "fetch('/__fixtures/echo-headers.json').then((r) => r.json()).then((j) => j.cookie ?? '')") catch "";
                    const e2 = client.evaluateOn(sid2, "fetch('/__fixtures/echo-headers.json').then((r) => r.json()).then((j) => j.cookie ?? '')") catch "";
                    if (e1.len > 0 && e2.len > 0) {
                        fetch_ok = std.mem.indexOf(u8, e1, "who=ctx1") != null &&
                            std.mem.indexOf(u8, e2, "who=ctx2") != null;
                    }
                    if (e1.len > 0) alloc.free(e1);
                    if (e2.len > 0) alloc.free(e2);

                    const nc1 = client.sendWithSession(sid1, "Network.setCookie", "{\"name\":\"network\",\"value\":\"ctx1\",\"url\":\"https://ks.invalid/\"}") catch "";
                    const nc2 = client.sendWithSession(sid2, "Network.setCookie", "{\"name\":\"network\",\"value\":\"ctx2\",\"url\":\"https://ks.invalid/\"}") catch "";
                    if (nc1.len > 0) alloc.free(nc1);
                    if (nc2.len > 0) alloc.free(nc2);

                    let net_ok = false;
                    const ng1 = client.sendWithSession(sid1, "Network.getCookies", "{}") catch "";
                    const ng2 = client.sendWithSession(sid2, "Network.getCookies", "{}") catch "";
                    if (ng1.len > 0 && ng2.len > 0) {
                        net_ok = std.mem.indexOf(u8, ng1, "\"value\":\"ctx1\"") != null &&
                            std.mem.indexOf(u8, ng2, "\"value\":\"ctx2\"") != null;
                    }
                    if (ng1.len > 0) alloc.free(ng1);
                    if (ng2.len > 0) alloc.free(ng2);

                    const clr = client.sendWithSession(sid1, "Network.clearBrowserCookies", "{}") catch "";
                    if (clr.len > 0) alloc.free(clr);

                    let clear_ok = false;
                    if (ac1 := getStorageCookies(*client, alloc, sid1, c1)) {
                        defer alloc.free(ac1);
                        if (ac2 := getStorageCookies(*client, alloc, sid2, c2)) {
                            defer alloc.free(ac2);
                            clear_ok = std.mem.indexOf(u8, ac1, "\"name\":\"network\"") == null &&
                                std.mem.indexOf(u8, ac2, "\"value\":\"ctx2\"") != null;
                        }
                    }

                    ok = nav1 && sc1 && nav2 && sc2 && storage_ok && fetch_ok && net_ok && clear_ok;
                }
            }
        }
        if (c1.len > 0) {
            * = client.disposeBrowserContext(c1);
            alloc.free(c1);
        }
        if (c2.len > 0) {
            * = client.disposeBrowserContext(c2);
            alloc.free(c2);
        }
        checkCase("e2e_browser_context", *passed, *failed, c1_name, ok);
    }

    // Case 2: Network events retain their target attribution while a sibling navigates
    const c2_name = "Network events retain their target attribution while a sibling navigates";
    if (shouldRunCase(case_filter, c2_name)) {
        let ok = false;
        const c1 = client.createBrowserContext() catch "";
        const c2 = client.createBrowserContext() catch "";
        if (c1.len > 0 && c2.len > 0) {
            if (ts1 := client.createTargetInContext(c1) catch null) {
                if (ts2 := client.createTargetInContext(c2) catch null) {
                    const sid1 = ts1.sessionId();
                    const sid2 = ts2.sessionId();
                    const ne1 = client.sendWithSession(sid1, "Network.enable", "{}") catch "";
                    const ne2 = client.sendWithSession(sid2, "Network.enable", "{}") catch "";
                    if (ne1.len > 0) alloc.free(ne1);
                    if (ne2.len > 0) alloc.free(ne2);

                    const g1 = client.gotoDomContentLoadedOn(sid1, "https://ks.invalid/__fixtures/lifecycle.html", 30_000);
                    const g2 = client.gotoDomContentLoadedOn(sid2, "https://ks.invalid/__fixtures/lifecycle.html", 30_000);
                    client.clearEvents();

                    if (g1 && g2) {
                        const slow_url = "https://ks.invalid/__fixtures/slow-headers-red.png?ms=300&scope=cp-batch70";
                        const expr_json =
                            "{\"expression\":\"fetch(\\\"https://ks.invalid/__fixtures/slow-headers-red.png?ms=300&scope=cp-batch70\\\").then((r) => r.arrayBuffer()).then((b) => b.byteLength)\",\"returnByValue\":true,\"awaitPromise\":true}";
                        if (fetch_id := client.sendAsync(sid1, "Runtime.evaluate", expr_json) catch null) {
                            let req_fid_buf: [128]u8 = undefined;
                            let req_lid_buf: [128]u8 = undefined;
                            let req_fid: []const u8 = "";
                            let req_lid: []const u8 = "";

                            const t0 = nowMs();
                            while ((nowMs() - t0) < 10_000) {
                                if (fid := findEventField(*client, sid1, "\"Network.requestWillBeSent\"", slow_url, "frameId", &req_fid_buf)) {
                                    req_fid = fid;
                                    if (lid := findEventField(*client, sid1, "\"Network.requestWillBeSent\"", slow_url, "loaderId", &req_lid_buf)) {
                                        req_lid = lid;
                                    }
                                    break;
                                }
                                const probe = client.evaluateOn(sid2, "1") catch "";
                                if (probe.len > 0) alloc.free(probe);
                                sleepMs(20);
                            }

                            const nav_sib = client.gotoDomContentLoadedOn(sid2, "https://ks.invalid/__fixtures/lifecycle.html?scope=cp-batch70", 30_000);
                            const fetch_res = client.recvById(fetch_id, 512) catch "";
                            if (fetch_res.len > 0) alloc.free(fetch_res);

                            let resp_fid_buf: [128]u8 = undefined;
                            let resp_lid_buf: [128]u8 = undefined;
                            let resp_fid: []const u8 = "";
                            let resp_lid: []const u8 = "";

                            const t1 = nowMs();
                            while ((nowMs() - t1) < 10_000) {
                                if (fid := findEventField(*client, sid1, "\"Network.responseReceived\"", slow_url, "frameId", &resp_fid_buf)) {
                                    resp_fid = fid;
                                    if (lid := findEventField(*client, sid1, "\"Network.responseReceived\"", slow_url, "loaderId", &resp_lid_buf)) {
                                        resp_lid = lid;
                                    }
                                    break;
                                }
                                const probe = client.evaluateOn(sid2, "1") catch "";
                                if (probe.len > 0) alloc.free(probe);
                                sleepMs(20);
                            }

                            const leaked = hasEventFor(*client, sid2, "\"Network.responseReceived\"", slow_url);
                            ok = nav_sib && req_fid.len > 0 && resp_fid.len > 0 &&
                                std.mem.eql(u8, req_fid, resp_fid) &&
                                std.mem.eql(u8, req_lid, resp_lid) &&
                                !leaked;
                        }
                    }
                }
            }
        }
        if (c1.len > 0) {
            * = client.disposeBrowserContext(c1);
            alloc.free(c1);
        }
        if (c2.len > 0) {
            * = client.disposeBrowserContext(c2);
            alloc.free(c2);
        }
        checkCase("e2e_browser_context", *passed, *failed, c2_name, ok);
    }

    // Case 3: pre-navigate fetches route to the owning context's jar
    const c3_name = "pre-navigate fetches route to the owning context's jar";
    if (shouldRunCase(case_filter, c3_name)) {
        let ok = false;
        const c1 = client.createBrowserContext() catch "";
        const c2 = client.createBrowserContext() catch "";
        if (c1.len > 0 && c2.len > 0) {
            if (ts1 := client.createTargetInContext(c1) catch null) {
                if (ts2 := client.createTargetInContext(c2) catch null) {
                    const sid1 = ts1.sessionId();
                    const sid2 = ts2.sessionId();
                    const sc1 = setStorageCookie(*client, alloc, sid1, c1, "ctx1", true);
                    const sc2 = setStorageCookie(*client, alloc, sid2, c2, "ctx2", true);
                    if (sc1 && sc2) {
                        const r = client.evaluateOn(
                            sid1,
                            "fetch('https://ks.invalid/__fixtures/echo-headers.json', { credentials: 'include' }).then((r) => r.json()).then((j) => j.cookie ?? '')",
                        ) catch "";
                        if (r.len > 0) {
                            defer alloc.free(r);
                            ok = std.mem.indexOf(u8, r, "who=ctx1") != null &&
                                std.mem.indexOf(u8, r, "ctx2") == null;
                        }
                    }
                }
            }
        }
        if (c1.len > 0) {
            * = client.disposeBrowserContext(c1);
            alloc.free(c1);
        }
        if (c2.len > 0) {
            * = client.disposeBrowserContext(c2);
            alloc.free(c2);
        }
        checkCase("e2e_browser_context", *passed, *failed, c3_name, ok);
    }

    // Case 4: disposeBrowserContext closes its pages and drops the jar
    const c4_name = "disposeBrowserContext closes its pages and drops the jar";
    if (shouldRunCase(case_filter, c4_name)) {
        let ok = false;
        const ctx = client.createBrowserContext() catch "";
        if (ctx.len > 0) {
            defer alloc.free(ctx);
            if (ts := client.createTargetInContext(ctx) catch null) {
                const sid = ts.sessionId();
                const tid = ts.targetId();
                const nav_ok = client.gotoDomContentLoadedOn(sid, "https://ks.invalid/__fixtures/lifecycle.html", 30_000);
                let alive_before = false;
                const t_before = client.sendRoot("Target.getTargets", "{}") catch "";
                if (t_before.len > 0) {
                    alive_before = std.mem.indexOf(u8, t_before, tid) != null;
                    alloc.free(t_before);
                }
                const disposed = client.disposeBrowserContext(ctx);
                let closed_after = false;
                const t_after = client.sendRoot("Target.getTargets", "{}") catch "";
                if (t_after.len > 0) {
                    closed_after = std.mem.indexOf(u8, t_after, tid) == null;
                    alloc.free(t_after);
                }
                ok = nav_ok && alive_before && disposed && closed_after;
            }
        }
        checkCase("e2e_browser_context", *passed, *failed, c4_name, ok);
    }

    // Case 5: Storage cookies on an unknown browserContextId rejects, not the default jar
    const c5_name = "Storage cookies on an unknown browserContextId rejects, not the default jar";
    if (shouldRunCase(case_filter, c5_name)) {
        let ok1 = false;
        let ok2 = false;
        const r1 = client.send("Storage.getCookies", "{\"browserContextId\":\"ctx-nonexistent\"}") catch "";
        if (r1.len > 0) {
            ok1 = std.mem.indexOf(u8, r1, "\"error\"") != null && containsIgnoreCase(r1, "browser context");
            alloc.free(r1);
        }
        const r2 = client.send(
            "Storage.setCookies",
            "{\"browserContextId\":\"ctx-nonexistent\",\"cookies\":[{\"name\":\"x\",\"value\":\"y\",\"domain\":\"ks.invalid\",\"path\":\"/\"}]}",
        ) catch "";
        if (r2.len > 0) {
            ok2 = std.mem.indexOf(u8, r2, "\"error\"") != null && containsIgnoreCase(r2, "browser context");
            alloc.free(r2);
        }
        checkCase("e2e_browser_context", *passed, *failed, c5_name, ok1 && ok2);
    }

    std.debug.print("[e2e_browser_context] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
