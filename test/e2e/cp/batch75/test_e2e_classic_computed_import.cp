import {
    CdpClient,
    checkCase,
    shouldRunCase,
    appendJsonEscaped,
    openLocalServerSocket,
    pollAccept,
    readFd,
    writeAllFd,
    closeFd,
    readLocalFileAlloc,
} from "./batch75_helpers";
import { CdpFrameScanner } from "cap:cdp";

struct ImportServerCtx {
    listen_fd: i32,
    stop: bool = false,
    shared_hits: u32 = 0,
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

fn importServerThread(ctx: *ImportServerCtx) {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let req_buf: [4096]u8 = undefined;
    let count: u32 = 0;
    while (!ctx.stop && count < 512) {
        const cfd = pollAccept(ctx.listen_fd, 50);
        if (cfd < 0) continue;
        count += 1;
        const n = readFd(cfd, &req_buf);
        const req = req_buf[0..n];

        if (rel := parseFixtureRelPath(req)) {
            if (std.mem.eql(u8, rel, "dynprobe-shared.js")) {
                ctx.shared_hits += 1;
            }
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

    const http_port: u16 = 20717;
    const sfd = openLocalServerSocket(http_port);
    if (sfd < 0) {
        std.debug.print("[e2e_classic_computed_import] bind/listen error on port {d}\n", .{http_port});
        return false;
    }

    let srv_ctx = ImportServerCtx{ listen_fd: sfd, stop: false, shared_hits: 0 };
    const srv_th = std.Thread.spawn(.{}, importServerThread, .{&srv_ctx}) catch {
        closeFd(sfd);
        return false;
    };
    defer {
        srv_ctx.stop = true;
        srv_th.join();
        closeFd(sfd);
    }

    let client = CdpClient.launch(alloc, port, dir) catch {
        std.debug.print("[e2e_classic_computed_import] launch failed\n", .{});
        return false;
    };
    defer {
        client.close();
        client.deinit();
    }

    if (shouldRunCase(case_filter, "computed dynamic import() resolves from module scripts")) {
        const ok = client.navigate("http://127.0.0.1:20717/__fixtures/dynprobe.html") &&
            client.waitForEvalTrue("document.getElementById('results')?.getAttribute('data-done') === '1'", 30000) &&
            client.evalTrue(
                "(() => {" ++
                "  const r = JSON.parse(document.getElementById('results').textContent);" ++
                "  const keys = ['rel_leaf','attr_root_tree','abs_url','abs_frag','shared_singleton','baked_dep','custom_element'];" ++
                "  return keys.every((k) => r[k] && r[k].ok === true);" ++
                "})()",
            );
        checkCase(
            "e2e_classic_computed_import",
            *passed,
            *failed,
            "computed dynamic import() resolves from module scripts",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "computed dynamic import() resolves from classic scripts")) {
        const ok = client.navigate("http://127.0.0.1:20717/__fixtures/dynprobe-classic.html") &&
            client.waitForEvalTrue("document.getElementById('results')?.getAttribute('data-done') === '1'", 30000) &&
            client.evalTrue(
                "(() => {" ++
                "  const r = JSON.parse(document.getElementById('results').textContent);" ++
                "  const keys = ['rel_leaf','attr_root_tree','abs_url','abs_frag_retry','shared_singleton','custom_element'];" ++
                "  return keys.every((k) => r[k] && r[k].ok === true);" ++
                "})()",
            );
        checkCase(
            "e2e_classic_computed_import",
            *passed,
            *failed,
            "computed dynamic import() resolves from classic scripts",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "concurrent imports fetch a shared dependency once")) {
        const nav_ok = client.navigate("http://127.0.0.1:20717/__fixtures/lifecycle.html") &&
            client.waitForEvalTrue("document.readyState === 'complete'", 10000);
        let shared_events: u32 = 0;
        let eval_ok = false;
        if (nav_ok) {
            if (net_res := client.send("Network.enable", "{}") catch null) {
                alloc.free(net_res);
            }
            const expr =
                "Promise.all([" ++
                "  import('http://127.0.0.1:20717/__fixtures/dynprobe-user-a.js')," ++
                "  import('http://127.0.0.1:20717/__fixtures/dynprobe-user-b.js')," ++
                "]).then(([a, b]) => a.value === b.value)";
            let pbuf: std.ArrayList(u8) = .empty;
            defer pbuf.deinit(alloc);
            pbuf.appendSlice(alloc, "{\"expression\":\"") catch {};
            appendJsonEscaped(alloc, *pbuf, expr) catch {};
            pbuf.appendSlice(alloc, "\",\"returnByValue\":true,\"awaitPromise\":true}") catch {};
            const msg_id = client.sendRaw(client.sessionId(), "Runtime.evaluate", pbuf.items) catch 0;
            if (msg_id > 0) {
                let tries: usize = 0;
                while (tries < 512) : (tries += 1) {
                    const frame = client.recvFrame() orelse break;
                    defer alloc.free(frame);
                    if (std.mem.indexOf(u8, frame, "Network.requestWillBeSent") != null &&
                        std.mem.indexOf(u8, frame, "/dynprobe-shared.js") != null)
                    {
                        shared_events += 1;
                    }
                    if (rid_str := CdpFrameScanner.extractTopLevelField(frame, "id", true)) {
                        if (rid := CdpFrameScanner.parseFastI64(rid_str)) {
                            if (rid == msg_id) {
                                eval_ok = std.mem.indexOf(u8, frame, "\"value\":true") != null;
                                break;
                            }
                        }
                    }
                }
            }
        }
        const ok = eval_ok && shared_events == 1;
        checkCase(
            "e2e_classic_computed_import",
            *passed,
            *failed,
            "concurrent imports fetch a shared dependency once",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "an Astro island component runs natively, not in boa")) {
        const ok = client.navigate("http://127.0.0.1:20717/__fixtures/astro-island.html") &&
            client.waitForEvalTrue("document.body && document.body.dataset && document.body.dataset.native !== undefined", 10000) &&
            client.evalTrue("document.body.dataset.native === 'true'");
        checkCase(
            "e2e_classic_computed_import",
            *passed,
            *failed,
            "an Astro island component runs natively, not in boa",
            ok,
        );
    }

    std.debug.print("[e2e_classic_computed_import] summary: {d} passed, {d} failed\n", .{ passed, failed });
    return failed == 0;
}
