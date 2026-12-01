import {
    CdpClient,
    checkCase,
    shouldRunCase,
    extractJsonString,
    extractJsonNumber,
    openLocalServerSocket,
    pollAccept,
    readFd,
    writeAllFd,
    closeFd,
    readLocalFileAlloc,
    nowMs,
    sleepMs,
} from "./batch81_helpers";

struct NavServerCtx {
    listen_fd: i32,
    stop: bool = false,
}

fn parseReqTarget(req: []const u8): ([]const u8)? {
    const line_end = std.mem.indexOf(u8, req, "\r\n") orelse req.len;
    const first_line = req[0..line_end];
    const sp1 = std.mem.indexOfScalar(u8, first_line, ' ') orelse return null;
    const rest = first_line[sp1 + 1..];
    const sp2 = std.mem.indexOfScalar(u8, rest, ' ') orelse return null;
    return rest[0..sp2];
}

fn parseMsQuery(target: []const u8): u32 {
    const q = std.mem.indexOfScalar(u8, target, '?') orelse return 0;
    const query = target[q + 1..];
    let it = std.mem.splitScalar(u8, query, '&');
    while (part := it.next()) {
        if (std.mem.startsWith(u8, part, "ms=")) {
            const val_str = part["ms=".len..];
            return std.fmt.parseInt(u32, val_str, 10) catch 0;
        }
    }
    return 0;
}

fn navServerThread(ctx: *NavServerCtx) {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let req_buf: [4096]u8 = undefined;
    let count: u32 = 0;
    while (!ctx.stop && count < 256) {
        const cfd = pollAccept(ctx.listen_fd, 50);
        if (cfd < 0) continue;
        count += 1;
        const n = readFd(cfd, &req_buf);
        const req = req_buf[0..n];

        if (raw_target := parseReqTarget(req)) {
            let path = raw_target;
            if (q := std.mem.indexOfScalar(u8, raw_target, '?')) {
                path = raw_target[0..q];
            }
            if (std.mem.eql(u8, path, "/__fixtures/lifecycle.html")) {
                if (body := readLocalFileAlloc(alloc, "e2e/page/lifecycle.html")) {
                    defer alloc.free(body);
                    let hdr_buf: [256]u8 = undefined;
                    const hdr = std.fmt.bufPrint(
                        &hdr_buf,
                        "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\nContent-Length: {d}\r\n\r\n",
                        .{body.len},
                    ) catch "";
                    writeAllFd(cfd, hdr);
                    writeAllFd(cfd, body);
                    closeFd(cfd);
                    continue;
                }
            }
            if (std.mem.eql(u8, path, "/__fixtures/slow-document.html")) {
                const ms = parseMsQuery(raw_target);
                if (ms > 0) sleepMs(@min(ms, 20000));
                const body = "<!doctype html><title>Slow document</title><p>arrived</p>";
                let hdr_buf: [256]u8 = undefined;
                const hdr = std.fmt.bufPrint(
                    &hdr_buf,
                    "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\nContent-Length: {d}\r\n\r\n",
                    .{body.len},
                ) catch "";
                writeAllFd(cfd, hdr);
                writeAllFd(cfd, body);
                closeFd(cfd);
                continue;
            }
        }
        writeAllFd(cfd, "HTTP/1.1 404 Not Found\r\nConnection: close\r\nContent-Length: 9\r\n\r\nnot found");
        closeFd(cfd);
    }
}

struct Point {
    x: f64,
    y: f64,
}

fn getElementCenter(client: *CdpClient, selector: []const u8): Point? {
    let expr_buf: [512]u8 = undefined;
    const expr = std.fmt.bufPrint(
        &expr_buf,
        "(() => {{ const el = document.querySelector('{s}'); if (!el) return null; const r = el.getBoundingClientRect(); return JSON.stringify({{ x: r.x + r.width / 2, y: r.y + r.height / 2 }}); }})()",
        .{selector},
    ) catch return null;
    const res = client.evaluate(expr) catch return null;
    defer client.alloc.free(res);
    const val = extractJsonString(res, "value") orelse return null;
    // val is JSON-escaped string or raw JSON substring; unescape \" to "
    let unesc: [256]u8 = undefined;
    let ui: usize = 0;
    let i: usize = 0;
    while (i < val.len && ui < unesc.len) : (i += 1) {
        if (val[i] == '\\' && i + 1 < val.len && val[i + 1] == '"') {
            unesc[ui] = '"';
            ui += 1;
            i += 1;
        } else {
            unesc[ui] = val[i];
            ui += 1;
        }
    }
    const json = unesc[0..ui];
    const x = extractJsonNumber(json, "x") orelse return null;
    const y = extractJsonNumber(json, "y") orelse return null;
    return Point{ x: x, y: y };
}

fn dispatchMouse(client: *CdpClient, etype: []const u8, x: f64, y: f64, button: []const u8, buttons: i32, click_count: i32): bool {
    let buf: [256]u8 = undefined;
    const params = if (button.len > 0)
        std.fmt.bufPrint(
            &buf,
            "{{\"type\":\"{s}\",\"x\":{d:.2},\"y\":{d:.2},\"button\":\"{s}\",\"buttons\":{d},\"clickCount\":{d}}}",
            .{ etype, x, y, button, buttons, click_count },
        ) catch return false
    else
        std.fmt.bufPrint(
            &buf,
            "{{\"type\":\"{s}\",\"x\":{d:.2},\"y\":{d:.2}}}",
            .{ etype, x, y },
        ) catch return false;
    const res = client.send("Input.dispatchMouseEvent", params) catch return false;
    defer client.alloc.free(res);
    return std.mem.indexOf(u8, res, "\"error\"") == null;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    const http_port: u16 = 20738;
    const sfd = openLocalServerSocket(http_port);
    if (sfd < 0) {
        std.debug.print("[e2e_input_navigation_reply] bind/listen error on port {d}\n", .{http_port});
        return false;
    }

    let srv_ctx = NavServerCtx{ listen_fd: sfd, stop: false };
    const srv_th = std.Thread.spawn(.{}, navServerThread, .{&srv_ctx}) catch {
        closeFd(sfd);
        return false;
    };
    defer {
        srv_ctx.stop = true;
        srv_th.join();
        closeFd(sfd);
    }

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_input_navigation_reply] launch error: {any}\n", .{e});
        return false;
    };
    defer {
        client.close();
        client.deinit();
    }

    const base_url = "http://127.0.0.1:20738/__fixtures/lifecycle.html";

    // Case 1
    if (shouldRunCase(case_filter, "link-click-replies-on-dispatch")) {
        let ok = client.gotoLoad(base_url, 15000);
        if (ok) {
            const eval_res = client.evaluate(
                "(() => {" ++
                "  const a = document.createElement('a');" ++
                "  a.id = 'slow';" ++
                "  a.href = '/__fixtures/slow-document.html?ms=3000';" ++
                "  a.textContent = 'slow';" ++
                "  a.style.cssText = 'display:block;width:120px;height:40px';" ++
                "  document.body.prepend(a);" ++
                "  return true;" ++
                "})()",
            ) catch null;
            if (res := eval_res) {
                alloc.free(res);
            } else {
                ok = false;
            }
        }
        if (ok) {
            if (pt := getElementCenter(*client, "#slow")) {
                const x = pt.x;
                const y = pt.y;
                ok = dispatchMouse(*client, "mousePressed", x, y, "left", 1, 1);
                const t0 = nowMs();
                if (ok) ok = dispatchMouse(*client, "mouseReleased", x, y, "left", 0, 1);
                const dt = nowMs() - t0;
                if (dt >= 2000) ok = false;
                if (ok) ok = dispatchMouse(*client, "mouseMoved", 1.0, 1.0, "", 0, 0);
                if (ok) {
                    ok = client.evalTrue(
                        "(location.pathname + ' ' + document.title) === '/__fixtures/slow-document.html Slow document'",
                    );
                }
            } else {
                ok = false;
            }
        }
        checkCase("e2e_input_navigation_reply", *passed, *failed, "link-click-replies-on-dispatch", ok);
    }

    // Case 2
    if (shouldRunCase(case_filter, "fragment-link-click-moves-url-on-reply")) {
        let ok = client.gotoLoad(base_url, 15000);
        if (ok) {
            const r = client.evaluate(
                "(() => {" ++
                "  const a = document.createElement('a');" ++
                "  a.id = 'frag';" ++
                "  a.href = '#later';" ++
                "  a.textContent = 'later';" ++
                "  a.style.cssText = 'display:block;width:120px;height:40px';" ++
                "  document.body.prepend(a);" ++
                "  return true;" ++
                "})()",
            ) catch null;
            if (res := r) alloc.free(res) else ok = false;
        }
        if (ok) {
            const pe = client.send("Page.enable", "{}") catch null;
            if (res := pe) alloc.free(res) else ok = false;
        }
        if (ok) {
            client.setCaptureEvents(true);
            client.clearEvents();
            if (pt := getElementCenter(*client, "#frag")) {
                ok = dispatchMouse(*client, "mousePressed", pt.x, pt.y, "left", 1, 1);
                if (ok) ok = dispatchMouse(*client, "mouseReleased", pt.x, pt.y, "left", 0, 1);
                if (ok) {
                    const ft = client.send("Page.getFrameTree", "{}") catch null;
                    if (ft_res := ft) {
                        defer alloc.free(ft_res);
                        const has_url = std.mem.indexOf(u8, ft_res, "\"url\":\"http://127.0.0.1:20738/__fixtures/lifecycle.html\"") != null;
                        const has_frag = std.mem.indexOf(u8, ft_res, "\"urlFragment\":\"#later\"") != null;
                        let started_nav = false;
                        for (ev of client.events.items) {
                            if (std.mem.indexOf(u8, ev, "Page.frameStartedNavigating") != null) {
                                started_nav = true;
                            }
                        }
                        ok = has_url && has_frag && !started_nav;
                    } else {
                        ok = false;
                    }
                }
            } else {
                ok = false;
            }
            client.setCaptureEvents(false);
            client.clearEvents();
        }
        checkCase("e2e_input_navigation_reply", *passed, *failed, "fragment-link-click-moves-url-on-reply", ok);
    }

    // Case 3
    if (shouldRunCase(case_filter, "link-click-announces-navigation-before-reply")) {
        let ok = client.gotoLoad(base_url, 15000);
        if (ok) {
            const r = client.evaluate(
                "(() => {" ++
                "  const a = document.createElement('a');" ++
                "  a.id = 'next';" ++
                "  a.href = '/__fixtures/slow-document.html?ms=1000';" ++
                "  a.textContent = 'next';" ++
                "  a.style.cssText = 'display:block;width:120px;height:40px';" ++
                "  document.body.prepend(a);" ++
                "  return true;" ++
                "})()",
            ) catch null;
            if (res := r) alloc.free(res) else ok = false;
        }
        let frame_id_buf: [128]u8 = undefined;
        let frame_id: []const u8 = "";
        if (ok) {
            const pe = client.send("Page.enable", "{}") catch null;
            if (res := pe) alloc.free(res) else ok = false;
        }
        if (ok) {
            const ft = client.send("Page.getFrameTree", "{}") catch null;
            if (ft_res := ft) {
                defer alloc.free(ft_res);
                if (fid := extractJsonString(ft_res, "id")) {
                    const n = @min(fid.len, frame_id_buf.len);
                    @memcpy(frame_id_buf[0..n], fid[0..n]);
                    frame_id = frame_id_buf[0..n];
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        if (ok) {
            if (pt := getElementCenter(*client, "#next")) {
                ok = dispatchMouse(*client, "mousePressed", pt.x, pt.y, "left", 1, 1);
                if (ok) {
                    client.setCaptureEvents(true);
                    client.clearEvents();
                    ok = dispatchMouse(*client, "mouseReleased", pt.x, pt.y, "left", 0, 1);
                    if (ok) {
                        const target_url = "http://127.0.0.1:20738/__fixtures/slow-document.html?ms=1000";
                        let req_idx: usize = 999999;
                        let start_idx: usize = 999999;
                        let loader_buf: [128]u8 = undefined;
                        let loader_id: []const u8 = "";
                        let idx: usize = 0;
                        for (ev of client.events.items) {
                            defer idx += 1;
                            if (std.mem.indexOf(u8, ev, "Page.frameRequestedNavigation") != null &&
                                std.mem.indexOf(u8, ev, "\"reason\":\"other\"") != null &&
                                std.mem.indexOf(u8, ev, target_url) != null) {
                                if (req_idx == 999999) req_idx = idx;
                            }
                            if (std.mem.indexOf(u8, ev, "Page.frameStartedNavigating") != null &&
                                std.mem.indexOf(u8, ev, "\"navigationType\":\"differentDocument\"") != null &&
                                std.mem.indexOf(u8, ev, target_url) != null) {
                                if (start_idx == 999999) {
                                    start_idx = idx;
                                    if (efid := extractJsonString(ev, "frameId")) {
                                        if (!std.mem.eql(u8, efid, frame_id)) ok = false;
                                    } else {
                                        ok = false;
                                    }
                                    if (lid := extractJsonString(ev, "loaderId")) {
                                        const n = @min(lid.len, loader_buf.len);
                                        @memcpy(loader_buf[0..n], lid[0..n]);
                                        loader_id = loader_buf[0..n];
                                    }
                                }
                            }
                        }
                        if (req_idx >= start_idx || start_idx == 999999 || loader_id.len == 0) {
                            ok = false;
                        }
                        if (ok) {
                            // Pump until Page.frameNavigated arrives for frame_id
                            let nav_matched = false;
                            const t0 = nowMs();
                            while ((nowMs() - t0) < 5000 && !nav_matched) {
                                for (ev of client.events.items) {
                                    if (std.mem.indexOf(u8, ev, "Page.frameNavigated") != null) {
                                        if (efid := extractJsonString(ev, "id")) {
                                            if (std.mem.eql(u8, efid, frame_id)) {
                                                if (elid := extractJsonString(ev, "loaderId")) {
                                                    if (std.mem.eql(u8, elid, loader_id)) {
                                                        nav_matched = true;
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                                if (!nav_matched) {
                                    const ping = client.evaluate("1") catch null;
                                    if (p := ping) alloc.free(p);
                                    sleepMs(50);
                                }
                            }
                            ok = nav_matched;
                        }
                    }
                    client.setCaptureEvents(false);
                    client.clearEvents();
                }
            } else {
                ok = false;
            }
        }
        checkCase("e2e_input_navigation_reply", *passed, *failed, "link-click-announces-navigation-before-reply", ok);
    }

    // Case 4
    if (shouldRunCase(case_filter, "enter-implicit-submit-replies-on-dispatch")) {
        let ok = client.gotoLoad(base_url, 15000);
        if (ok) {
            const r = client.evaluate(
                "(() => {" ++
                "  const form = document.createElement('form');" ++
                "  form.action = '/__fixtures/slow-document.html';" ++
                "  const input = document.createElement('input');" ++
                "  input.id = 'ms';" ++
                "  input.name = 'ms';" ++
                "  input.value = '3000';" ++
                "  form.append(input);" ++
                "  document.body.prepend(form);" ++
                "  input.focus();" ++
                "  return true;" ++
                "})()",
            ) catch null;
            if (res := r) alloc.free(res) else ok = false;
        }
        if (ok) {
            const t0 = nowMs();
            const kd = client.send(
                "Input.dispatchKeyEvent",
                "{\"type\":\"keyDown\",\"key\":\"Enter\",\"code\":\"Enter\",\"windowsVirtualKeyCode\":13,\"text\":\"\\r\"}",
            ) catch null;
            const dt = nowMs() - t0;
            if (res := kd) {
                alloc.free(res);
                if (dt >= 2000) ok = false;
            } else {
                ok = false;
            }
        }
        if (ok) {
            const ku = client.send(
                "Input.dispatchKeyEvent",
                "{\"type\":\"keyUp\",\"key\":\"Enter\",\"code\":\"Enter\",\"windowsVirtualKeyCode\":13}",
            ) catch null;
            if (res := ku) alloc.free(res) else ok = false;
        }
        if (ok) {
            ok = client.evalTrue(
                "(location.pathname + location.search + ' ' + document.title) === '/__fixtures/slow-document.html?ms=3000 Slow document'",
            );
        }
        checkCase("e2e_input_navigation_reply", *passed, *failed, "enter-implicit-submit-replies-on-dispatch", ok);
    }

    std.debug.print("[e2e_input_navigation_reply] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
