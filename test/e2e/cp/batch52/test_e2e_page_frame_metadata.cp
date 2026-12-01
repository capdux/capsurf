import {
    CdpClient,
    checkCase,
    shouldRunCase,
    openLocalServerSocket,
    pollAccept,
    readFd,
    writeAllFd,
    closeFd,
    sleepMs,
    appendJsonEscaped,
} from "./batch52_helpers";

struct FrameHttpServerCtx {
    listen_fd: i32,
    stop: bool = false,
}

fn sendHttpHtml(cfd: i32, body: []const u8) {
    let hdr_buf: [512]u8 = undefined;
    const hdr = std.fmt.bufPrint(
        &hdr_buf,
        "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: {d}\r\nConnection: close\r\n\r\n",
        .{body.len},
    ) catch return;
    writeAllFd(cfd, hdr);
    writeAllFd(cfd, body);
}

fn frameHttpServerWorker(ctx: *FrameHttpServerCtx) {
    let req_buf: [4096]u8 = undefined;
    const iframe_host_html =
        "<!doctype html>\n" ++
        "<html><head><meta charset=\"utf-8\" /><title>kitesurf iframe host fixture</title></head>\n" ++
        "<body>\n" ++
        "<h1>iframe-host</h1>\n" ++
        "<iframe src=\"/__fixtures/iframe-child.html\" name=\"child-a\"></iframe>\n" ++
        "<iframe src=\"about:blank\" name=\"child-b\"></iframe>\n" ++
        "</body>\n" ++
        "</html>";

    const iframe_child_html =
        "<!doctype html>\n" ++
        "<html><head><meta charset=\"utf-8\" /><title>kitesurf iframe child fixture</title></head>\n" ++
        "<body>\n" ++
        "<h1 id=\"hdr\">Child heading</h1>\n" ++
        "<p class=\"msg\">child body text</p>\n" ++
        "<ul>\n" ++
        "<li>one</li>\n" ++
        "<li>two</li>\n" ++
        "</ul>\n" ++
        "</body>\n" ++
        "</html>";

    const oopif_host_html =
        "<!doctype html>\n" ++
        "<html><head><meta charset=\"utf-8\" /><title>oopif-host-quads</title></head>\n" ++
        "<body style=\"margin:0;background:#ffffff\">\n" ++
        "<iframe id=\"child\" src=\"http://127.0.0.1:20622/__fixtures/oopif-child-quads.html\" width=\"400\" height=\"300\" style=\"border:0;display:inline-block;margin:20px 0 0 20px\"></iframe>\n" ++
        "</body></html>";

    const oopif_child_html =
        "<!doctype html>\n" ++
        "<html><head><meta charset=\"utf-8\" /><title>oopif-child-quads</title></head>\n" ++
        "<script>globalThis.__fixtureInitialViewport = [innerWidth, innerHeight];</script>\n" ++
        "<body style=\"margin:0;padding:0\">\n" ++
        "<div style=\"width:100vw;height:100vh;position:relative\">\n" ++
        "  <div style=\"position:absolute;left:0;top:0;width:50%;height:50%;background:#ff0000\"></div>\n" ++
        "  <div style=\"position:absolute;left:50%;top:0;width:50%;height:50%;background:#00ff00\"></div>\n" ++
        "  <div style=\"position:absolute;left:0;top:50%;width:50%;height:50%;background:#0000ff\"></div>\n" ++
        "  <div style=\"position:absolute;left:50%;top:50%;width:50%;height:50%;background:#ffff00\"></div>\n" ++
        "</div>\n" ++
        "</body></html>";

    while (!ctx.stop) {
        const cfd = pollAccept(ctx.listen_fd, 50);
        if (cfd < 0) continue;
        const n = readFd(cfd, &req_buf);
        const req = req_buf[0..n];
        if (std.mem.indexOf(u8, req, "GET /__fixtures/iframe-host.html") != null) {
            sendHttpHtml(cfd, iframe_host_html);
        } else if (std.mem.indexOf(u8, req, "GET /__fixtures/iframe-child.html") != null) {
            sendHttpHtml(cfd, iframe_child_html);
        } else if (std.mem.indexOf(u8, req, "GET /__fixtures/oopif-host-quads.html") != null) {
            sendHttpHtml(cfd, oopif_host_html);
        } else if (std.mem.indexOf(u8, req, "GET /__fixtures/oopif-child-quads.html") != null) {
            sendHttpHtml(cfd, oopif_child_html);
        } else {
            const not_found = "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
            writeAllFd(cfd, not_found);
        }
        closeFd(cfd);
    }
}

fn evalCheckJsonPair(client: *CdpClient, json_a: []const u8, json_b: []const u8, js_fn: []const u8): bool {
    let expr: std.ArrayList(u8) = .empty;
    defer expr.deinit(client.alloc);
    expr.appendSlice(client.alloc, "(") catch return false;
    expr.appendSlice(client.alloc, js_fn) catch return false;
    expr.appendSlice(client.alloc, ")(JSON.parse(\"") catch return false;
    appendJsonEscaped(client.alloc, *expr, json_a) catch return false;
    expr.appendSlice(client.alloc, "\"), JSON.parse(\"") catch return false;
    appendJsonEscaped(client.alloc, *expr, json_b) catch return false;
    expr.appendSlice(client.alloc, "\"))") catch return false;
    return client.evalTrue(expr.items);
}

fn evalCheckJsonSingle(client: *CdpClient, json_a: []const u8, js_fn: []const u8): bool {
    let expr: std.ArrayList(u8) = .empty;
    defer expr.deinit(client.alloc);
    expr.appendSlice(client.alloc, "(") catch return false;
    expr.appendSlice(client.alloc, js_fn) catch return false;
    expr.appendSlice(client.alloc, ")(JSON.parse(\"") catch return false;
    appendJsonEscaped(client.alloc, *expr, json_a) catch return false;
    expr.appendSlice(client.alloc, "\"))") catch return false;
    return client.evalTrue(expr.items);
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = 20622;
    const sfd = openLocalServerSocket(http_port);
    if (sfd < 0) {
        std.debug.print("[e2e_page_frame_metadata] bind/listen error on port {d}\n", .{http_port});
        return false;
    }
    let srv_ctx = FrameHttpServerCtx{ listen_fd: sfd, stop: false };
    const srv_th = std.Thread.spawn(.{}, frameHttpServerWorker, .{&srv_ctx}) catch |e| {
        std.debug.print("[e2e_page_frame_metadata] server thread spawn error: {any}\n", .{e});
        closeFd(sfd);
        return false;
    };
    defer {
        srv_ctx.stop = true;
        srv_th.join();
        closeFd(sfd);
    }

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_page_frame_metadata] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "Page.getFrameTree reports Chrome's frame metadata")) {
        let ok = false;
        const init_res = client.send("Page.getFrameTree", "") catch "";
        defer if (init_res.len > 0) alloc.free(init_res);

        const init_ok = init_res.len > 0 && evalCheckJsonSingle(
            *client,
            init_res,
            "(r) => {" ++
            "  const de = (a, b) => {" ++
            "    if (a === b) return true;" ++
            "    if (!a || !b || typeof a !== 'object' || typeof b !== 'object') return false;" ++
            "    if (Array.isArray(a) !== Array.isArray(b)) return false;" ++
            "    const ka = Object.keys(a), kb = Object.keys(b);" ++
            "    if (ka.length !== kb.length) return false;" ++
            "    return ka.every((k) => Object.prototype.hasOwnProperty.call(b, k) && de(a[k], b[k]));" ++
            "  };" ++
            "  const f = r && r.result && r.result.frameTree && r.result.frameTree.frame;" ++
            "  if (!f) return false;" ++
            "  const { id, loaderId, ...rest } = f;" ++
            "  return de(rest, {" ++
            "    url: 'about:blank'," ++
            "    domainAndRegistry: ''," ++
            "    securityOrigin: '://'," ++
            "    securityOriginDetails: { isLocalhost: false }," ++
            "    mimeType: 'text/html'," ++
            "    adFrameStatus: { adFrameType: 'none' }," ++
            "    secureContextType: 'InsecureScheme'," ++
            "    crossOriginIsolatedContextType: 'NotIsolated'," ++
            "    gatedAPIFeatures: []" ++
            "  });" ++
            "}",
        );

        if (init_ok && client.navigate("http://127.0.0.1:20622/__fixtures/iframe-host.html#top")) {
            let ready = false;
            let tries: usize = 0;
            while (tries < 200) : (tries += 1) {
                if (client.evalTrue("document.readyState === 'complete' && !!document.body")) {
                    ready = true;
                    break;
                }
                sleepMs(50);
            }
            if (ready) {
                const append_res = client.evaluate(
                    "(() => { const frame = document.createElement('iframe'); frame.id = 'by-id'; document.body.append(frame); return true; })()",
                ) catch "";
                if (append_res.len > 0) alloc.free(append_res);

                let poll_tries: usize = 0;
                while (poll_tries < 150) : (poll_tries += 1) {
                    const tree_res = client.send("Page.getFrameTree", "") catch "";
                    if (tree_res.len > 0) {
                        const has3 = evalCheckJsonSingle(
                            *client,
                            tree_res,
                            "(r) => !!(r && r.result && r.result.frameTree && r.result.frameTree.childFrames && r.result.frameTree.childFrames.length === 3)",
                        );
                        if (has3) {
                            ok = evalCheckJsonSingle(
                                *client,
                                tree_res,
                                "(r) => {" ++
                                "  const de = (a, b) => {" ++
                                "    if (a === b) return true;" ++
                                "    if (!a || !b || typeof a !== 'object' || typeof b !== 'object') return false;" ++
                                "    if (Array.isArray(a) !== Array.isArray(b)) return false;" ++
                                "    const ka = Object.keys(a), kb = Object.keys(b);" ++
                                "    if (ka.length !== kb.length) return false;" ++
                                "    return ka.every((k) => Object.prototype.hasOwnProperty.call(b, k) && de(a[k], b[k]));" ++
                                "  };" ++
                                "  const ft = r.result.frameTree;" ++
                                "  const withoutIds = (f) => { const { id, loaderId, ...rest } = f; return rest; };" ++
                                "  const origin = 'http://127.0.0.1:20622';" ++
                                "  const mainOk = de(withoutIds(ft.frame), {" ++
                                "    url: origin + '/__fixtures/iframe-host.html'," ++
                                "    urlFragment: '#top'," ++
                                "    domainAndRegistry: ''," ++
                                "    securityOrigin: origin," ++
                                "    securityOriginDetails: { isLocalhost: true }," ++
                                "    mimeType: 'text/html'," ++
                                "    adFrameStatus: { adFrameType: 'none' }," ++
                                "    secureContextType: 'SecureLocalhost'," ++
                                "    crossOriginIsolatedContextType: 'NotIsolated'," ++
                                "    gatedAPIFeatures: []" ++
                                "  });" ++
                                "  const childBase = {" ++
                                "    parentId: ft.frame.id," ++
                                "    mimeType: 'text/html'," ++
                                "    adFrameStatus: { adFrameType: 'none', explanations: [] }," ++
                                "    secureContextType: 'SecureLocalhost'," ++
                                "    crossOriginIsolatedContextType: 'NotIsolated'," ++
                                "    gatedAPIFeatures: []" ++
                                "  };" ++
                                "  const blankChild = Object.assign({}, childBase, {" ++
                                "    url: 'about:blank'," ++
                                "    domainAndRegistry: ''," ++
                                "    securityOrigin: '://'," ++
                                "    securityOriginDetails: { isLocalhost: false }" ++
                                "  });" ++
                                "  const expectedChildren = [" ++
                                "    Object.assign({}, childBase, {" ++
                                "      name: 'child-a'," ++
                                "      url: origin + '/__fixtures/iframe-child.html'," ++
                                "      domainAndRegistry: ''," ++
                                "      securityOrigin: origin," ++
                                "      securityOriginDetails: { isLocalhost: true }" ++
                                "    })," ++
                                "    Object.assign({}, blankChild, { name: 'child-b' })," ++
                                "    Object.assign({}, blankChild, { name: 'by-id' })" ++
                                "  ];" ++
                                "  const actualChildren = ft.childFrames.map((c) => withoutIds(c.frame));" ++
                                "  return mainOk && de(actualChildren, expectedChildren);" ++
                                "}",
                            );
                            alloc.free(tree_res);
                            break;
                        }
                        alloc.free(tree_res);
                    }
                    sleepMs(50);
                }
            }
        }
        checkCase("e2e_page_frame_metadata", *passed, *failed, "Page.getFrameTree reports Chrome's frame metadata", ok);
    }

    if (shouldRunCase(case_filter, "a child frame's own session reports the same Page.Frame")) {
        let ok = false;
        if (client.navigate("http://localhost:20622/__fixtures/oopif-host-quads.html")) {
            let iframe_tid_buf: [128]u8 = undefined;
            let iframe_tid_len: usize = 0;

            let tries: usize = 0;
            while (tries < 200) : (tries += 1) {
                const targets_res = client.sendRoot("Target.getTargets", "") catch "";
                if (targets_res.len > 0) {
                    const eval_res = evalCheckJsonSingle(
                        *client,
                        targets_res,
                        "(r) => {" ++
                        "  const list = (r && r.result && r.result.targetInfos) || [];" ++
                        "  const t = list.find((info) => info.type === 'iframe' && info.url && info.url.startsWith('http://127.0.0.1:20622'));" ++
                        "  globalThis.__foundIframeTid = t ? t.targetId : '';" ++
                        "  return !!t;" ++
                        "}",
                    );
                    alloc.free(targets_res);
                    if (eval_res) {
                        const tid_json = client.evaluate("globalThis.__foundIframeTid") catch "";
                        defer if (tid_json.len > 0) alloc.free(tid_json);
                        if (tid := extractTidValue(tid_json)) {
                            const n = @min(tid.len, iframe_tid_buf.len);
                            @memcpy(iframe_tid_buf[0..n], tid[0..n]);
                            iframe_tid_len = n;
                            break;
                        }
                    }
                }
                sleepMs(50);
            }

            if (iframe_tid_len > 0) {
                let attach_buf: [256]u8 = undefined;
                const attach_params = std.fmt.bufPrint(
                    &attach_buf,
                    "{{\"targetId\":\"{s}\",\"flatten\":true}}",
                    .{iframe_tid_buf[0..iframe_tid_len]},
                ) catch "";
                const attach_res = client.sendRoot("Target.attachToTarget", attach_params) catch "";
                defer if (attach_res.len > 0) alloc.free(attach_res);

                if (sid := extractTidValueKey(attach_res, "sessionId")) {
                    const own_res = client.sendWithSession(sid, "Page.getFrameTree", "") catch "";
                    defer if (own_res.len > 0) alloc.free(own_res);
                    const parent_res = client.send("Page.getFrameTree", "") catch "";
                    defer if (parent_res.len > 0) alloc.free(parent_res);

                    if (own_res.len > 0 && parent_res.len > 0) {
                        ok = evalCheckJsonPair(
                            *client,
                            own_res,
                            parent_res,
                            "(ownR, parR) => {" ++
                            "  const de = (a, b) => {" ++
                            "    if (a === b) return true;" ++
                            "    if (!a || !b || typeof a !== 'object' || typeof b !== 'object') return false;" ++
                            "    if (Array.isArray(a) !== Array.isArray(b)) return false;" ++
                            "    const ka = Object.keys(a), kb = Object.keys(b);" ++
                            "    if (ka.length !== kb.length) return false;" ++
                            "    return ka.every((k) => Object.prototype.hasOwnProperty.call(b, k) && de(a[k], b[k]));" ++
                            "  };" ++
                            "  const own = ownR && ownR.result && ownR.result.frameTree;" ++
                            "  const ft = parR && parR.result && parR.result.frameTree;" ++
                            "  if (!own || !ft || !ft.childFrames) return false;" ++
                            "  const inParent = ft.childFrames.find((c) => c.frame.id === own.frame.id);" ++
                            "  if (!inParent) return false;" ++
                            "  if (!de(own, inParent)) return false;" ++
                            "  if ('childFrames' in own) return false;" ++
                            "  const { id, loaderId, ...rest } = own.frame;" ++
                            "  return de(rest, {" ++
                            "    parentId: ft.frame.id," ++
                            "    name: ''," ++
                            "    url: 'http://127.0.0.1:20622/__fixtures/oopif-child-quads.html'," ++
                            "    domainAndRegistry: ''," ++
                            "    securityOrigin: 'http://127.0.0.1:20622'," ++
                            "    securityOriginDetails: { isLocalhost: true }," ++
                            "    mimeType: 'text/html'," ++
                            "    adFrameStatus: { adFrameType: 'none', explanations: [] }," ++
                            "    secureContextType: 'SecureLocalhost'," ++
                            "    crossOriginIsolatedContextType: 'NotIsolatedFeatureDisabled'," ++
                            "    gatedAPIFeatures: []" ++
                            "  });" ++
                            "}",
                        );
                    }
                }
            }
        }
        checkCase("e2e_page_frame_metadata", *passed, *failed, "a child frame's own session reports the same Page.Frame", ok);
    }

    std.debug.print("[e2e_page_frame_metadata] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}

fn extractTidValueKey(json: []const u8, key: []const u8): ([]const u8)? {
    let pat_buf: [128]u8 = undefined;
    const pat = std.fmt.bufPrint(&pat_buf, "\"{s}\":\"", .{key}) catch return null;
    const pos = std.mem.indexOf(u8, json, pat) orelse return null;
    const start = pos + pat.len;
    let i = start;
    while (i < json.len) : (i += 1) {
        if (json[i] == '\\') {
            i += 1;
            continue;
        }
        if (json[i] == '"') {
            return json[start..i];
        }
    }
    return null;
}

fn extractTidValue(json: []const u8): ([]const u8)? {
    return extractTidValueKey(json, "value");
}
