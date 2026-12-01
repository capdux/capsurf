import {
    CdpClient,
    checkCase,
    closeFd,
    extractJsonInt,
    openLocalServerSocket,
    pollAccept,
    readFd,
    shouldRunCase,
    writeAllFd,
} from "./batch92_helpers";

const ROWS: usize = 6000;
const MAX_ENGINE_WASM_GROWTH_BYTES: i64 = 8 * 1024 * 1024;

struct BigDocServerCtx {
    listen_fd: i32,
    stop: bool,
    alloc: std.mem.Allocator,
}

fn parseQueryInt(req: []const u8, key: []const u8, fallback: usize): usize {
    const pos = std.mem.indexOf(u8, req, key) orelse return fallback;
    let i = pos + key.len;
    let end = i;
    while (end < req.len && req[end] >= '0' && req[end] <= '9') : (end += 1) {}
    if (end == i) return fallback;
    return std.fmt.parseInt(usize, req[i..end], 10) catch fallback;
}

fn serveOne(alloc: std.mem.Allocator, cfd: i32) {
    defer closeFd(cfd);
    let buf: [4096]u8 = undefined;
    const n = readFd(cfd, &buf);
    if (n == 0) return;
    const req = buf[0..n];

    if (std.mem.indexOf(u8, req, "GET /__fixtures/big-doc.html") == null) {
        const nf = "HTTP/1.1 404 Not Found\r\nContent-Length: 9\r\nConnection: close\r\n\r\nNot Found";
        writeAllFd(cfd, nf);
        return;
    }

    const row_count = parseQueryInt(req, "rows=", ROWS);
    const seed = parseQueryInt(req, "seed=", 0);

    let body: std.ArrayList(u8) = .empty;
    defer body.deinit(alloc);

    let head_buf: [512]u8 = undefined;
    const head = std.fmt.bufPrint(
        &head_buf,
        "<!doctype html>\n<html>\n<head>\n<meta charset=\"utf-8\">\n<title>big-doc {d}</title>\n" ++
        "<style>p {{ margin: 0; font-size: 12px; }} .a {{ color: #036; }} .b {{ color: #630; }}</style>\n" ++
        "</head>\n<body>\n<h1>big-doc {d}</h1>\n",
        .{ seed, seed },
    ) catch return;
    body.appendSlice(alloc, head) catch return;

    let row_buf: [256]u8 = undefined;
    let r: usize = 0;
    while (r < row_count) : (r += 1) {
        const line = std.fmt.bufPrint(
            &row_buf,
            "<p class=\"r{d}\" data-seed=\"{d}\" data-i=\"{d}\"><span class=\"a\">row {d}</span> <em>of seed {d}</em> <span class=\"b\">lorem ipsum dolor sit amet consectetur</span></p>\n",
            .{ r, seed, r, r, seed },
        ) catch return;
        body.appendSlice(alloc, line) catch return;
    }
    body.appendSlice(alloc, "</body>\n</html>") catch return;

    let hdr_buf: [256]u8 = undefined;
    const hdr = std.fmt.bufPrint(
        &hdr_buf,
        "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: {d}\r\nConnection: close\r\n\r\n",
        .{body.items.len},
    ) catch return;
    writeAllFd(cfd, hdr);
    writeAllFd(cfd, body.items);
}

fn serverLoop(ctx: *BigDocServerCtx) {
    while (!ctx.stop) {
        const cfd = pollAccept(ctx.listen_fd, 50);
        if (cfd >= 0) {
            serveOne(ctx.alloc, cfd);
        }
    }
}

fn getWasmBytes(client: *CdpClient): i64? {
    const res = client.send("Kitesurf.getMemoryStats", "{}") catch return null;
    defer client.alloc.free(res);
    return extractJsonInt(res, "wasmBytes");
}

pub fn runSuite(port: u16, http_port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    const sfd = openLocalServerSocket(http_port);
    if (sfd < 0) {
        std.debug.print("[e2e_target_dom_reclaim] bind/listen error on port {d}\n", .{http_port});
        return false;
    }
    defer closeFd(sfd);

    let srv_ctx = BigDocServerCtx{ listen_fd: sfd, stop: false, alloc: alloc };
    const cfg = std.Thread.SpawnConfig{ stack_size: 4 * 1024 * 1024 };
    const srv_th = std.Thread.spawn(cfg, serverLoop, .{&srv_ctx}) catch {
        std.debug.print("[e2e_target_dom_reclaim] failed to spawn http server thread\n", .{});
        return false;
    };
    defer {
        srv_ctx.stop = true;
        srv_th.join();
    }

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_target_dom_reclaim] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "repeated-navigates-of-a-large-document-keep-engine-wasm-bounded")) {
        let url_buf: [256]u8 = undefined;
        let title_expr_buf: [128]u8 = undefined;

        const url0 = std.fmt.bufPrint(
            &url_buf,
            "http://127.0.0.1:{d}/__fixtures/big-doc.html?rows={d}&seed=0",
            .{ http_port, ROWS },
        ) catch "";
        let ok = client.gotoLoad(url0, 120000) && client.evalTrue("document.title === 'big-doc 0'");
        const before = if (ok) getWasmBytes(*client) else null;
        if (before == null) ok = false;

        if (ok) {
            let i: usize = 1;
            while (i <= 5) : (i += 1) {
                const u = std.fmt.bufPrint(
                    &url_buf,
                    "http://127.0.0.1:{d}/__fixtures/big-doc.html?rows={d}&seed={d}",
                    .{ http_port, ROWS, i },
                ) catch {
                    ok = false;
                    break;
                };
                const tex = std.fmt.bufPrint(
                    &title_expr_buf,
                    "document.title === 'big-doc {d}'",
                    .{i},
                ) catch {
                    ok = false;
                    break;
                };
                if (!client.gotoLoad(u, 120000) || !client.evalTrue(tex)) {
                    ok = false;
                    break;
                }
            }
        }

        if (ok) {
            if (after := getWasmBytes(*client)) {
                const grew = after - before.?;
                ok = grew < MAX_ENGINE_WASM_GROWTH_BYTES;
            } else {
                ok = false;
            }
        }

        checkCase(
            "e2e_target_dom_reclaim",
            *passed,
            *failed,
            "repeated-navigates-of-a-large-document-keep-engine-wasm-bounded",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "concurrent-targets-don-t-each-pin-a-resident-parse")) {
        let url_buf: [256]u8 = undefined;
        let title_expr_buf: [128]u8 = undefined;

        const url0 = std.fmt.bufPrint(
            &url_buf,
            "http://127.0.0.1:{d}/__fixtures/big-doc.html?rows={d}&seed=100",
            .{ http_port, ROWS },
        ) catch "";
        let ok = client.gotoLoad(url0, 120000);
        const before = if (ok) getWasmBytes(*client) else null;
        if (before == null) ok = false;

        if (ok) {
            let i: usize = 1;
            while (i <= 3) : (i += 1) {
                client.newPage() catch {
                    ok = false;
                    break;
                };
                const u = std.fmt.bufPrint(
                    &url_buf,
                    "http://127.0.0.1:{d}/__fixtures/big-doc.html?rows={d}&seed={d}",
                    .{ http_port, ROWS, 100 + i },
                ) catch {
                    ok = false;
                    break;
                };
                const tex = std.fmt.bufPrint(
                    &title_expr_buf,
                    "document.title === 'big-doc {d}'",
                    .{100 + i},
                ) catch {
                    ok = false;
                    break;
                };
                if (!client.gotoLoad(u, 120000) || !client.evalTrue(tex)) {
                    ok = false;
                    break;
                }
            }
        }

        if (ok) {
            if (after := getWasmBytes(*client)) {
                const grew = after - before.?;
                ok = grew < MAX_ENGINE_WASM_GROWTH_BYTES;
            } else {
                ok = false;
            }
        }

        checkCase(
            "e2e_target_dom_reclaim",
            *passed,
            *failed,
            "concurrent-targets-don-t-each-pin-a-resident-parse",
            ok,
        );
    }

    std.debug.print("[e2e_target_dom_reclaim] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
