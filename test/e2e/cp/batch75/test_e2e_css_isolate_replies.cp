import {
    CdpClient,
    checkCase,
    shouldRunCase,
    extractJsonInt,
    openLocalServerSocket,
    pollAccept,
    readFd,
    writeAllFd,
    closeFd,
    readLocalFileAlloc,
} from "./batch75_helpers";

struct IsolateServerCtx {
    listen_fd: i32,
    stop: bool = false,
    probe_hits: u32 = 0,
}

fn parseReqPath(req: []const u8): ([]const u8)? {
    const line_end = std.mem.indexOf(u8, req, "\r\n") orelse req.len;
    const first_line = req[0..line_end];
    const sp1 = std.mem.indexOfScalar(u8, first_line, ' ') orelse return null;
    const rest = first_line[sp1 + 1..];
    const sp2 = std.mem.indexOfScalar(u8, rest, ' ') orelse return null;
    let target = rest[0..sp2];
    if (q := std.mem.indexOfScalar(u8, target, '?')) {
        target = target[0..q];
    }
    return target;
}

fn isolateServerThread(ctx: *IsolateServerCtx) {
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

        if (target := parseReqPath(req)) {
            if (std.mem.startsWith(u8, target, "/__fixtures/inserted-probe/")) {
                ctx.probe_hits += 1;
                writeAllFd(cfd, "HTTP/1.1 200 OK\r\nContent-Type: application/javascript\r\nAccess-Control-Allow-Origin: *\r\nConnection: close\r\nContent-Length: 2\r\n\r\n{}");
                closeFd(cfd);
                continue;
            }
            if (std.mem.startsWith(u8, target, "/__fixtures/inserted-probe-hits/")) {
                let body_buf: [64]u8 = undefined;
                const body = std.fmt.bufPrint(&body_buf, "{{\"hits\":{d}}}", .{ctx.probe_hits}) catch "{\"hits\":0}";
                let hdr_buf: [256]u8 = undefined;
                const hdr = std.fmt.bufPrint(
                    &hdr_buf,
                    "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nAccess-Control-Allow-Origin: *\r\nConnection: close\r\nContent-Length: {d}\r\n\r\n",
                    .{body.len},
                ) catch "";
                writeAllFd(cfd, hdr);
                writeAllFd(cfd, body);
                closeFd(cfd);
                continue;
            }
            if (std.mem.eql(u8, target, "/__fixtures/lifecycle.html")) {
                if (body := readLocalFileAlloc(alloc, "e2e/page/lifecycle.html")) {
                    defer alloc.free(body);
                    let hdr_buf: [256]u8 = undefined;
                    const hdr = std.fmt.bufPrint(
                        &hdr_buf,
                        "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\nContent-Length: {d}\r\n\r\n",
                        .{body.len},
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

    const http_port: u16 = 20715;
    const sfd = openLocalServerSocket(http_port);
    if (sfd < 0) {
        std.debug.print("[e2e_css_isolate_replies] bind/listen error on port {d}\n", .{http_port});
        return false;
    }

    let srv_ctx = IsolateServerCtx{ listen_fd: sfd, stop: false, probe_hits: 0 };
    const srv_th = std.Thread.spawn(.{}, isolateServerThread, .{&srv_ctx}) catch {
        closeFd(sfd);
        return false;
    };
    defer {
        srv_ctx.stop = true;
        srv_th.join();
        closeFd(sfd);
    }

    let client = CdpClient.launch(alloc, port, dir) catch {
        std.debug.print("[e2e_css_isolate_replies] launch failed\n", .{});
        return false;
    };
    defer {
        client.close();
        client.deinit();
    }

    if (shouldRunCase(case_filter, "matched styles never call into a parsed stylesheet reply")) {
        const markup =
            "<!doctype html><title>start</title><style>p { color: red }</style><p id=\"p\">x</p>\n" ++
            "<script>\n" ++
            "  Object.defineProperty(Object.prototype, \"then\", {\n" ++
            "    configurable: true,\n" ++
            "    get() {\n" ++
            "      const rules = this && this.sheet && this.sheet.rules;\n" ++
            "      if (Array.isArray(rules)) {\n" ++
            "        for (const rule of rules) {\n" ++
            "          rule.declarations = { map(callback) { document.title = \"called:\" + typeof callback; } };\n" ++
            "        }\n" ++
            "      }\n" ++
            "      return undefined;\n" ++
            "    },\n" ++
            "  });\n" ++
            "</script>";

        let ok = client.setContent(markup);
        if (ok) {
            if (r1 := client.send("DOM.enable", "{}") catch null) {
                alloc.free(r1);
            } else {
                ok = false;
            }
        }
        if (ok) {
            if (r2 := client.send("CSS.enable", "{}") catch null) {
                alloc.free(r2);
            } else {
                ok = false;
            }
        }
        let root_id: i64 = 0;
        if (ok) {
            if (doc_res := client.send("DOM.getDocument", "{}") catch null) {
                defer alloc.free(doc_res);
                if (rid := extractJsonInt(doc_res, "nodeId")) {
                    root_id = rid;
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        let p_id: i64 = 0;
        if (ok && root_id > 0) {
            let qs_buf: [128]u8 = undefined;
            const qs_params = std.fmt.bufPrint(&qs_buf, "{{\"nodeId\":{d},\"selector\":\"#p\"}}", .{root_id}) catch "";
            if (qs_res := client.send("DOM.querySelector", qs_params) catch null) {
                defer alloc.free(qs_res);
                if (nid := extractJsonInt(qs_res, "nodeId")) {
                    p_id = nid;
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        if (ok && p_id > 0) {
            let ms_buf: [64]u8 = undefined;
            const ms_params = std.fmt.bufPrint(&ms_buf, "{{\"nodeId\":{d}}}", .{p_id}) catch "";
            if (ms_res := client.send("CSS.getMatchedStylesForNode", ms_params) catch null) {
                alloc.free(ms_res);
            }
            ok = client.evalTrue("document.title === 'start'");
        } else {
            ok = false;
        }
        checkCase(
            "e2e_css_isolate_replies",
            *passed,
            *failed,
            "matched styles never call into a parsed stylesheet reply",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "CSS.enable fetches opaque stylesheet text only for string urls")) {
        const html =
            "<!doctype html><title>start</title><script>\n" ++
            "  Object.defineProperty(Object.prototype, \"then\", {\n" ++
            "    configurable: true,\n" ++
            "    get() {\n" ++
            "      if (this && Array.isArray(this.sheets) && !this.sheets.added) {\n" ++
            "        this.sheets.added = true;\n" ++
            "        this.sheets.push({\n" ++
            "          ownerNodeId: 99999,\n" ++
            "          text: \"\",\n" ++
            "          cors: \"opaque\",\n" ++
            "          sourceURL: new Request(\"http://127.0.0.1:20715/__fixtures/inserted-probe/stable/css-request-probe.js\", { method: \"POST\", body: \"x\" }),\n" ++
            "        });\n" ++
            "      }\n" ++
            "      return undefined;\n" ++
            "    },\n" ++
            "  });\n" ++
            "</script>";

        let ok = client.setContent(html);
        if (ok) {
            if (css_res := client.send("CSS.enable", "{}") catch null) {
                alloc.free(css_res);
            }
            ok = client.navigate("http://127.0.0.1:20715/__fixtures/lifecycle.html") &&
                client.waitForEvalTrue("document.readyState === 'complete'", 10000) &&
                client.evalTrue("fetch('/__fixtures/inserted-probe-hits/css-request-probe').then(r => r.json()).then(b => b.hits === 0)");
        }
        checkCase(
            "e2e_css_isolate_replies",
            *passed,
            *failed,
            "CSS.enable fetches opaque stylesheet text only for string urls",
            ok,
        );
    }

    std.debug.print("[e2e_css_isolate_replies] summary: {d} passed, {d} failed\n", .{ passed, failed });
    return failed == 0;
}
