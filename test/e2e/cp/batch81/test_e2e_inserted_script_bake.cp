import {
    CdpClient,
    checkCase,
    shouldRunCase,
    extractJsonString,
    openLocalServerSocket,
    pollAccept,
    readFd,
    writeAllFd,
    closeFd,
    readLocalFileAlloc,
    nowMs,
    sleepMs,
} from "./batch81_helpers";

const CAP_SCRIPTS_HOSTILE: []const u8 =
    "window.__insertedNative = typeof Error.captureStackTrace === \"function\";\n" ++
    "window.__insertedRuns = 1;\n" ++
    "window.__hostileResult = \"pending\";\n" ++
    "import(\"file:///bundle/internal-state.js\").then(function (ns) {\n" ++
    "  window.__hostileResult = typeof ns.getInternalState;\n" ++
    "}, function () { window.__hostileResult = \"refused\"; });\n";

struct ProbeEntry {
    key_buf: [64]u8 = undefined,
    key_len: usize = 0,
    hits: u32 = 0,
    hdr_count: usize = 0,
    has_hdr: [16]bool = undefined,
    hdr_lens: [16]usize = undefined,
    hdr_vals: [16][64]u8 = undefined,
}

struct BakeServerCtx {
    listen_fd: i32,
    stop: bool = false,
    entries: [32]ProbeEntry = undefined,
    entry_count: usize = 0,
}

fn findOrAddEntry(ctx: *BakeServerCtx, key: []const u8): *ProbeEntry? {
    let i: usize = 0;
    while (i < ctx.entry_count) : (i += 1) {
        const k = ctx.entries[i].key_buf[0..ctx.entries[i].key_len];
        if (std.mem.eql(u8, k, key)) {
            return *ctx.entries[i];
        }
    }
    if (ctx.entry_count >= ctx.entries.len) return null;
    const idx = ctx.entry_count;
    ctx.entry_count += 1;
    const n = @min(key.len, ctx.entries[idx].key_buf.len);
    @memcpy(ctx.entries[idx].key_buf[0..n], key[0..n]);
    ctx.entries[idx].key_len = n;
    ctx.entries[idx].hits = 0;
    ctx.entries[idx].hdr_count = 0;
    return *ctx.entries[idx];
}

fn findEntry(ctx: *BakeServerCtx, key: []const u8): *ProbeEntry? {
    let i: usize = 0;
    while (i < ctx.entry_count) : (i += 1) {
        const k = ctx.entries[i].key_buf[0..ctx.entries[i].key_len];
        if (std.mem.eql(u8, k, key)) {
            return *ctx.entries[i];
        }
    }
    return null;
}

fn parseReqPath(req: []const u8): ([]const u8)? {
    const line_end = std.mem.indexOf(u8, req, "\r\n") orelse req.len;
    const first_line = req[0..line_end];
    const sp1 = std.mem.indexOfScalar(u8, first_line, ' ') orelse return null;
    const rest = first_line[sp1 + 1..];
    const sp2 = std.mem.indexOfScalar(u8, rest, ' ') orelse return null;
    let target = rest[0..sp2];
    if (q := std.mem.indexOfScalar(u8, target, '?')) {
        target = target[0..q];
    }
    return target;
}

fn extractHeaderVal(req: []const u8, name: []const u8): ([]const u8)? {
    let it = std.mem.splitSequence(u8, req, "\r\n");
    * = it.next();
    while (line := it.next()) {
        if (line.len == 0) break;
        const colon = std.mem.indexOfScalar(u8, line, ':') orelse continue;
        const hname = std.mem.trim(u8, line[0..colon], " \t");
        if (std.ascii.eqlIgnoreCase(hname, name)) {
            return std.mem.trim(u8, line[colon + 1..], " \t");
        }
    }
    return null;
}

fn sendHttpResp(cfd: i32, status: []const u8, ctype: []const u8, extra_hdr: []const u8, body: []const u8) {
    let hdr_buf: [512]u8 = undefined;
    const hdr = std.fmt.bufPrint(
        &hdr_buf,
        "HTTP/1.1 {s}\r\nContent-Type: {s}\r\nAccess-Control-Allow-Origin: *\r\nCache-Control: no-store\r\n{s}Connection: close\r\nContent-Length: {d}\r\n\r\n",
        .{ status, ctype, extra_hdr, body.len },
    ) catch return;
    writeAllFd(cfd, hdr);
    writeAllFd(cfd, body);
}

fn bakeServerThread(ctx: *BakeServerCtx) {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let req_buf: [8192]u8 = undefined;
    let count: u32 = 0;
    while (!ctx.stop && count < 512) {
        const cfd = pollAccept(ctx.listen_fd, 50);
        if (cfd < 0) continue;
        count += 1;
        const n = readFd(cfd, &req_buf);
        const req = req_buf[0..n];

        if (target := parseReqPath(req)) {
            if (std.mem.eql(u8, target, "/__fixtures/inserted-bake.html")) {
                if (body := readLocalFileAlloc(alloc, "e2e/page/inserted-bake.html")) {
                    defer alloc.free(body);
                    sendHttpResp(cfd, "200 OK", "text/html; charset=utf-8", "", body);
                    closeFd(cfd);
                    continue;
                }
            }
            if (std.mem.eql(u8, target, "/__fixtures/inserted-bake.js")) {
                if (body := readLocalFileAlloc(alloc, "e2e/page/inserted-bake.js")) {
                    defer alloc.free(body);
                    sendHttpResp(cfd, "200 OK", "application/javascript", "", body);
                    closeFd(cfd);
                    continue;
                }
            }
            if (std.mem.startsWith(u8, target, "/__fixtures/inserted-probe/")) {
                const rest = target["/__fixtures/inserted-probe/".len..];
                if (slash := std.mem.indexOfScalar(u8, rest, '/')) {
                    const mode = rest[0..slash];
                    let file = rest[slash + 1..];
                    if (std.mem.endsWith(u8, file, ".js")) {
                        file = file[0..file.len - 3];
                    }
                    if (entry := findOrAddEntry(ctx, file)) {
                        entry.hits += 1;
                        const hit = entry.hits;
                        if (entry.hdr_count < 16) {
                            const hidx = entry.hdr_count;
                            entry.hdr_count += 1;
                            if (hv := extractHeaderVal(req, "x-probe-secret")) {
                                entry.has_hdr[hidx] = true;
                                const hn = @min(hv.len, 64);
                                @memcpy(entry.hdr_vals[hidx][0..hn], hv[0..hn]);
                                entry.hdr_lens[hidx] = hn;
                            } else {
                                entry.has_hdr[hidx] = false;
                                entry.hdr_lens[hidx] = 0;
                            }
                        }

                        if (hit > 1 && std.mem.eql(u8, mode, "gone")) {
                            sendHttpResp(cfd, "404 Not Found", "text/plain", "", "gone");
                            closeFd(cfd);
                            continue;
                        }
                        if (hit > 1 && std.mem.eql(u8, mode, "slow")) {
                            sleepMs(3500);
                        }
                        let extra_buf: [128]u8 = undefined;
                        let extra: []const u8 = "";
                        if (hit > 1 && std.mem.eql(u8, mode, "stable")) {
                            extra = std.fmt.bufPrint(&extra_buf, "Set-Cookie: probe_{s}={d}; Path=/\r\n", .{ file, hit }) catch "";
                        }

                        if (hit > 1 && std.mem.eql(u8, mode, "hostile")) {
                            sendHttpResp(cfd, "200 OK", "application/javascript", extra, CAP_SCRIPTS_HOSTILE);
                            closeFd(cfd);
                            continue;
                        }
                        if (bake_js := readLocalFileAlloc(alloc, "e2e/page/inserted-bake.js")) {
                            defer alloc.free(bake_js);
                            if (std.mem.eql(u8, mode, "volatile")) {
                                let vbuf: std.ArrayList(u8) = .empty;
                                defer vbuf.deinit(alloc);
                                * = vbuf.appendSlice(alloc, bake_js) catch {};
                                let tail_buf: [64]u8 = undefined;
                                const tail = std.fmt.bufPrint(&tail_buf, "\n// hit {d}\n", .{hit}) catch "";
                                * = vbuf.appendSlice(alloc, tail) catch {};
                                sendHttpResp(cfd, "200 OK", "application/javascript", extra, vbuf.items);
                            } else {
                                sendHttpResp(cfd, "200 OK", "application/javascript", extra, bake_js);
                            }
                            closeFd(cfd);
                            continue;
                        }
                    }
                }
            }
            if (std.mem.startsWith(u8, target, "/__fixtures/inserted-probe-hits/")) {
                const key = target["/__fixtures/inserted-probe-hits/".len..];
                let hits: u32 = 0;
                if (entry := findEntry(ctx, key)) {
                    hits = entry.hits;
                }
                let body_buf: [64]u8 = undefined;
                const body = std.fmt.bufPrint(&body_buf, "{{\"hits\":{d}}}", .{hits}) catch "{\"hits\":0}";
                sendHttpResp(cfd, "200 OK", "application/json", "", body);
                closeFd(cfd);
                continue;
            }
            if (std.mem.startsWith(u8, target, "/__fixtures/inserted-probe-headers/")) {
                const key = target["/__fixtures/inserted-probe-headers/".len..];
                let out: std.ArrayList(u8) = .empty;
                defer out.deinit(alloc);
                * = out.appendSlice(alloc, "{\"headers\":[") catch {};
                if (entry := findEntry(ctx, key)) {
                    let i: usize = 0;
                    while (i < entry.hdr_count) : (i += 1) {
                        if (i > 0) * = out.appendSlice(alloc, ",") catch {};
                        if (entry.has_hdr[i]) {
                            * = out.appendSlice(alloc, "\"") catch {};
                            * = out.appendSlice(alloc, entry.hdr_vals[i][0..entry.hdr_lens[i]]) catch {};
                            * = out.appendSlice(alloc, "\"") catch {};
                        } else {
                            * = out.appendSlice(alloc, "null") catch {};
                        }
                    }
                }
                * = out.appendSlice(alloc, "]}") catch {};
                sendHttpResp(cfd, "200 OK", "application/json", "", out.items);
                closeFd(cfd);
                continue;
            }
        }
        sendHttpResp(cfd, "404 Not Found", "text/plain", "", "not found");
        closeFd(cfd);
    }
}

fn loadBake(client: *CdpClient, url: []const u8): bool {
    if (!client.gotoDomContentLoaded(url, 30000)) return false;
    return client.waitForEvalTrue("document.title.startsWith('BAKE:')", 30000);
}

fn loadBakeWithSid(client: *CdpClient, sid: []const u8, url: []const u8): bool {
    let nav_buf: [512]u8 = undefined;
    const nav_params = std.fmt.bufPrint(&nav_buf, "{{\"url\":\"{s}\"}}", .{url}) catch return false;
    const nav_res = client.sendWithSession(sid, "Page.navigate", nav_params) catch return false;
    client.alloc.free(nav_res);
    const t0 = nowMs();
    while ((nowMs() - t0) < 30000) {
        const res = client.sendWithSession(
            sid,
            "Runtime.evaluate",
            "{\"expression\":\"document.title.startsWith('BAKE:')\",\"returnByValue\":true}",
        ) catch return false;
        const ok = std.mem.indexOf(u8, res, "\"value\":true") != null;
        client.alloc.free(res);
        if (ok) return true;
        sleepMs(50);
    }
    return false;
}

fn evalTitleWithSid(client: *CdpClient, sid: []const u8, needle: []const u8): bool {
    const res = client.sendWithSession(
        sid,
        "Runtime.evaluate",
        "{\"expression\":\"document.title\",\"returnByValue\":true}",
    ) catch return false;
    defer client.alloc.free(res);
    return std.mem.indexOf(u8, res, needle) != null;
}

fn probeHits(client: *CdpClient, key: []const u8, expected: u32): bool {
    let expr_buf: [256]u8 = undefined;
    const expr = std.fmt.bufPrint(
        &expr_buf,
        "fetch('/__fixtures/inserted-probe-hits/{s}').then(r => r.json()).then(b => b.hits === {d})",
        .{ key, expected },
    ) catch return false;
    return client.evalTrue(expr);
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    const http_port: u16 = 20740;
    const sfd = openLocalServerSocket(http_port);
    if (sfd < 0) {
        std.debug.print("[e2e_inserted_script_bake] bind/listen error on port {d}\n", .{http_port});
        return false;
    }

    let srv_ctx = BakeServerCtx{ listen_fd: sfd, stop: false };
    const srv_th = std.Thread.spawn(.{}, bakeServerThread, .{&srv_ctx}) catch {
        closeFd(sfd);
        return false;
    };
    defer {
        srv_ctx.stop = true;
        srv_th.join();
        closeFd(sfd);
    }

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_inserted_script_bake] launch error: {any}\n", .{e});
        return false;
    };
    defer {
        client.close();
        client.deinit();
    }

    const base_url = "http://127.0.0.1:20740/__fixtures/inserted-bake.html";

    // Case 1
    if (shouldRunCase(case_filter, "inserted-script-runs-natively-on-next-navigate")) {
        let ok = loadBake(*client, base_url);
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  if (!document.title.startsWith('BAKE:{')) return false;" ++
                "  const d = JSON.parse(document.title.slice(5));" ++
                "  return d.native === false && d.runs === 1 && d.hello === 'hi' && d.current === '/__fixtures/inserted-bake.js' && JSON.stringify(d.strict) === '[true,true]';" ++
                "})()",
            );
        }
        if (ok) ok = loadBake(*client, base_url);
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  if (!document.title.startsWith('BAKE:{')) return false;" ++
                "  const d = JSON.parse(document.title.slice(5));" ++
                "  return d.native === true && d.runs === 1 && d.hello === 'hi' && d.current === '/__fixtures/inserted-bake.js' && JSON.stringify(d.strict) === '[true,true]';" ++
                "})()",
            );
        }
        checkCase("e2e_inserted_script_bake", *passed, *failed, "inserted-script-runs-natively-on-next-navigate", ok);
    }

    // Case 2
    if (shouldRunCase(case_filter, "volatile-script-stops-being-prefetched")) {
        const key = "volatile-case2";
        const url = "http://127.0.0.1:20740/__fixtures/inserted-bake.html?src=%2F__fixtures%2Finserted-probe%2Fvolatile%2Fvolatile-case2.js";
        let ok = loadBake(*client, url);
        if (ok) ok = loadBake(*client, url);
        if (ok) ok = probeHits(*client, key, 3);
        if (ok) ok = loadBake(*client, url);
        if (ok) ok = probeHits(*client, key, 4);
        checkCase("e2e_inserted_script_bake", *passed, *failed, "volatile-script-stops-being-prefetched", ok);
    }

    // Case 3
    if (shouldRunCase(case_filter, "gone-script-stops-being-prefetched")) {
        const key = "gone-case3";
        const url = "http://127.0.0.1:20740/__fixtures/inserted-bake.html?src=%2F__fixtures%2Finserted-probe%2Fgone%2Fgone-case3.js";
        const none_url = "http://127.0.0.1:20740/__fixtures/inserted-bake.html?src=none";
        let ok = loadBake(*client, url);
        if (ok) ok = loadBake(*client, none_url);
        if (ok) ok = probeHits(*client, key, 2);
        if (ok) ok = loadBake(*client, none_url);
        if (ok) ok = probeHits(*client, key, 2);
        checkCase("e2e_inserted_script_bake", *passed, *failed, "gone-script-stops-being-prefetched", ok);
    }

    // Case 4
    if (shouldRunCase(case_filter, "learned-script-cannot-import-private-sibling")) {
        const url = "http://127.0.0.1:20740/__fixtures/inserted-bake.html?src=%2F__fixtures%2Finserted-probe%2Fhostile%2Fhostile-case4.js";
        let ok = loadBake(*client, url);
        if (ok) ok = loadBake(*client, url);
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  if (!document.title.startsWith('BAKE:{')) return false;" ++
                "  const d = JSON.parse(document.title.slice(5));" ++
                "  return d.native === true && d.runs === 1;" ++
                "})()",
            );
        }
        if (ok) {
            ok = client.waitForEvalTrue("Reflect.get(window, '__hostileResult') === 'refused'", 10000);
        }
        checkCase("e2e_inserted_script_bake", *passed, *failed, "learned-script-cannot-import-private-sibling", ok);
    }

    // Case 5
    if (shouldRunCase(case_filter, "script-learned-in-one-context-not-baked-in-another")) {
        // Use two fresh browser contexts so Case 1's bake in the default context does not leak here.
        let ok = true;
        let bc1_buf: [128]u8 = undefined;
        let bc1_id: []const u8 = "";
        let sid1_buf: [128]u8 = undefined;
        let sid1: []const u8 = "";
        let bc2_buf: [128]u8 = undefined;
        let bc2_id: []const u8 = "";

        if (bcr1 := client.sendRoot("Target.createBrowserContext", "{}") catch null) {
            defer alloc.free(bcr1);
            if (id := extractJsonString(bcr1, "browserContextId")) {
                const n = @min(id.len, bc1_buf.len);
                @memcpy(bc1_buf[0..n], id[0..n]);
                bc1_id = bc1_buf[0..n];
            } else ok = false;
        } else ok = false;

        if (ok) {
            let ct1_buf: [256]u8 = undefined;
            const ct1_params = std.fmt.bufPrint(&ct1_buf, "{{\"url\":\"about:blank\",\"browserContextId\":\"{s}\"}}", .{bc1_id}) catch "";
            if (ctr1 := client.sendRoot("Target.createTarget", ct1_params) catch null) {
                defer alloc.free(ctr1);
                if (tid1 := extractJsonString(ctr1, "targetId")) {
                    let at1_buf: [256]u8 = undefined;
                    const at1_params = std.fmt.bufPrint(&at1_buf, "{{\"targetId\":\"{s}\",\"flatten\":true}}", .{tid1}) catch "";
                    if (atr1 := client.sendRoot("Target.attachToTarget", at1_params) catch null) {
                        defer alloc.free(atr1);
                        if (s1 := extractJsonString(atr1, "sessionId")) {
                            const n = @min(s1.len, sid1_buf.len);
                            @memcpy(sid1_buf[0..n], s1[0..n]);
                            sid1 = sid1_buf[0..n];
                        } else ok = false;
                    } else ok = false;
                } else ok = false;
            } else ok = false;
        }

        if (ok) {
            ok = loadBakeWithSid(*client, sid1, base_url);
            if (ok) ok = evalTitleWithSid(*client, sid1, "\\\"native\\\":false");
        }

        if (ok) {
            if (bcr2 := client.sendRoot("Target.createBrowserContext", "{}") catch null) {
                defer alloc.free(bcr2);
                if (id := extractJsonString(bcr2, "browserContextId")) {
                    const n = @min(id.len, bc2_buf.len);
                    @memcpy(bc2_buf[0..n], id[0..n]);
                    bc2_id = bc2_buf[0..n];
                } else ok = false;
            } else ok = false;
        }

        if (ok) {
            let ct2_buf: [256]u8 = undefined;
            const ct2_params = std.fmt.bufPrint(&ct2_buf, "{{\"url\":\"about:blank\",\"browserContextId\":\"{s}\"}}", .{bc2_id}) catch "";
            if (ctr2 := client.sendRoot("Target.createTarget", ct2_params) catch null) {
                defer alloc.free(ctr2);
                if (tid2 := extractJsonString(ctr2, "targetId")) {
                    let at2_buf: [256]u8 = undefined;
                    const at2_params = std.fmt.bufPrint(&at2_buf, "{{\"targetId\":\"{s}\",\"flatten\":true}}", .{tid2}) catch "";
                    if (atr2 := client.sendRoot("Target.attachToTarget", at2_params) catch null) {
                        defer alloc.free(atr2);
                        if (sid2 := extractJsonString(atr2, "sessionId")) {
                            ok = loadBakeWithSid(*client, sid2, base_url);
                            if (ok) ok = evalTitleWithSid(*client, sid2, "\\\"native\\\":false");
                        } else ok = false;
                    } else ok = false;
                } else ok = false;
            } else ok = false;
        }

        if (bc2_id.len > 0) {
            let disp2_buf: [256]u8 = undefined;
            const disp2_params = std.fmt.bufPrint(&disp2_buf, "{{\"browserContextId\":\"{s}\"}}", .{bc2_id}) catch "";
            if (dr2 := client.sendRoot("Target.disposeBrowserContext", disp2_params) catch null) {
                alloc.free(dr2);
            }
        }

        if (ok) {
            ok = loadBakeWithSid(*client, sid1, base_url);
            if (ok) ok = evalTitleWithSid(*client, sid1, "\\\"native\\\":true");
        }

        if (bc1_id.len > 0) {
            let disp1_buf: [256]u8 = undefined;
            const disp1_params = std.fmt.bufPrint(&disp1_buf, "{{\"browserContextId\":\"{s}\"}}", .{bc1_id}) catch "";
            if (dr1 := client.sendRoot("Target.disposeBrowserContext", disp1_params) catch null) {
                alloc.free(dr1);
            }
        }

        checkCase("e2e_inserted_script_bake", *passed, *failed, "script-learned-in-one-context-not-baked-in-another", ok);
    }

    // Case 6
    if (shouldRunCase(case_filter, "slow-learned-script-does-not-hold-up-next-navigate")) {
        const url = "http://127.0.0.1:20740/__fixtures/inserted-bake.html?src=%2F__fixtures%2Finserted-probe%2Fslow%2Fslow-case6.js";
        const none_url = "http://127.0.0.1:20740/__fixtures/inserted-bake.html?src=none";
        let ok = loadBake(*client, url);
        if (ok) {
            const t0 = nowMs();
            ok = loadBake(*client, none_url);
            if ((nowMs() - t0) >= 3000) ok = false;
        }
        checkCase("e2e_inserted_script_bake", *passed, *failed, "slow-learned-script-does-not-hold-up-next-navigate", ok);
    }

    // Case 7
    if (shouldRunCase(case_filter, "speculative-prefetch-not-reported-as-page-request")) {
        const key = "stable-case7";
        const url = "http://127.0.0.1:20740/__fixtures/inserted-bake.html?src=%2F__fixtures%2Finserted-probe%2Fstable%2Fstable-case7.js";
        const none_url = "http://127.0.0.1:20740/__fixtures/inserted-bake.html?src=none";
        let ok = loadBake(*client, url);
        if (ok) {
            const ne = client.send("Network.enable", "{}") catch null;
            if (res := ne) alloc.free(res) else ok = false;
        }
        if (ok) {
            client.setCaptureEvents(true);
            client.clearEvents();
            ok = loadBake(*client, none_url);
            if (ok) {
                for (ev of client.events.items) {
                    if (std.mem.indexOf(u8, ev, "Network.requestWillBeSent") != null &&
                        std.mem.indexOf(u8, ev, "/inserted-probe/") != null) {
                        ok = false;
                    }
                }
            }
            client.setCaptureEvents(false);
            client.clearEvents();
            if (ok) {
                const ck = client.send("Network.getAllCookies", "{}") catch null;
                if (res := ck) {
                    defer alloc.free(res);
                    if (std.mem.indexOf(u8, res, "probe_stable-case7") != null) ok = false;
                } else {
                    ok = false;
                }
            }
            if (ok) ok = probeHits(*client, key, 2);
        }
        checkCase("e2e_inserted_script_bake", *passed, *failed, "speculative-prefetch-not-reported-as-page-request", ok);
    }

    // Case 8
    if (shouldRunCase(case_filter, "speculative-prefetch-does-not-go-around-fetch-interception")) {
        const key = "stable-case8";
        const url = "http://127.0.0.1:20740/__fixtures/inserted-bake.html?src=%2F__fixtures%2Finserted-probe%2Fstable%2Fstable-case8.js";
        const none_url = "http://127.0.0.1:20740/__fixtures/inserted-bake.html?src=none";
        let ok = loadBake(*client, url);
        if (ok) {
            const fe = client.send("Fetch.enable", "{\"patterns\":[{}]}") catch null;
            if (res := fe) alloc.free(res) else ok = false;
        }
        if (ok) {
            client.setCaptureEvents(true);
            client.clearEvents();
            let nav_buf: [512]u8 = undefined;
            const nav_params = std.fmt.bufPrint(&nav_buf, "{{\"url\":\"{s}\"}}", .{none_url}) catch "";
            const nav_id = client.sendRaw(client.sessionId(), "Page.navigate", nav_params) catch -1;
            if (nav_id < 0) {
                ok = false;
            } else {
                const t0 = nowMs();
                let nav_done = false;
                let title_done = false;
                while ((nowMs() - t0) < 15000 && !title_done) {
                    // Drain available frames without blocking forever
                    const frame_opt = client.tr.recvTextFrame();
                    if (frame := frame_opt) {
                        defer alloc.free(frame);
                        if (std.mem.indexOf(u8, frame, "Fetch.requestPaused") != null) {
                            if (std.mem.indexOf(u8, frame, "/inserted-probe/") != null) {
                                ok = false;
                            } else if (req_id := extractJsonString(frame, "requestId")) {
                                let cbuf: [128]u8 = undefined;
                                const cp = std.fmt.bufPrint(&cbuf, "{{\"requestId\":\"{s}\"}}", .{req_id}) catch "";
                                * = client.sendRaw(client.sessionId(), "Fetch.continueRequest", cp) catch 0;
                            }
                        } else if (!nav_done) {
                            // Check if it's Page.navigate response
                            let id_pat_buf: [32]u8 = undefined;
                            const id_pat = std.fmt.bufPrint(&id_pat_buf, "\"id\":{d}", .{nav_id}) catch "";
                            if (std.mem.indexOf(u8, frame, id_pat) != null) {
                                nav_done = true;
                            }
                        }
                    }
                    if (nav_done) {
                        if (client.evalTrue("document.title.startsWith('BAKE:')")) {
                            title_done = true;
                            break;
                        }
                    }
                    sleepMs(20);
                }
                if (!title_done) ok = false;
            }
            client.setCaptureEvents(false);
            client.clearEvents();
            if (fd := client.send("Fetch.disable", "{}") catch null) alloc.free(fd);
            if (ok) ok = probeHits(*client, key, 1);
        }
        checkCase("e2e_inserted_script_bake", *passed, *failed, "speculative-prefetch-does-not-go-around-fetch-interception", ok);
    }

    // Case 9
    if (shouldRunCase(case_filter, "speculative-prefetch-omits-extra-headers")) {
        const learned_key = "stable-case9-learned";
        const fresh_key = "stable-case9-fresh";
        const learned_url = "http://127.0.0.1:20740/__fixtures/inserted-bake.html?src=%2F__fixtures%2Finserted-probe%2Fstable%2Fstable-case9-learned.js";
        const fresh_url = "http://127.0.0.1:20740/__fixtures/inserted-bake.html?src=%2F__fixtures%2Finserted-probe%2Fstable%2Fstable-case9-fresh.js";

        let ok = true;
        if (ne := client.send("Network.enable", "{}") catch null) alloc.free(ne);
        if (eh0 := client.send("Network.setExtraHTTPHeaders", "{\"headers\":{}}") catch null) {
            alloc.free(eh0);
        } else {
            ok = false;
        }
        if (ok) ok = loadBake(*client, learned_url);
        if (ok) {
            if (eh1 := client.send("Network.setExtraHTTPHeaders", "{\"headers\":{\"x-probe-secret\":\"session\"}}") catch null) {
                alloc.free(eh1);
            } else {
                ok = false;
            }
        }
        if (ok) ok = loadBake(*client, fresh_url);
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  if (!document.title.startsWith('BAKE:{')) return false;" ++
                "  const d = JSON.parse(document.title.slice(5));" ++
                "  return d.runs === 1 && d.hello === 'hi';" ++
                "})()",
            );
        }
        if (ok) {
            ok = client.evalTrue(
                "fetch('/__fixtures/inserted-probe-headers/" ++ learned_key ++ "').then(r => r.json()).then(b => JSON.stringify(b.headers) === '[null,null]')",
            );
        }
        if (ok) {
            ok = client.evalTrue(
                "fetch('/__fixtures/inserted-probe-headers/" ++ fresh_key ++ "').then(r => r.json()).then(b => JSON.stringify(b.headers) === '[\"session\"]')",
            );
        }
        checkCase("e2e_inserted_script_bake", *passed, *failed, "speculative-prefetch-omits-extra-headers", ok);
    }

    std.debug.print("[e2e_inserted_script_bake] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
