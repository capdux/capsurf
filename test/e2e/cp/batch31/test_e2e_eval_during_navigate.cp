import {
    CdpClient,
    checkCase,
    shouldRunCase,
    extractJsonString,
    appendJsonEscaped,
    htons,
    SockAddrIn,
    PollFd,
    socket,
    setsockopt,
    bind,
    listen,
    accept,
    read,
    write,
    close,
    poll,
    usleep,
} from "./batch31_helpers";
import { CdpFrameScanner } from "cap:cdp";

struct NavServerCtx {
    listen_fd: i32,
    port: u16,
    stop: bool = false,
}

fn sendHttpResp(fd: i32, status: []const u8, content_type: []const u8, body: []const u8) {
    let hdr_buf: [1024]u8 = undefined;
    const hdr = std.fmt.bufPrint(
        &hdr_buf,
        "HTTP/1.1 {s}\r\nContent-Type: {s}\r\nContent-Length: {d}\r\nConnection: close\r\n\r\n",
        .{ status, content_type, body.len },
    ) catch return;
    unsafe {
        * = write(fd, hdr.ptr, hdr.len);
        if (body.len > 0) {
            * = write(fd, body.ptr, body.len);
        }
    }
}

fn handleConn(fd: i32, port: u16) {
    defer * = close(fd);
    let req_buf: [4096]u8 = undefined;
    const n = unsafe { read(fd, &req_buf, req_buf.len) };
    if (n <= 0) return;
    const req = req_buf[0..@as(usize, @intCast(n))];
    const line_end = std.mem.indexOf(u8, req, "\r\n") orelse req.len;
    const first_line = req[0..line_end];

    let path: []const u8 = "/";
    if (sp1 := std.mem.indexOfScalar(u8, first_line, ' ')) {
        const rest = first_line[sp1 + 1..];
        if (sp2 := std.mem.indexOfScalar(u8, rest, ' ')) {
            path = rest[0..sp2];
        }
    }

    if (std.mem.startsWith(u8, path, "/__fixtures/events.html")) {
        sendHttpResp(fd, "200 OK", "text/html; charset=utf-8", "<!doctype html><title>events</title><body>events</body>");
    } else if (std.mem.startsWith(u8, path, "/__fixtures/keyboard.html")) {
        sendHttpResp(fd, "200 OK", "text/html; charset=utf-8", "<!doctype html><title>keyboard</title><body>keyboard</body>");
    } else if (std.mem.startsWith(u8, path, "/__fixtures/slow-script")) {
        * = usleep(1_500_000);
        sendHttpResp(fd, "200 OK", "application/javascript; charset=utf-8", "// slow\n");
    } else if (std.mem.startsWith(u8, path, "/__fixtures/oopif-host.html")) {
        let body_buf: [256]u8 = undefined;
        const body = std.fmt.bufPrint(
            &body_buf,
            "<!doctype html><iframe src=\"http://127.0.0.1:{d}/__fixtures/events.html\"></iframe>",
            .{port},
        ) catch return;
        sendHttpResp(fd, "200 OK", "text/html; charset=utf-8", body);
    } else {
        sendHttpResp(fd, "404 Not Found", "text/plain", "not found");
    }
}

fn serverWorker(ctx: *NavServerCtx) {
    let pfd = PollFd{ fd: ctx.listen_fd, events: 1, revents: 0 };
    while (!ctx.stop) {
        pfd.revents = 0;
        const pr = unsafe { poll(@ptrCast(&pfd), 1, 50) };
        if (pr > 0 && (pfd.revents & 1) != 0) {
            const cfd = accept(ctx.listen_fd, null, null);
            if (cfd >= 0) {
                handleConn(cfd, ctx.port);
            }
        }
    }
}

fn hasPendingId(client: *CdpClient, target_id: i64): bool {
    for (frame of client.pending_frames.items) {
        if (rid_str := CdpFrameScanner.extractTopLevelField(frame, "id", true)) {
            if (rid := CdpFrameScanner.parseFastI64(rid_str)) {
                if (rid == target_id) return true;
            }
        }
    }
    return false;
}

struct TargetSession {
    tid_len: usize,
    sid_len: usize,
}

fn newTargetSession(client: *CdpClient, tid_out: []u8, sid_out: []u8): TargetSession! {
    const created = client.sendRoot("Target.createTarget", "{\"url\":\"about:blank\"}")?;
    defer client.alloc.free(created);
    const tid = extractJsonString(created, "targetId") orelse return error.NoTargetId;
    const tid_len = @min(tid.len, tid_out.len);
    @memcpy(tid_out[0..tid_len], tid[0..tid_len]);

    let abuf: [256]u8 = undefined;
    const aparams = std.fmt.bufPrint(&abuf, "{{\"targetId\":\"{s}\",\"flatten\":true}}", .{tid_out[0..tid_len]})?;
    const attached = client.sendRoot("Target.attachToTarget", aparams)?;
    defer client.alloc.free(attached);
    const sid = extractJsonString(attached, "sessionId") orelse return error.NoSessionId;
    const sid_len = @min(sid.len, sid_out.len);
    @memcpy(sid_out[0..sid_len], sid[0..sid_len]);
    return TargetSession{ tid_len: tid_len, sid_len: sid_len };
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = 20539;
    const lfd = socket(2, 1, 0);
    if (lfd < 0) {
        std.debug.print("[e2e_eval_during_navigate] socket failed\n", .{});
        return false;
    }
    const one: i32 = 1;
    * = setsockopt(lfd, 1, 2, *one, 4);
    const zero_u8: u8 = 0;
    const saddr = SockAddrIn{
        sin_family: 2,
        sin_port: htons(http_port),
        sin_addr: 0x0100007F,
        sin_zero: [ zero_u8, zero_u8, zero_u8, zero_u8, zero_u8, zero_u8, zero_u8, zero_u8 ],
    };
    if (bind(lfd, *saddr, 16) < 0 || listen(lfd, 16) < 0) {
        * = close(lfd);
        std.debug.print("[e2e_eval_during_navigate] bind/listen failed on {d}\n", .{http_port});
        return false;
    }

    let srv_ctx = NavServerCtx{ listen_fd: lfd, port: http_port, stop: false };
    const srv_th = std.Thread.spawn(.{}, serverWorker, .{&srv_ctx}) catch {
        * = close(lfd);
        return false;
    };
    defer {
        srv_ctx.stop = true;
        srv_th.join();
        * = close(lfd);
    }

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_eval_during_navigate] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    let from_buf: [128]u8 = undefined;
    const from_url = std.fmt.bufPrint(&from_buf, "http://127.0.0.1:{d}/__fixtures/events.html", .{http_port}) catch return false;
    let to_buf: [128]u8 = undefined;
    const to_url = std.fmt.bufPrint(&to_buf, "http://127.0.0.1:{d}/__fixtures/keyboard.html", .{http_port}) catch return false;

    const probe_params = "{\"expression\":\"JSON.stringify({ doc: typeof document, url: location.href })\",\"returnByValue\":true}";

    // Case 1: Runtime.evaluate racing a second navigate never sees a document-less isolate
    if (shouldRunCase(case_filter, "Runtime.evaluate-racing-navigate-never-sees-document-less-isolate")) {
        let ok = client.navigate(from_url);
        if (ok) {
            let nav_pbuf: [256]u8 = undefined;
            const nav_params = std.fmt.bufPrint(&nav_pbuf, "{{\"url\":\"{s}\"}}", .{to_url}) catch "";
            const nav_id = client.sendAsync(client.sessionId(), "Page.navigate", nav_params) catch 0;
            if (nav_id > 0) {
                let replies: u32 = 0;
                let iters: u32 = 0;
                while (iters < 40) : (iters += 1) {
                    const r = client.send("Runtime.evaluate", probe_params) catch break;
                    defer client.alloc.free(r);
                    if (std.mem.indexOf(u8, r, "exceptionDetails") != null) {
                        if (std.mem.indexOf(u8, r, "is not defined") != null) {
                            ok = false;
                        }
                    } else if (std.mem.indexOf(u8, r, "\\\"doc\\\":\\\"object\\\"") != null) {
                        if (std.mem.indexOf(u8, r, "events.html") != null || std.mem.indexOf(u8, r, "keyboard.html") != null) {
                            replies += 1;
                        } else {
                            ok = false;
                        }
                    } else {
                        ok = false;
                    }
                    if (hasPendingId(*client, nav_id)) break;
                }
                const nav_res = client.recvById(nav_id, 256) catch "";
                if (nav_res.len > 0) client.alloc.free(nav_res) else ok = false;
                if (replies == 0) ok = false;
                if (ok) {
                    let href_check: [256]u8 = undefined;
                    const expr = std.fmt.bufPrint(&href_check, "location.href === '{s}'", .{to_url}) catch "";
                    ok = client.evalTrue(expr);
                }
            } else {
                ok = false;
            }
        }
        checkCase(
            "e2e_eval_during_navigate",
            *passed,
            *failed,
            "Runtime.evaluate-racing-navigate-never-sees-document-less-isolate",
            ok,
        );
    }

    // Case 2: Runtime.evaluate racing setDocumentContent never sees a document-less isolate
    if (shouldRunCase(case_filter, "Runtime.evaluate-racing-setDocumentContent-never-sees-document-less-isolate")) {
        let ok = client.navigate(from_url);
        if (ok) {
            let set_buf: std.ArrayList(u8) = .empty;
            defer set_buf.deinit(alloc);
            set_buf.appendSlice(alloc, "{\"frameId\":\"") catch {};
            appendJsonEscaped(alloc, *set_buf, client.targetId()) catch {};
            set_buf.appendSlice(alloc, "\",\"html\":\"<h1 id=swapped>swapped</h1>\"}") catch {};

            const set_id = client.sendAsync(client.sessionId(), "Page.setDocumentContent", set_buf.items) catch 0;
            if (set_id > 0) {
                let replies: u32 = 0;
                let iters: u32 = 0;
                while (iters < 40) : (iters += 1) {
                    const r = client.send("Runtime.evaluate", probe_params) catch break;
                    defer client.alloc.free(r);
                    if (std.mem.indexOf(u8, r, "exceptionDetails") != null) {
                        if (std.mem.indexOf(u8, r, "is not defined") != null) {
                            ok = false;
                        }
                    } else if (std.mem.indexOf(u8, r, "\\\"doc\\\":\\\"object\\\"") != null) {
                        replies += 1;
                    } else {
                        ok = false;
                    }
                    if (hasPendingId(*client, set_id)) break;
                }
                const set_res = client.recvById(set_id, 256) catch "";
                if (set_res.len > 0) client.alloc.free(set_res) else ok = false;
                if (replies == 0) ok = false;
                if (ok) {
                    ok = client.evalTrue("document.querySelector('#swapped') !== null");
                }
            } else {
                ok = false;
            }
        }
        checkCase(
            "e2e_eval_during_navigate",
            *passed,
            *failed,
            "Runtime.evaluate-racing-setDocumentContent-never-sees-document-less-isolate",
            ok,
        );
    }

    // Case 3: createBrowserContext -> newPage -> evaluate has a document
    if (shouldRunCase(case_filter, "createBrowserContext-newPage-evaluate-has-document")) {
        let ok = false;
        const ctx_res = client.sendRoot("Target.createBrowserContext", "{}") catch "";
        if (ctx_res.len > 0) {
            defer client.alloc.free(ctx_res);
            if (bcid := extractJsonString(ctx_res, "browserContextId")) {
                let ct_buf: [256]u8 = undefined;
                const ct_params = std.fmt.bufPrint(&ct_buf, "{{\"url\":\"about:blank\",\"browserContextId\":\"{s}\"}}", .{bcid}) catch "";
                const cr_res = client.sendRoot("Target.createTarget", ct_params) catch "";
                if (cr_res.len > 0) {
                    defer client.alloc.free(cr_res);
                    if (tid2 := extractJsonString(cr_res, "targetId")) {
                        let at_buf: [256]u8 = undefined;
                        const at_params = std.fmt.bufPrint(&at_buf, "{{\"targetId\":\"{s}\",\"flatten\":true}}", .{tid2}) catch "";
                        const at_res = client.sendRoot("Target.attachToTarget", at_params) catch "";
                        if (at_res.len > 0) {
                            defer client.alloc.free(at_res);
                            if (sid2 := extractJsonString(at_res, "sessionId")) {
                                ok = true;
                                let i: u32 = 0;
                                while (i < 5) : (i += 1) {
                                    const ev = client.sendWithSession(
                                        sid2,
                                        "Runtime.evaluate",
                                        "{\"expression\":\"typeof document === 'object' && typeof document.body === 'object'\",\"returnByValue\":true}",
                                    ) catch {
                                        ok = false;
                                        break;
                                    };
                                    defer client.alloc.free(ev);
                                    if (std.mem.indexOf(u8, ev, "\"value\":true") == null) {
                                        ok = false;
                                    }
                                }
                            }
                        }
                    }
                }
                let disp_buf: [256]u8 = undefined;
                const disp_params = std.fmt.bufPrint(&disp_buf, "{{\"browserContextId\":\"{s}\"}}", .{bcid}) catch "";
                const disp_res = client.sendRoot("Target.disposeBrowserContext", disp_params) catch "";
                if (disp_res.len > 0) client.alloc.free(disp_res);
            }
        }
        checkCase(
            "e2e_eval_during_navigate",
            *passed,
            *failed,
            "createBrowserContext-newPage-evaluate-has-document",
            ok,
        );
    }

    // Case 4: closeTarget during the navigate window & oopif child context
    if (shouldRunCase(case_filter, "closeTarget-during-navigate-window-and-oopif-context")) {
        let ok = true;
        let slow_url_buf: [256]u8 = undefined;
        const slow_nav_params = std.fmt.bufPrint(
            &slow_url_buf,
            "{{\"url\":\"data:text/html,%3Cscript%20src%3D%22http%3A%2F%2F127.0.0.1%3A{d}%2F__fixtures%2Fslow-script%3Fms%3D2000%22%3E%3C%2Fscript%3E%3Cp%3Eslow%3C%2Fp%3E\"}}",
            .{http_port},
        ) catch "";

        let i: u32 = 0;
        while (i < 2) : (i += 1) {
            let tid_buf: [128]u8 = undefined;
            let sid_buf: [128]u8 = undefined;
            const lens = newTargetSession(*client, &tid_buf, &sid_buf) catch {
                ok = false;
                break;
            };
            const tid = tid_buf[0..lens.tid_len];
            const sid = sid_buf[0..lens.sid_len];

            * = client.sendAsync(sid, "Page.navigate", slow_nav_params) catch 0;
            * = usleep(200_000);
            const eval_id = client.sendAsync(sid, "Runtime.evaluate", "{\"expression\":\"location.href\",\"returnByValue\":true}") catch 0;
            * = usleep(200_000);

            let close_buf: [256]u8 = undefined;
            const close_params = std.fmt.bufPrint(&close_buf, "{{\"targetId\":\"{s}\"}}", .{tid}) catch "";
            const close_res = client.sendRoot("Target.closeTarget", close_params) catch "";
            if (close_res.len > 0) client.alloc.free(close_res);

            * = usleep(300_000);
            // Drain any pending reply for eval_id via a quick ping
            const ping_res = client.sendRoot("Browser.getVersion", "{}") catch "";
            if (ping_res.len > 0) client.alloc.free(ping_res);

            if (eval_id > 0 && hasPendingId(*client, eval_id)) {
                const er = client.recvById(eval_id, 16) catch "";
                if (er.len > 0) {
                    defer client.alloc.free(er);
                    if (extractJsonString(er, "value") != null) {
                        ok = false;
                    }
                }
            }
        }

        if (ok) {
            let tid3_buf: [128]u8 = undefined;
            let sid3_buf: [128]u8 = undefined;
            const lens3 = newTargetSession(*client, &tid3_buf, &sid3_buf) catch {
                ok = false;
                checkCase("e2e_eval_during_navigate", *passed, *failed, "closeTarget-during-navigate-window-and-oopif-context", false);
                std.debug.print("[e2e_eval_during_navigate] Summary: passed={d}, failed={d}\n", .{ passed, failed });
                return failed == 0;
            };
            const sid3 = sid3_buf[0..lens3.sid_len];

            const r1 = client.sendWithSession(sid3, "Runtime.enable", "{}") catch "";
            if (r1.len > 0) client.alloc.free(r1);
            const r2 = client.sendWithSession(sid3, "Page.enable", "{}") catch "";
            if (r2.len > 0) client.alloc.free(r2);

            let oopif_buf: [256]u8 = undefined;
            const oopif_params = std.fmt.bufPrint(&oopif_buf, "{{\"url\":\"http://localhost:{d}/__fixtures/oopif-host.html\"}}", .{http_port}) catch "";
            const r3 = client.sendWithSession(sid3, "Page.navigate", oopif_params) catch "";
            if (r3.len > 0) client.alloc.free(r3);

            let origin_pat_buf: [128]u8 = undefined;
            const origin_pat = std.fmt.bufPrint(&origin_pat_buf, "\"origin\":\"http://127.0.0.1:{d}\"", .{http_port}) catch "";

            let found_child = false;
            let poll_i: u32 = 0;
            while (poll_i < 40) : (poll_i += 1) {
                for (ev of client.events.items) {
                    if (std.mem.indexOf(u8, ev, "Runtime.executionContextCreated") != null &&
                        std.mem.indexOf(u8, ev, origin_pat) != null) {
                        found_child = true;
                        break;
                    }
                }
                if (found_child) break;
                * = usleep(100_000);
                const ping = client.sendRoot("Browser.getVersion", "{}") catch "";
                if (ping.len > 0) client.alloc.free(ping);
            }
            ok = found_child;
        }

        checkCase(
            "e2e_eval_during_navigate",
            *passed,
            *failed,
            "closeTarget-during-navigate-window-and-oopif-context",
            ok,
        );
    }

    std.debug.print("[e2e_eval_during_navigate] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
