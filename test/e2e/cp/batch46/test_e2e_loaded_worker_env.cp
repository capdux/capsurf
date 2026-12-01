import {
    CdpClient,
    checkCase,
    shouldRunCase,
    openLocalServerSocket,
    pollAccept,
    readFd,
    writeAllFd,
    closeFd,
} from "./batch46_helpers";

struct DynImportServerCtx {
    listen_fd: i32,
    stop: bool = false,
}

fn dynImportServerThread(ctx: *DynImportServerCtx) {
    let req_buf: [4096]u8 = undefined;
    let count: u32 = 0;
    while (!ctx.stop && count < 32) {
        const cfd = pollAccept(ctx.listen_fd, 50);
        if (cfd < 0) continue;
        count += 1;
        const n = readFd(cfd, &req_buf);
        const req = req_buf[0..n];

        if (std.mem.indexOf(u8, req, "/__fixtures/dynimport-chunk.js") != null) {
            const body = "export function compute(a,b){return a+b}\nexport const value=42;\n";
            let hdr_buf: [256]u8 = undefined;
            const hdr = std.fmt.bufPrint(
                &hdr_buf,
                "HTTP/1.1 200 OK\r\nContent-Type: application/javascript; charset=utf-8\r\nConnection: close\r\nContent-Length: {d}\r\n\r\n",
                .{body.len},
            ) catch "";
            writeAllFd(cfd, hdr);
            writeAllFd(cfd, body);
        } else {
            const body = "<!doctype html><title>orig</title><body><div id=out></div><script type=\"module\">import('./dynimport-chunk.js').then(m => {var o = document.getElementById('out');o.setAttribute('data-compute', String(m.compute(20,22)));o.textContent = 'val='+m.value;});</script></body>";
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

    const http_port: u16 = 20599;
    const sfd = openLocalServerSocket(http_port);
    if (sfd < 0) {
        std.debug.print("[e2e_loaded_worker_env] bind/listen error on port {d}\n", .{http_port});
        return false;
    }

    let srv_ctx = DynImportServerCtx{ listen_fd: sfd, stop: false };
    const srv_th = std.Thread.spawn(.{}, dynImportServerThread, .{&srv_ctx}) catch {
        closeFd(sfd);
        return false;
    };
    defer {
        srv_ctx.stop = true;
        srv_th.join();
        closeFd(sfd);
    }

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_loaded_worker_env] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "page-script-cannot-read-the-engine-tail-token-through-cloudflare-workers")) {
        const nav_ok = client.gotoLoad("http://127.0.0.1:20599/__fixtures/dynimport.html", 30000);
        const ok = nav_ok && client.evalTrue(
            "import('cloudflare:' + 'workers').then(" ++
            "  (m) => (m && m.env && m.env.KS_TAIL_TOKEN) || null," ++
            "  () => null," ++
            ").then((leaked) => leaked === null)",
        );
        checkCase(
            "e2e_loaded_worker_env",
            *passed,
            *failed,
            "page-script-cannot-read-the-engine-tail-token-through-cloudflare-workers",
            ok,
        );
    }

    std.debug.print("[e2e_loaded_worker_env] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
