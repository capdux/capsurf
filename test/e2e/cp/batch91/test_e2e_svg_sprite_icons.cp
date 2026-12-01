import {
    CdpClient,
    checkCase,
    shouldRunCase,
    decodePng,
    pixelNear,
    openLocalServerSocket,
    pollAccept,
    readFd,
    writeAllFd,
    closeFd,
    sleepMs,
} from "./batch91_helpers";

struct SpriteServerCtx {
    listen_fd: i32,
    stop: bool = false,
}

const SPRITE_HTML =
    "<!doctype html><title>sprite icons</title>\n" ++
    "<body style=\"margin:0;background:#fff\">\n" ++
    "<div style=\"display:flex;gap:20px;padding:20px\">\n" ++
    "  <svg id=\"ext1\" width=\"100\" height=\"100\"><use href=\"/__fixtures/icon-sprite.svg#dot\"/></svg>\n" ++
    "  <svg id=\"ext2\" width=\"100\" height=\"100\" xmlns:xlink=\"http://www.w3.org/1999/xlink\"><use xlink:href=\"/__fixtures/icon-sprite.svg#sq\"/></svg>\n" ++
    "  <svg id=\"local\" width=\"100\" height=\"100\"><use href=\"#localsym\"/></svg>\n" ++
    "</div>\n" ++
    "<svg style=\"display:none\" aria-hidden=\"true\"><symbol id=\"localsym\" viewBox=\"0 0 10 10\"><rect width=\"10\" height=\"10\" fill=\"#dc2626\"/></symbol></svg>\n" ++
    "</body>";

const SPRITE_SVG =
    "<svg xmlns=\"http://www.w3.org/2000/svg\">\n" ++
    "<symbol id=\"dot\" viewBox=\"0 0 10 10\"><circle cx=\"5\" cy=\"5\" r=\"5\" fill=\"#16a34a\"/></symbol>\n" ++
    "<symbol id=\"sq\" viewBox=\"0 0 10 10\"><rect width=\"10\" height=\"10\" fill=\"#2563eb\"/></symbol>\n" ++
    "</svg>";

fn serveOne(cfd: i32) {
    defer closeFd(cfd);
    let buf: [4096]u8 = undefined;
    const n = readFd(cfd, &buf);
    if (n == 0) return;
    const req = buf[0..n];

    let body: []const u8 = "Not Found";
    let ctype: []const u8 = "text/plain; charset=utf-8";
    let status: []const u8 = "404 Not Found";

    if (std.mem.indexOf(u8, req, "GET /__fixtures/sprite-icons.html") != null) {
        body = SPRITE_HTML;
        ctype = "text/html; charset=utf-8";
        status = "200 OK";
    } else if (std.mem.indexOf(u8, req, "GET /__fixtures/icon-sprite.svg") != null) {
        body = SPRITE_SVG;
        ctype = "image/svg+xml; charset=utf-8";
        status = "200 OK";
    }

    let hdr_buf: [256]u8 = undefined;
    const hdr = std.fmt.bufPrint(
        &hdr_buf,
        "HTTP/1.1 {s}\r\nContent-Type: {s}\r\nContent-Length: {d}\r\nConnection: close\r\n\r\n",
        .{ status, ctype, body.len },
    ) catch return;
    writeAllFd(cfd, hdr);
    writeAllFd(cfd, body);
}

fn serverLoop(ctx: *SpriteServerCtx) {
    while (!ctx.stop) {
        const cfd = pollAccept(ctx.listen_fd, 50);
        if (cfd >= 0) {
            serveOne(cfd);
        }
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
        std.debug.print("[e2e_svg_sprite_icons] bind/listen error on port {d}\n", .{http_port});
        return false;
    }
    defer closeFd(sfd);

    let srv_ctx = SpriteServerCtx{ listen_fd: sfd, stop: false };
    const cfg = std.Thread.SpawnConfig{ stack_size: 4 * 1024 * 1024 };
    const srv_th = std.Thread.spawn(cfg, serverLoop, .{&srv_ctx}) catch {
        std.debug.print("[e2e_svg_sprite_icons] failed to spawn http server thread\n", .{});
        return false;
    };
    defer {
        srv_ctx.stop = true;
        srv_th.join();
    }

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_svg_sprite_icons] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "external-svg-sprite-icons-paint")) {
        let url_buf: [128]u8 = undefined;
        const url = std.fmt.bufPrint(
            &url_buf,
            "http://127.0.0.1:{d}/__fixtures/sprite-icons.html",
            .{http_port},
        ) catch "";

        let ok = url.len > 0 &&
            client.setViewport(800, 400) &&
            client.gotoLoad(url, 30000);

        if (ok) {
            sleepMs(100);
            if (png_bytes := client.captureScreenshotPng(alloc)) {
                defer alloc.free(png_bytes);
                if (png := decodePng(alloc, png_bytes)) {
                    let mut_png = png;
                    defer mut_png.deinit(alloc);
                    const c1 = pixelNear(png, 70, 70, 22, 163, 74, 60);
                    const c2 = pixelNear(png, 190, 70, 37, 99, 235, 60);
                    const c3 = pixelNear(png, 310, 70, 220, 38, 38, 60);
                    ok = c1 && c2 && c3;
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }

        checkCase(
            "e2e_svg_sprite_icons",
            *passed,
            *failed,
            "external-svg-sprite-icons-paint",
            ok,
        );
    }

    std.debug.print("[e2e_svg_sprite_icons] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
