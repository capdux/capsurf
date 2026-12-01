import {
    CdpClient,
    checkCase,
    shouldRunCase,
    openLocalServerSocket,
    pollAccept,
    readFd,
    writeAllFd,
    closeFd,
    appendJsonEscaped,
} from "./batch22_helpers";

struct BlankFetchServerCtx {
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

fn blankFetchServerThread(ctx: *BlankFetchServerCtx) {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let req_buf: [4096]u8 = undefined;
    let count: u32 = 0;
    while (!ctx.stop && count < 32) {
        const cfd = pollAccept(ctx.listen_fd, 50);
        if (cfd < 0) continue;
        count += 1;
        const n = readFd(cfd, &req_buf);
        const req = req_buf[0..n];
        const ua = findHeaderValue(req, "user-agent");
        const origin = findHeaderValue(req, "origin");

        let body: std.ArrayList(u8) = .empty;
        defer body.deinit(alloc);
        * = body.appendSlice(alloc, "{\"user-agent\":\"") catch {};
        * = appendJsonEscaped(alloc, *body, ua) catch {};
        * = body.appendSlice(alloc, "\",\"origin\":\"") catch {};
        * = appendJsonEscaped(alloc, *body, origin) catch {};
        * = body.appendSlice(alloc, "\"}") catch {};

        let hdr_buf: [512]u8 = undefined;
        const hdr = std.fmt.bufPrint(
            &hdr_buf,
            "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nAccess-Control-Allow-Origin: *\r\nConnection: close\r\nContent-Length: {d}\r\n\r\n",
            .{body.items.len},
        ) catch "";
        writeAllFd(cfd, hdr);
        writeAllFd(cfd, body.items);
        closeFd(cfd);
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    const http_port: u16 = 20475;
    const sfd = openLocalServerSocket(http_port);
    if (sfd < 0) {
        std.debug.print("[e2e_blank_page_fetch] bind/listen error on port {d}\n", .{http_port});
        return false;
    }

    let srv_ctx = BlankFetchServerCtx{ listen_fd: sfd, stop: false };
    const srv_th = std.Thread.spawn(.{}, blankFetchServerThread, .{&srv_ctx}) catch {
        closeFd(sfd);
        return false;
    };
    defer {
        srv_ctx.stop = true;
        srv_th.join();
        closeFd(sfd);
    }

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_blank_page_fetch] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a-blank-page-can-fetch-and-sends-origin-null")) {
        const ok = client.evalTrue(
            "(async () => {" ++
            "  const body = await fetch('http://127.0.0.1:20475/__fixtures/echo-headers.json').then((r) => r.text());" ++
            "  const headers = JSON.parse(String(body));" ++
            "  return Boolean(headers['user-agent']) && headers.origin === 'null';" ++
            "})()",
        );
        checkCase(
            "e2e_blank_page_fetch",
            *passed,
            *failed,
            "a-blank-page-can-fetch-and-sends-origin-null",
            ok,
        );
    }

    std.debug.print("[e2e_blank_page_fetch] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
