import {
    CdpClient,
    checkCase,
    shouldRunCase,
    samplePngPixelScaled,
    openLocalServerSocket,
    pollAccept,
    readFd,
    writeAllFd,
    closeFd,
    sleepMs,
} from "./batch22_helpers";

struct BgImgServerCtx {
    listen_fd: i32,
    stop: bool = false,
}

const RED_PNG_1X1: [69]u8 = [
    0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a,
    0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52,
    0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01,
    0x08, 0x02, 0x00, 0x00, 0x00, 0x90, 0x77, 0x53,
    0xde, 0x00, 0x00, 0x00, 0x0c, 0x49, 0x44, 0x41,
    0x54, 0x78, 0x9c, 0x63, 0xf8, 0xcf, 0xc0, 0x00,
    0x00, 0x03, 0x01, 0x01, 0x00, 0xc9, 0xfe, 0x92,
    0xef, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e,
    0x44, 0xae, 0x42, 0x60, 0x82,
];

const BG_HTML =
    "<!doctype html><html><head><meta charset=\"utf-8\"><style>" ++
    "body { margin: 0; background: #ffffff; }" ++
    "#hero { position: absolute; left: 20px; top: 20px; width: 80px; height: 80px; " ++
    "background-image: url(/__fixtures/slow-red.png?ms=2000); background-size: cover; }" ++
    "</style></head><body><div id=\"hero\"></div></body></html>";

fn bgImgServerThread(ctx: *BgImgServerCtx) {
    let req_buf: [4096]u8 = undefined;
    let count: u32 = 0;
    while (!ctx.stop && count < 32) {
        const cfd = pollAccept(ctx.listen_fd, 50);
        if (cfd < 0) continue;
        count += 1;
        const n = readFd(cfd, &req_buf);
        const req = req_buf[0..n];

        if (std.mem.indexOf(u8, req, "/__fixtures/slow-red.png") != null) {
            sleepMs(2000);
            let hdr_buf: [256]u8 = undefined;
            const hdr = std.fmt.bufPrint(
                &hdr_buf,
                "HTTP/1.1 200 OK\r\nContent-Type: image/png\r\nConnection: close\r\nContent-Length: {d}\r\n\r\n",
                .{RED_PNG_1X1.len},
            ) catch "";
            writeAllFd(cfd, hdr);
            writeAllFd(cfd, &RED_PNG_1X1);
        } else {
            let hdr_buf: [256]u8 = undefined;
            const hdr = std.fmt.bufPrint(
                &hdr_buf,
                "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\nContent-Length: {d}\r\n\r\n",
                .{BG_HTML.len},
            ) catch "";
            writeAllFd(cfd, hdr);
            writeAllFd(cfd, BG_HTML);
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

    const http_port: u16 = 20474;
    const sfd = openLocalServerSocket(http_port);
    if (sfd < 0) {
        std.debug.print("[e2e_bg_image_capture] bind/listen error on port {d}\n", .{http_port});
        return false;
    }

    let srv_ctx = BgImgServerCtx{ listen_fd: sfd, stop: false };
    const srv_th = std.Thread.spawn(.{}, bgImgServerThread, .{&srv_ctx}) catch {
        closeFd(sfd);
        return false;
    };
    defer {
        srv_ctx.stop = true;
        srv_th.join();
        closeFd(sfd);
    }

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_bg_image_capture] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a-screenshot-from-dcl-waits-for-a-style-driven-background-image")) {
        let ok = false;
        if (client.setViewport(200, 200) && client.navigate("http://127.0.0.1:20474/__fixtures/bg-image-capture.html")) {
            if (png := client.captureScreenshotPng(alloc)) {
                defer alloc.free(png);
                if (px := samplePngPixelScaled(alloc, png, 200, 200, 60, 60)) {
                    ok = (px.r > 200 && px.g < 80 && px.b < 80);
                }
            }
        }
        checkCase(
            "e2e_bg_image_capture",
            *passed,
            *failed,
            "a-screenshot-from-dcl-waits-for-a-style-driven-background-image",
            ok,
        );
    }

    std.debug.print("[e2e_bg_image_capture] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
