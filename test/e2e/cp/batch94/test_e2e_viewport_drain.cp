import {
    CdpClient,
    checkCase,
    shouldRunCase,
    decodePng,
    openLocalServerSocket,
    pollAccept,
    pollReadable,
    readFd,
    writeAllFd,
    closeFd,
    sleepMs,
} from "./batch94_helpers";

const RED_PNG: [69]u8 = [
    0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52,
    0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x08, 0x02, 0x00, 0x00, 0x00, 0x90, 0x77, 0x53,
    0xde, 0x00, 0x00, 0x00, 0x0c, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9c, 0x63, 0xf8, 0xcf, 0xc0, 0x00,
    0x00, 0x03, 0x01, 0x01, 0x00, 0xc9, 0xfe, 0x92, 0xef, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e,
    0x44, 0xae, 0x42, 0x60, 0x82,
];

const FIXTURE_HTML: []const u8 =
    "<!doctype html><html><head><meta charset=\"utf-8\"><style>" ++
    "body { margin: 0; background: #ffffff; height: 2400px; }" ++
    "#top { position: absolute; left: 20px; top: 20px; width: 80px; height: 80px; }" ++
    "#below { position: absolute; left: 20px; top: 2000px; width: 80px; height: 80px; }" ++
    "</style></head><body>" ++
    "<img id=\"top\" src=\"/__fixtures/solid-red.png\">" ++
    "<img id=\"below\" loading=\"lazy\" src=\"/__fixtures/slow-headers-red.png?ms=1500&i=below\">" ++
    "</body></html>";

struct ViewportServerCtx {
    listen_fd: i32,
    stop: bool = false,
}

fn handleConn(cfd: i32) {
    defer closeFd(cfd);
    if (!pollReadable(cfd, 2000)) return;
    let req_buf: [2048]u8 = undefined;
    const n = readFd(cfd, &req_buf);
    if (n == 0) return;
    const req = req_buf[0..n];

    if (std.mem.indexOf(u8, req, "/__fixtures/viewport-drain.html") != null) {
        let hdr_buf: [256]u8 = undefined;
        const hdr = std.fmt.bufPrint(
            &hdr_buf,
            "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: {d}\r\nConnection: close\r\n\r\n",
            .{FIXTURE_HTML.len},
        ) catch return;
        writeAllFd(cfd, hdr);
        writeAllFd(cfd, FIXTURE_HTML);
    } else if (std.mem.indexOf(u8, req, "/__fixtures/slow-headers-red.png") != null) {
        sleepMs(1500);
        let hdr_buf: [256]u8 = undefined;
        const hdr = std.fmt.bufPrint(
            &hdr_buf,
            "HTTP/1.1 200 OK\r\nContent-Type: image/png\r\nContent-Length: {d}\r\nConnection: close\r\n\r\n",
            .{RED_PNG.len},
        ) catch return;
        writeAllFd(cfd, hdr);
        writeAllFd(cfd, &RED_PNG);
    } else if (std.mem.indexOf(u8, req, "/__fixtures/solid-red.png") != null) {
        let hdr_buf: [256]u8 = undefined;
        const hdr = std.fmt.bufPrint(
            &hdr_buf,
            "HTTP/1.1 200 OK\r\nContent-Type: image/png\r\nContent-Length: {d}\r\nConnection: close\r\n\r\n",
            .{RED_PNG.len},
        ) catch return;
        writeAllFd(cfd, hdr);
        writeAllFd(cfd, &RED_PNG);
    } else {
        writeAllFd(cfd, "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
    }
}

fn serverLoop(ctx: *ViewportServerCtx) {
    while (!ctx.stop) {
        const cfd = pollAccept(ctx.listen_fd, 50);
        if (cfd < 0) continue;
        const th = std.Thread.spawn(.{}, handleConn, .{cfd}) catch {
            handleConn(cfd);
            continue;
        };
        th.detach();
    }
}

pub fn runSuite(port: u16, http_port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    const sfd = openLocalServerSocket(http_port);
    if (sfd < 0) {
        std.debug.print("[e2e_viewport_drain] openLocalServerSocket failed on {d}\n", .{http_port});
        return false;
    }
    defer closeFd(sfd);

    let srv_ctx = ViewportServerCtx{ listen_fd: sfd, stop: false };
    const srv_th = std.Thread.spawn(.{}, serverLoop, .{&srv_ctx}) catch {
        std.debug.print("[e2e_viewport_drain] server thread spawn failed\n", .{});
        return false;
    };
    defer {
        srv_ctx.stop = true;
        srv_th.join();
    }

    let url_buf: [128]u8 = undefined;
    const fixture_url = std.fmt.bufPrint(
        &url_buf,
        "http://127.0.0.1:{d}/__fixtures/viewport-drain.html",
        .{http_port},
    ) catch return false;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_viewport_drain] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a-viewport-screenshot-does-not-wait-for-below-fold-images")) {
        let ok = client.setViewport(200, 200) && client.gotoLoad(fixture_url, 30000);
        if (ok) {
            if (shot := client.captureScreenshotPng(alloc)) {
                defer alloc.free(shot);
                const below_at_capture = client.evalTrue("document.getElementById('below').complete === false");
                let pixel_ok = false;
                if (png := decodePng(alloc, shot)) {
                    defer png.deinit(alloc);
                    const cx: usize = @intCast((60 * @as(u64, png.width)) / 200);
                    const cy: usize = @intCast((60 * @as(u64, png.height)) / 200);
                    if (cx < png.width && cy < png.height) {
                        const idx = (cy * @as(usize, png.width) + cx) * 4;
                        if (idx + 2 < png.rgba.len) {
                            const r = png.rgba[idx];
                            const g = png.rgba[idx + 1];
                            const b = png.rgba[idx + 2];
                            pixel_ok = r > 200 && g < 80 && b < 80;
                        }
                    }
                }
                const done = client.waitForEvalTrue("document.getElementById('below').complete === true", 10000);
                ok = below_at_capture && pixel_ok && done;
            } else {
                ok = false;
            }
        }
        checkCase(
            "e2e_viewport_drain",
            *passed,
            *failed,
            "a-viewport-screenshot-does-not-wait-for-below-fold-images",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "printtopdf-keeps-the-document-scoped-drain")) {
        client.newPage() catch {
            checkCase("e2e_viewport_drain", *passed, *failed, "printtopdf-keeps-the-document-scoped-drain", false);
            std.debug.print("[e2e_viewport_drain] Summary: passed={d}, failed={d}\n", .{ passed, failed });
            return failed == 0;
        };
        let ok = client.setViewport(200, 200) && client.gotoLoad(fixture_url, 30000);
        if (ok) {
            const pdf_ok = client.printToPdfNonEmpty();
            const below_done = client.evalTrue("document.getElementById('below').complete === true");
            ok = pdf_ok && below_done;
        }
        checkCase(
            "e2e_viewport_drain",
            *passed,
            *failed,
            "printtopdf-keeps-the-document-scoped-drain",
            ok,
        );
    }

    std.debug.print("[e2e_viewport_drain] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
