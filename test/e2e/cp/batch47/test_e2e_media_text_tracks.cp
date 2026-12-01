import {
    CdpClient,
    checkCase,
    shouldRunCase,
    openLocalServerSocket,
    pollAccept,
    readFd,
    writeAllFd,
    closeFd,
} from "./batch47_helpers";

const PX_PNG: [67]u8 = [
    0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D, 0x49, 0x48, 0x44, 0x52,
    0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x08, 0x06, 0x00, 0x00, 0x00, 0x1F, 0x15, 0xC4,
    0x89, 0x00, 0x00, 0x00, 0x0A, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9C, 0x63, 0x00, 0x01, 0x00, 0x00,
    0x05, 0x00, 0x01, 0x0D, 0x0A, 0x2D, 0xB4, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4E, 0x44, 0xAE,
    0x42, 0x60, 0x82,
];

struct MediaServerCtx {
    listen_fd: i32,
    stop: bool = false,
}

fn mediaServerThread(ctx: *MediaServerCtx) {
    let req_buf: [4096]u8 = undefined;
    let count: u32 = 0;
    while (!ctx.stop && count < 32) {
        const cfd = pollAccept(ctx.listen_fd, 50);
        if (cfd < 0) continue;
        count += 1;
        const n = readFd(cfd, &req_buf);
        const req = req_buf[0..n];

        if (std.mem.indexOf(u8, req, "/__fixtures/px.png") != null) {
            let hdr_buf: [256]u8 = undefined;
            const hdr = std.fmt.bufPrint(
                &hdr_buf,
                "HTTP/1.1 200 OK\r\nContent-Type: image/png\r\nConnection: close\r\nContent-Length: {d}\r\n\r\n",
                .{PX_PNG.len},
            ) catch "";
            writeAllFd(cfd, hdr);
            writeAllFd(cfd, PX_PNG[0..PX_PNG.len]);
        } else {
            const body =
                "<!doctype html><title>media-texttracks</title><body>" ++
                "<video id=\"v\" poster=\"/__fixtures/px.png\">" ++
                "<track id=\"t\" kind=\"captions\" srclang=\"en\" label=\"English\" default>" ++
                "</video><video id=\"bare\"></video></body>";
            let hdr_buf: [256]u8 = undefined;
            const hdr = std.fmt.bufPrint(
                &hdr_buf,
                "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\nContent-Length: {d}\r\n\r\n",
                .{body.len},
            ) catch "";
            writeAllFd(cfd, hdr);
            writeAllFd(cfd, body);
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

    const http_port: u16 = 20603;
    const sfd = openLocalServerSocket(http_port);
    if (sfd < 0) {
        std.debug.print("[e2e_media_text_tracks] bind/listen error on port {d}\n", .{http_port});
        return false;
    }

    let srv_ctx = MediaServerCtx{ listen_fd: sfd, stop: false };
    const srv_th = std.Thread.spawn(.{}, mediaServerThread, .{&srv_ctx}) catch {
        closeFd(sfd);
        return false;
    };
    defer {
        srv_ctx.stop = true;
        srv_th.join();
        closeFd(sfd);
    }

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_media_text_tracks] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "video.textTracks reflects the <track> children")) {
        const nav_ok = client.gotoLoad("http://127.0.0.1:20603/__fixtures/media-texttracks.html", 30_000);
        const shape_ok = nav_ok && client.evalTrue(
            "(() => {" ++
            "  const v = document.getElementById('v');" ++
            "  const list = v.textTracks;" ++
            "  const t = list[0];" ++
            "  return list.length === 1" ++
            "    && t?.kind === 'captions'" ++
            "    && t?.label === 'English'" ++
            "    && t?.language === 'en'" ++
            "    && t?.mode === 'showing'" ++
            "    && document.getElementById('bare').textTracks.length === 0;" ++
            "})()",
        );
        const written_ok = shape_ok && client.evalTrue(
            "(() => {" ++
            "  const v = document.getElementById('v');" ++
            "  const el = document.getElementById('t');" ++
            "  const track = v.textTracks[0];" ++
            "  track.mode = 'hidden';" ++
            "  return el.track.mode === 'hidden' && el.track === v.textTracks[0];" ++
            "})()",
        );
        checkCase(
            "e2e_media_text_tracks",
            *passed,
            *failed,
            "video.textTracks reflects the <track> children",
            written_ok,
        );
    }

    std.debug.print("[e2e_media_text_tracks] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
