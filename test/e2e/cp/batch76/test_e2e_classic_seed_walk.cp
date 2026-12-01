import {
    CdpClient,
    checkCase,
    shouldRunCase,
    openLocalServerSocket,
    pollAccept,
    readFd,
    writeAllFd,
    closeFd,
    nowMs,
    sleepMs,
    readLocalFileAlloc,
} from "./batch76_helpers";

struct SeedServerCtx {
    listen_fd: i32,
    stop: bool = false,
}

fn contentTypeFor(path: []const u8): []const u8 {
    if (std.mem.endsWith(u8, path, ".html")) return "text/html; charset=utf-8";
    if (std.mem.endsWith(u8, path, ".js") || std.mem.endsWith(u8, path, ".mjs")) return "application/javascript; charset=utf-8";
    if (std.mem.endsWith(u8, path, ".css")) return "text/css; charset=utf-8";
    return "application/octet-stream";
}

fn parseFixtureRelPath(req: []const u8): ([]const u8)? {
    const line_end = std.mem.indexOf(u8, req, "\r\n") orelse req.len;
    const first_line = req[0..line_end];
    if (!std.mem.startsWith(u8, first_line, "GET ")) return null;
    const rest = first_line["GET ".len..];
    const sp = std.mem.indexOfScalar(u8, rest, ' ') orelse return null;
    let target = rest[0..sp];
    if (q := std.mem.indexOfScalar(u8, target, '?')) {
        target = target[0..q];
    }
    const prefix = "/__fixtures/";
    if (!std.mem.startsWith(u8, target, prefix)) return null;
    const rel = target[prefix.len..];
    if (rel.len == 0 || std.mem.indexOf(u8, rel, "..") != null) return null;
    return rel;
}

fn seedServerThread(ctx: *SeedServerCtx) {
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

        if (rel := parseFixtureRelPath(req)) {
            let path_buf: [512]u8 = undefined;
            const fs_path = std.fmt.bufPrint(&path_buf, "e2e/page/{s}", .{rel}) catch "";
            if (fs_path.len > 0) {
                if (body := readLocalFileAlloc(alloc, fs_path)) {
                    defer alloc.free(body);
                    const ctype = contentTypeFor(rel);
                    let hdr_buf: [512]u8 = undefined;
                    const hdr = std.fmt.bufPrint(
                        &hdr_buf,
                        "HTTP/1.1 200 OK\r\nContent-Type: {s}\r\nAccess-Control-Allow-Origin: *\r\nConnection: close\r\nContent-Length: {d}\r\n\r\n",
                        .{ ctype, body.len },
                    ) catch "";
                    writeAllFd(cfd, hdr);
                    writeAllFd(cfd, body);
                    closeFd(cfd);
                    continue;
                }
            }
        }
        writeAllFd(cfd, "HTTP/1.1 404 Not Found\r\nConnection: close\r\nContent-Length: 9\r\n\r\nnot found");
        closeFd(cfd);
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    const http_port: u16 = 20718;
    const sfd = openLocalServerSocket(http_port);
    if (sfd < 0) {
        std.debug.print("[e2e_classic_seed_walk] bind/listen error on port {d}\n", .{http_port});
        return false;
    }

    let srv_ctx = SeedServerCtx{ listen_fd: sfd, stop: false };
    const srv_th = std.Thread.spawn(.{}, seedServerThread, .{&srv_ctx}) catch {
        closeFd(sfd);
        return false;
    };
    defer {
        srv_ctx.stop = true;
        srv_th.join();
        closeFd(sfd);
    }

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_classic_seed_walk] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();

    if (shouldRunCase(case_filter, "classic_seed_walk")) {
        let ok = false;
        if (client.navigate("http://127.0.0.1:20718/__fixtures/classic-seed.html")) {
            const deadline = nowMs() + 20000;
            let done = false;
            while (nowMs() < deadline) {
                if (client.evalTrue("document.getElementById('out')?.getAttribute('data-done') === '1'")) {
                    done = true;
                    break;
                }
                sleepMs(50);
            }
            if (done) {
                ok = client.evalTrue("(document.getElementById('out')?.textContent ?? '') === 'chunk+dep'");
            }
        }
        checkCase("e2e_classic_seed_walk", *passed, *failed, "classic_seed_walk", ok);
    }

    client.close();
    std.debug.print("[e2e_classic_seed_walk] SUMMARY: passed={d} failed={d}\n", .{ passed, failed });
    return failed == 0;
}

pub fn main() {
    if (!runSuite(19718, "/tmp/e2e-cp-19718", "")) {
        std.process.exit(1);
    }
}
