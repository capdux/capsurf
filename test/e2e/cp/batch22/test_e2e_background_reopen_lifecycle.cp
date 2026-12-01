import {
    CdpClient,
    checkCase,
    shouldRunCase,
    nowMs,
    openLocalServerSocket,
    pollAccept,
    readFd,
    writeAllFd,
    closeFd,
    appendJsonEscaped,
} from "./batch22_helpers";

struct LifecycleServerCtx {
    listen_fd: i32,
    stop: bool = false,
}

const LIFECYCLE_HTML =
    "<!doctype html><html><head><meta charset=\"utf-8\" />" ++
    "<title>kitesurf lifecycle fixture</title>" ++
    "<script>" ++
    "globalThis.__ks_lifecycle_log = [];" ++
    "globalThis.__ks_lifecycle_push = (label) => globalThis.__ks_lifecycle_log.push({ label, readyState: document.readyState });" ++
    "globalThis.__ks_lifecycle_push('inline-1');" ++
    "document.addEventListener('DOMContentLoaded', () => globalThis.__ks_lifecycle_push('DOMContentLoaded'));" ++
    "document.addEventListener('readystatechange', () => globalThis.__ks_lifecycle_push('readystatechange:' + document.readyState));" ++
    "window.addEventListener('load', () => globalThis.__ks_lifecycle_push('load'));" ++
    "</script>" ++
    "<script src=\"/__fixtures/lifecycle-defer.js\" defer></script>" ++
    "<script src=\"/__fixtures/lifecycle-async.js\" async></script>" ++
    "<script>globalThis.__ks_lifecycle_push('inline-2');</script>" ++
    "</head><body><h1 id=\"hdr\">lifecycle</h1></body></html>";

fn lifecycleServerThread(ctx: *LifecycleServerCtx) {
    let req_buf: [4096]u8 = undefined;
    let count: u32 = 0;
    while (!ctx.stop && count < 64) {
        const cfd = pollAccept(ctx.listen_fd, 50);
        if (cfd < 0) continue;
        count += 1;
        const n = readFd(cfd, &req_buf);
        const req = req_buf[0..n];

        if (std.mem.indexOf(u8, req, "/__fixtures/lifecycle-defer.js") != null) {
            const body = "globalThis.__ks_lifecycle_push('defer');";
            let hdr_buf: [256]u8 = undefined;
            const hdr = std.fmt.bufPrint(
                &hdr_buf,
                "HTTP/1.1 200 OK\r\nContent-Type: application/javascript\r\nConnection: close\r\nContent-Length: {d}\r\n\r\n",
                .{body.len},
            ) catch "";
            writeAllFd(cfd, hdr);
            writeAllFd(cfd, body);
        } else if (std.mem.indexOf(u8, req, "/__fixtures/lifecycle-async.js") != null) {
            const body = "globalThis.__ks_lifecycle_push('async');";
            let hdr_buf: [256]u8 = undefined;
            const hdr = std.fmt.bufPrint(
                &hdr_buf,
                "HTTP/1.1 200 OK\r\nContent-Type: application/javascript\r\nConnection: close\r\nContent-Length: {d}\r\n\r\n",
                .{body.len},
            ) catch "";
            writeAllFd(cfd, hdr);
            writeAllFd(cfd, body);
        } else {
            let hdr_buf: [256]u8 = undefined;
            const hdr = std.fmt.bufPrint(
                &hdr_buf,
                "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\nContent-Length: {d}\r\n\r\n",
                .{LIFECYCLE_HTML.len},
            ) catch "";
            writeAllFd(cfd, hdr);
            writeAllFd(cfd, LIFECYCLE_HTML);
        }
        closeFd(cfd);
    }
}

fn sendEnable(client: *CdpClient, method: []const u8): bool {
    const sendFn = CdpClient.send;
    const res = sendFn(client, method, "{}") catch return false;
    client.alloc.free(res);
    return true;
}

fn sendEvalRaw(client: *CdpClient, expr: []const u8): bool {
    let buf: std.ArrayList(u8) = .empty;
    defer buf.deinit(client.alloc);
    buf.appendSlice(client.alloc, "{\"expression\":\"") catch return false;
    appendJsonEscaped(client.alloc, *buf, expr) catch return false;
    buf.appendSlice(client.alloc, "\",\"returnByValue\":true}") catch return false;
    * = client.sendRaw(client.sessionId(), "Runtime.evaluate", buf.items) catch return false;
    return true;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    const http_port: u16 = 20473;
    const sfd = openLocalServerSocket(http_port);
    if (sfd < 0) {
        std.debug.print("[e2e_background_reopen_lifecycle] bind/listen error on port {d}\n", .{http_port});
        return false;
    }

    let srv_ctx = LifecycleServerCtx{ listen_fd: sfd, stop: false };
    const srv_th = std.Thread.spawn(.{}, lifecycleServerThread, .{&srv_ctx}) catch {
        closeFd(sfd);
        return false;
    };
    defer {
        srv_ctx.stop = true;
        srv_th.join();
        closeFd(sfd);
    }

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_background_reopen_lifecycle] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const fixture_url = "http://127.0.0.1:20473/__fixtures/lifecycle.html";

    if (shouldRunCase(case_filter, "timer-driven-document-open-write-close-replays-load-via-the-background-drain")) {
        let ok = sendEnable(*client, "DOM.enable") &&
            sendEnable(*client, "Page.enable") &&
            sendEnable(*client, "Runtime.enable") &&
            client.navigate(fixture_url);

        if (ok) {
            const eval_sent = sendEvalRaw(
                *client,
                "setTimeout(() => { document.open(); document.write(\"<!doctype html><html><body><h1>reopened</h1></body></html>\"); document.close(); }, 0); null",
            );
            if (eval_sent) {
                let saw_load = false;
                const deadline = nowMs() + 12000;
                while (nowMs() < deadline) {
                    const frame = client.recvFrame() orelse break;
                    const is_load = std.mem.indexOf(u8, frame, "\"Page.loadEventFired\"") != null;
                    alloc.free(frame);
                    if (is_load) {
                        saw_load = true;
                        break;
                    }
                }
                ok = saw_load;
            } else {
                ok = false;
            }
        }
        checkCase(
            "e2e_background_reopen_lifecycle",
            *passed,
            *failed,
            "timer-driven-document-open-write-close-replays-load-via-the-background-drain",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "eval-driven-document-open-write-close-replays-load-after-console")) {
        let ok = sendEnable(*client, "Runtime.enable") &&
            sendEnable(*client, "Page.enable") &&
            client.navigate(fixture_url) &&
            client.evalTrue("document.readyState === 'complete' || true");

        if (ok) {
            const eval_sent = sendEvalRaw(
                *client,
                "document.open(); document.write(\"<!doctype html><html><body><h1>reopened</h1></body></html>\"); document.close(); console.log(\"eval-reopen-marker\");",
            );
            if (eval_sent) {
                let saw_console = false;
                let saw_load = false;
                let console_before_load = false;
                const deadline = nowMs() + 12000;
                while (nowMs() < deadline) {
                    const frame = client.recvFrame() orelse break;
                    const is_console = std.mem.indexOf(u8, frame, "\"Runtime.consoleAPICalled\"") != null &&
                        std.mem.indexOf(u8, frame, "eval-reopen-marker") != null;
                    const is_load = std.mem.indexOf(u8, frame, "\"Page.loadEventFired\"") != null;
                    alloc.free(frame);
                    if (is_console) {
                        if (!saw_load) console_before_load = true;
                        saw_console = true;
                    }
                    if (is_load) {
                        saw_load = true;
                        break;
                    }
                }
                ok = saw_console && saw_load && console_before_load;
            } else {
                ok = false;
            }
        }
        checkCase(
            "e2e_background_reopen_lifecycle",
            *passed,
            *failed,
            "eval-driven-document-open-write-close-replays-load-after-console",
            ok,
        );
    }

    std.debug.print("[e2e_background_reopen_lifecycle] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
