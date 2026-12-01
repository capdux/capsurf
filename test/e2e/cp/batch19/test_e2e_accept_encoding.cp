import { gzip } from "cap:pack";
import {
    CdpClient,
    checkCase,
    shouldRunCase,
    openLocalServerSocket,
    pollAccept,
    readFd,
    writeAllFd,
    closeFd,
} from "./batch19_helpers";

struct AeServerCtx {
    listen_fd: i32,
    stop: bool = false,
}

fn findHeaderValue(req: []const u8, name_lower: []const u8): []const u8 {
    let it = std.mem.splitSequence(u8, req, "\r\n");
    while (line := it.next()) {
        if (line.len == 0) break;
        if (colon := std.mem.indexOfScalar(u8, line, ':')) {
            const key = std.mem.trim(u8, line[0..colon], " \t");
            if (std.ascii.eqlIgnoreCase(key, name_lower)) {
                return std.mem.trim(u8, line[colon + 1 ..], " \t");
            }
        }
    }
    return "";
}

fn aeServerThread(ctx: *AeServerCtx) {
    let req_buf: [4096]u8 = undefined;
    let count: u32 = 0;
    while (!ctx.stop && count < 32) {
        const cfd = pollAccept(ctx.listen_fd, 50);
        if (cfd < 0) continue;
        count += 1;
        const n = readFd(cfd, &req_buf);
        const req = req_buf[0..n];
        const ae = findHeaderValue(req, "accept-encoding");

        if (std.mem.indexOf(u8, req, "/__fixtures/echo-headers.json") != null) {
            let body_buf: [512]u8 = undefined;
            const body = std.fmt.bufPrint(&body_buf, "{{\"accept-encoding\":\"{s}\"}}", .{ae}) catch "{}";
            let hdr_buf: [512]u8 = undefined;
            const hdr = std.fmt.bufPrint(
                &hdr_buf,
                "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nAccess-Control-Allow-Origin: *\r\nConnection: close\r\nContent-Length: {d}\r\n\r\n",
                .{body.len},
            ) catch "";
            writeAllFd(cfd, hdr);
            writeAllFd(cfd, body);
        } else {
            let html_buf: [1024]u8 = undefined;
            const html = std.fmt.bufPrint(
                &html_buf,
                "<!doctype html><html><body><div id=\"ae\">{s}</div><div id=\"tail\">gzip-body-complete</div></body></html>",
                .{ae},
            ) catch "";
            const gz = gzip(html, 6);
            let hdr_buf: [512]u8 = undefined;
            const hdr = std.fmt.bufPrint(
                &hdr_buf,
                "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Encoding: gzip\r\nConnection: close\r\nContent-Length: {d}\r\n\r\n",
                .{gz.len},
            ) catch "";
            writeAllFd(cfd, hdr);
            writeAllFd(cfd, gz);
        }
        closeFd(cfd);
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    const http_port: u16 = 20461;
    const sfd = openLocalServerSocket(http_port);
    if (sfd < 0) {
        std.debug.print("[e2e_accept_encoding] bind/listen error on port {d}\n", .{http_port});
        return false;
    }

    let srv_ctx = AeServerCtx{ listen_fd: sfd, stop: false };
    const srv_th = std.Thread.spawn(.{}, aeServerThread, .{&srv_ctx}) catch {
        closeFd(sfd);
        return false;
    };
    defer {
        srv_ctx.stop = true;
        srv_th.join();
        closeFd(sfd);
    }

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_accept_encoding] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const doc_url = "http://127.0.0.1:20461/__fixtures/gzip-only-doc.html";

    if (shouldRunCase(case_filter, "a-gzip-only-document-arrives-whole-and-decoded")) {
        const nav_ok = client.navigate(doc_url);
        const ok = nav_ok && client.evalTrue(
            "(() => {" ++
            "  const ae = document.getElementById('ae')?.textContent || '';" ++
            "  const tail = document.getElementById('tail')?.textContent || '';" ++
            "  return ae.includes('gzip') && ae.includes('br') && tail.endsWith('complete');" ++
            "})()",
        );
        checkCase(
            "e2e_accept_encoding",
            *passed,
            *failed,
            "a-gzip-only-document-arrives-whole-and-decoded",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "page-fetch-offers-gzip-and-br")) {
        const nav_ok = client.navigate(doc_url);
        const ok = nav_ok && client.evalTrue(
            "(async () => {" ++
            "  const r = await fetch('http://127.0.0.1:20461/__fixtures/echo-headers.json');" ++
            "  const h = await r.json();" ++
            "  const ae = h['accept-encoding'] || '';" ++
            "  return ae.includes('gzip') && ae.includes('br');" ++
            "})()",
        );
        checkCase(
            "e2e_accept_encoding",
            *passed,
            *failed,
            "page-fetch-offers-gzip-and-br",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "setextrahttpheaders-cannot-offer-codings-workerd-cannot-decode")) {
        let hdr_ok = false;
        if (hdr_res := client.send("Network.setExtraHTTPHeaders", "{\"headers\":{\"Accept-Encoding\":\"gzip, deflate, br, zstd\"}}") catch null) {
            alloc.free(hdr_res);
            hdr_ok = true;
        }
        const nav_ok = hdr_ok && client.navigate(doc_url);
        const ok = nav_ok && client.evalTrue(
            "document.getElementById('ae')?.textContent === 'gzip, br'",
        );
        checkCase(
            "e2e_accept_encoding",
            *passed,
            *failed,
            "setextrahttpheaders-cannot-offer-codings-workerd-cannot-decode",
            ok,
        );
    }

    std.debug.print("[e2e_accept_encoding] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
