import {
    CdpClient,
    checkCase,
    shouldRunCase,
    htons,
    SockAddrIn,
    PollFd,
    socket,
    setsockopt,
    bind,
    listen,
    accept,
    read,
    write,
    close,
    poll,
    usleep,
} from "./batch28_helpers";

struct HitEntry {
    key: [64]u8 = undefined,
    key_len: usize = 0,
    count: u32 = 0,
}

struct WorkerServerCtx {
    listen_fd: i32,
    port: u16,
    stop: bool = false,
    hits: [32]HitEntry = undefined,
    hits_len: usize = 0,
}

fn recordHit(ctx: *WorkerServerCtx, k: []const u8) {
    let i: usize = 0;
    while (i < ctx.hits_len) : (i += 1) {
        if (std.mem.eql(u8, ctx.hits[i].key[0..ctx.hits[i].key_len], k)) {
            ctx.hits[i].count += 1;
            return;
        }
    }
    if (ctx.hits_len < ctx.hits.len) {
        const n = @min(k.len, 64);
        @memcpy(ctx.hits[ctx.hits_len].key[0..n], k[0..n]);
        ctx.hits[ctx.hits_len].key_len = n;
        ctx.hits[ctx.hits_len].count = 1;
        ctx.hits_len += 1;
    }
}

fn getHit(ctx: *WorkerServerCtx, k: []const u8): u32 {
    let i: usize = 0;
    while (i < ctx.hits_len) : (i += 1) {
        if (std.mem.eql(u8, ctx.hits[i].key[0..ctx.hits[i].key_len], k)) {
            return ctx.hits[i].count;
        }
    }
    return 0;
}

fn hexVal(c: u8): u8? {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return null;
}

fn urlDecode(src: []const u8, out: []u8): []const u8 {
    let i: usize = 0;
    let j: usize = 0;
    while (i < src.len && j < out.len) {
        if (src[i] == '%' && i + 2 < src.len) {
            if (hi := hexVal(src[i + 1])) {
                if (lo := hexVal(src[i + 2])) {
                    out[j] = (hi << 4) | lo;
                    i += 3;
                    j += 1;
                    continue;
                }
            }
        }
        out[j] = src[i];
        i += 1;
        j += 1;
    }
    return out[0..j];
}

fn sendHttpResp(fd: i32, status: []const u8, content_type: []const u8, extra_headers: []const u8, body: []const u8) {
    let hdr_buf: [2048]u8 = undefined;
    const hdr = std.fmt.bufPrint(
        &hdr_buf,
        "HTTP/1.1 {s}\r\nContent-Type: {s}\r\nContent-Length: {d}\r\nConnection: close\r\n{s}\r\n",
        .{ status, content_type, body.len, extra_headers },
    ) catch return;
    unsafe {
        * = write(fd, hdr.ptr, hdr.len);
        if (body.len > 0) {
            * = write(fd, body.ptr, body.len);
        }
    }
}

fn workerServerThread(ctx: *WorkerServerCtx) {
    let req_buf: [4096]u8 = undefined;
    while (!ctx.stop) {
        let pfd = PollFd{ fd: ctx.listen_fd, events: 1, revents: 0 };
        const pr = unsafe { poll(&pfd, 1, 50) };
        if (pr <= 0) continue;
        const cfd = accept(ctx.listen_fd, null, null);
        if (cfd < 0) break;

        const rn = unsafe { read(cfd, &req_buf, req_buf.len) };
        if (rn > 0) {
            const req = req_buf[0..@as(usize, @intCast(rn))];
            const line_end = std.mem.indexOf(u8, req, "\r\n") orelse req.len;
            const line = req[0..line_end];
            const sp1 = std.mem.indexOfScalar(u8, line, ' ') orelse 0;
            const rest = if (sp1 + 1 < line.len) line[sp1 + 1 ..] else "";
            const sp2 = std.mem.indexOfScalar(u8, rest, ' ') orelse rest.len;
            const full_path = rest[0..sp2];
            const qm = std.mem.indexOfScalar(u8, full_path, '?') orelse full_path.len;
            const path = full_path[0..qm];
            const query = if (qm + 1 < full_path.len) full_path[qm + 1 ..] else "";

            if (std.mem.eql(u8, path, "/__fixtures/worker-host.html")) {
                sendHttpResp(
                    cfd,
                    "200 OK",
                    "text/html; charset=utf-8",
                    "",
                    "<!doctype html><html><head><meta charset=\"utf-8\" /><title>kitesurf worker host</title></head><body><p>ok</p></body></html>",
                );
            } else if (std.mem.eql(u8, path, "/__fixtures/worker-echo.js")) {
                const js =
                    "var hops = 0;" ++
                    "self.onmessage = function (event) {" ++
                    "  hops += 1;" ++
                    "  fetch('/__fixtures/xhr-data.txt')" ++
                    "    .then(function (r) { return r.text(); })" ++
                    "    .then(function (body) {" ++
                    "      self.postMessage({ echo: event.data, hops: hops, href: self.location.href, body: body.trim() });" ++
                    "    }, function (err) { self.postMessage({ error: String(err) }); });" ++
                    "};";
                sendHttpResp(cfd, "200 OK", "text/javascript; charset=utf-8", "", js);
            } else if (std.mem.eql(u8, path, "/__fixtures/xhr-data.txt")) {
                sendHttpResp(cfd, "200 OK", "text/plain; charset=utf-8", "", "kitesurf-xhr-ok\n");
            } else if (std.mem.eql(u8, path, "/__fixtures/worker-at-load.html")) {
                const html =
                    "<!doctype html><html><head><meta charset=\"utf-8\" /><title>worker at load</title></head><body><script>" ++
                    "(function () {" ++
                    "  var source = \"fetch('/__fixtures/xhr-data.txt').then(function (r) { return r.text(); }).then(function (body) { postMessage({ origin: self.location.origin, body: body.trim() }); });\";" ++
                    "  var worker = new Worker(URL.createObjectURL(new Blob([source])));" ++
                    "  worker.onmessage = function (e) { document.title = 'WORKER:' + JSON.stringify(e.data); worker.terminate(); };" ++
                    "  worker.onerror = function (e) { document.title = 'WORKER:' + JSON.stringify({ error: e.message || 'error' }); };" ++
                    "})();" ++
                    "</script></body></html>";
                sendHttpResp(cfd, "200 OK", "text/html; charset=utf-8", "", html);
            } else if (std.mem.eql(u8, path, "/__fixtures/oopif-host-worker.html")) {
                let body_buf: [1024]u8 = undefined;
                const body = std.fmt.bufPrint(
                    &body_buf,
                    "<!doctype html><html><head><meta charset=\"utf-8\" /><title>oopif-host-worker</title></head>" ++
                    "<body style=\"margin:0\"><iframe src=\"http://127.0.0.1:{d}/__fixtures/oopif-child-worker.html\" width=\"200\" height=\"100\" style=\"border:0\"></iframe>" ++
                    "<script>window.addEventListener('message', function (e) {{ if (e.data && e.data.worker) document.title = 'OOPIF-WORKER:' + JSON.stringify(e.data); }});</script></body></html>",
                    .{ctx.port},
                ) catch "";
                sendHttpResp(cfd, "200 OK", "text/html; charset=utf-8", "", body);
            } else if (std.mem.eql(u8, path, "/__fixtures/oopif-child-worker.html")) {
                const html =
                    "<!doctype html><html><head><meta charset=\"utf-8\" /><title>oopif-child-worker</title></head><body><script>" ++
                    "var worker = new Worker(URL.createObjectURL(new Blob([\"postMessage('up')\"])));" ++
                    "worker.onmessage = function (e) { window.parent.postMessage({ worker: 'message', data: e.data }, '*'); };" ++
                    "worker.onerror = function (e) { window.parent.postMessage({ worker: 'error', message: e.message }, '*'); };" ++
                    "</script></body></html>";
                sendHttpResp(cfd, "200 OK", "text/html; charset=utf-8", "", html);
            } else if (std.mem.eql(u8, path, "/__fixtures/response-shapes/page.html")) {
                sendHttpResp(cfd, "200 OK", "text/html; charset=utf-8", "", "<p>ok</p>");
            } else if (std.mem.eql(u8, path, "/__fixtures/response-shapes/redirect")) {
                sendHttpResp(
                    cfd,
                    "302 Found",
                    "text/plain",
                    "Location: /__fixtures/response-shapes/page.html\r\n",
                    "",
                );
            } else if (std.mem.eql(u8, path, "/__fixtures/cors-redirect")) {
                let to_val: []const u8 = "/__fixtures/worker-echo.js";
                if (pos := std.mem.indexOf(u8, query, "to=")) {
                    const raw = query[pos + 3 ..];
                    const amp = std.mem.indexOfScalar(u8, raw, '&') orelse raw.len;
                    to_val = raw[0..amp];
                }
                let dec_buf: [512]u8 = undefined;
                const decoded = urlDecode(to_val, &dec_buf);
                let eh_buf: [640]u8 = undefined;
                const eh = std.fmt.bufPrint(
                    &eh_buf,
                    "Location: {s}\r\nAccess-Control-Allow-Origin: *\r\nAccess-Control-Allow-Credentials: true\r\n",
                    .{decoded},
                ) catch "";
                sendHttpResp(cfd, "302 Found", "text/plain", eh, "");
            } else if (std.mem.startsWith(u8, path, "/__fixtures/worker-hop/") && std.mem.endsWith(u8, path, ".js")) {
                const key = path["/__fixtures/worker-hop/".len .. path.len - 3];
                recordHit(ctx, key);
                let body_buf: [256]u8 = undefined;
                const body = std.fmt.bufPrint(&body_buf, "postMessage(\"hop:{s}\")", .{key}) catch "";
                sendHttpResp(
                    cfd,
                    "200 OK",
                    "text/javascript; charset=utf-8",
                    "Access-Control-Allow-Origin: *\r\n",
                    body,
                );
            } else if (std.mem.startsWith(u8, path, "/__fixtures/worker-hop-hits/")) {
                const key = path["/__fixtures/worker-hop-hits/".len..];
                const cnt = getHit(ctx, key);
                let body_buf: [128]u8 = undefined;
                const body = std.fmt.bufPrint(&body_buf, "{{\"hits\":{d}}}", .{cnt}) catch "{\"hits\":0}";
                sendHttpResp(cfd, "200 OK", "application/json", "Cache-Control: no-store\r\n", body);
            } else {
                sendHttpResp(cfd, "404 Not Found", "text/plain", "", "not found");
            }
        }
        * = close(cfd);
    }
}

fn waitForTitlePrefix(client: *CdpClient, prefix: []const u8, timeout_ms: i64): bool {
    let elapsed: i64 = 0;
    let expr_buf: [256]u8 = undefined;
    const expr = std.fmt.bufPrint(&expr_buf, "document.title.startsWith('{s}')", .{prefix}) catch return false;
    while (elapsed < timeout_ms) {
        if (client.evalTrue(expr)) return true;
        * = usleep(50_000);
        elapsed += 50;
    }
    return false;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    // Start local fixture HTTP server on port + 1000 (20529)
    const http_port: u16 = port + 1000;
    const sfd = socket(2, 1, 0);
    if (sfd < 0) {
        std.debug.print("[e2e_dedicated_worker] socket error\n", .{});
        return false;
    }
    const one: i32 = 1;
    * = setsockopt(sfd, 1, 2, &one, 4);
    let addr = SockAddrIn{
        sin_family: 2,
        sin_port: htons(http_port),
        sin_addr: 0x0100007F,
        sin_zero: [ 0, 0, 0, 0, 0, 0, 0, 0 ],
    };
    if (bind(sfd, &addr, @sizeOf(SockAddrIn)) < 0 || listen(sfd, 16) < 0) {
        std.debug.print("[e2e_dedicated_worker] bind/listen error on port {d}\n", .{http_port});
        * = close(sfd);
        return false;
    }

    let srv_ctx = WorkerServerCtx{ listen_fd: sfd, port: http_port, stop: false };
    const srv_th: std.Thread = std.Thread.spawn(.{}, workerServerThread, .{&srv_ctx}) catch {
        * = close(sfd);
        return false;
    };
    defer {
        srv_ctx.stop = true;
        * = close(sfd);
        srv_th.join();
    }

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_dedicated_worker] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    let url_buf: [256]u8 = undefined;

    // Case 1: blob worker answers messages and sees a worker global
    if (shouldRunCase(case_filter, "blob-worker-answers-messages-and-sees-worker-global")) {
        const set_ok = client.setContent("<p>x</p>");
        const ok = set_ok && client.evalTrue(
            "(() => new Promise((resolve) => {" ++
            "  const source = `" ++
            "    var seen = 0;" ++
            "    self.onmessage = function (e) {" ++
            "      seen += 1;" ++
            "      postMessage({" ++
            "        echo: e.data," ++
            "        seen: seen," ++
            "        name: self.name," ++
            "        isScope: self instanceof DedicatedWorkerGlobalScope," ++
            "        noDocument: typeof document === 'undefined'," ++
            "        protocol: location.protocol," ++
            "        ua: navigator.userAgent.length > 0," ++
            "        imageData: new ImageData(2, 1).data.length," ++
            "        emptyImageData: (function () {" ++
            "          try { new ImageData(new Uint8ClampedArray(0), 1); return 'no error'; } catch (err) { return err.name; }" ++
            "        })()" ++
            "      });" ++
            "    };`;" ++
            "  const url = URL.createObjectURL(new Blob([source], { type: 'text/javascript' }));" ++
            "  const worker = new Worker(url, { name: 'echo' });" ++
            "  const replies = [];" ++
            "  const timer = setTimeout(() => resolve(false), 8000);" ++
            "  worker.onmessage = (e) => {" ++
            "    replies.push(e.data);" ++
            "    if (replies.length === 2) {" ++
            "      clearTimeout(timer);" ++
            "      worker.terminate();" ++
            "      const exp = [" ++
            "        { echo: { n: 1 }, seen: 1, name: 'echo', isScope: true, noDocument: true, protocol: 'blob:', ua: true, imageData: 8, emptyImageData: 'InvalidStateError' }," ++
            "        { echo: { n: 2, nested: [1, { deep: true }] }, seen: 2, name: 'echo', isScope: true, noDocument: true, protocol: 'blob:', ua: true, imageData: 8, emptyImageData: 'InvalidStateError' }" ++
            "      ];" ++
            "      resolve(JSON.stringify(replies) === JSON.stringify(exp));" ++
            "    }" ++
            "  };" ++
            "  worker.postMessage({ n: 1 });" ++
            "  worker.postMessage({ n: 2, nested: [1, { deep: true }] });" ++
            "}))()",
        );
        checkCase("e2e_dedicated_worker", *passed, *failed, "blob-worker-answers-messages-and-sees-worker-global", ok);
    }

    // Case 2: data: worker runs, and importScripts throws
    if (shouldRunCase(case_filter, "data-worker-runs-and-importScripts-throws")) {
        const set_ok = client.setContent("<p>x</p>");
        const ok = set_ok && client.evalTrue(
            "(() => new Promise((resolve) => {" ++
            "  const source = \"var r = 6 * 7; try { importScripts('x.js'); } catch (e) { r = [r, e.name]; } postMessage(r);\";" ++
            "  const worker = new Worker('data:text/javascript,' + encodeURIComponent(source));" ++
            "  const timer = setTimeout(() => resolve(false), 8000);" ++
            "  worker.addEventListener('message', (e) => {" ++
            "    clearTimeout(timer);" ++
            "    worker.terminate();" ++
            "    resolve(JSON.stringify(e.data) === JSON.stringify([42, 'NetworkError']));" ++
            "  }, { once: true });" ++
            "}))()",
        );
        checkCase("e2e_dedicated_worker", *passed, *failed, "data-worker-runs-and-importScripts-throws", ok);
    }

    // Case 3: http worker loads from page origin and fetches through gateway
    if (shouldRunCase(case_filter, "http-worker-loads-from-page-origin-and-fetches")) {
        const host_url = std.fmt.bufPrint(&url_buf, "http://127.0.0.1:{d}/__fixtures/worker-host.html", .{http_port}) catch "";
        const nav_ok = client.navigate(host_url);
        let expr_buf: [1024]u8 = undefined;
        const expr = std.fmt.bufPrint(
            &expr_buf,
            "(() => new Promise((resolve) => {{" ++
            "  const worker = new Worker('/__fixtures/worker-echo.js');" ++
            "  const timer = setTimeout(() => resolve(false), 8000);" ++
            "  worker.onmessage = (e) => {{" ++
            "    clearTimeout(timer);" ++
            "    worker.terminate();" ++
            "    const exp = {{ echo: 'ping', hops: 1, href: 'http://127.0.0.1:{d}/__fixtures/worker-echo.js', body: 'kitesurf-xhr-ok' }};" ++
            "    resolve(JSON.stringify(e.data) === JSON.stringify(exp));" ++
            "  }};" ++
            "  worker.postMessage('ping');" ++
            "}}))()",
            .{http_port},
        ) catch "";
        const ok = nav_ok && client.evalTrue(expr);
        checkCase("e2e_dedicated_worker", *passed, *failed, "http-worker-loads-from-page-origin-and-fetches", ok);
    }

    // Case 4: worker's same-origin fetch stays same-origin across a redirect
    if (shouldRunCase(case_filter, "worker-same-origin-fetch-stays-same-origin-across-redirect")) {
        const host_url = std.fmt.bufPrint(&url_buf, "http://127.0.0.1:{d}/__fixtures/worker-host.html", .{http_port}) catch "";
        const nav_ok = client.navigate(host_url);
        const ok = nav_ok && client.evalTrue(
            "(() => new Promise((resolve) => {" ++
            "  const urls = ['/__fixtures/response-shapes/page.html', '/__fixtures/response-shapes/redirect'].map((u) => location.origin + u);" ++
            "  const source = \"const go = (u) => fetch(u).then((r) => r.status + ' ' + r.type, () => 'rejected');Promise.all(\" + JSON.stringify(urls) + \".map(go)).then((r) => postMessage(r));\";" ++
            "  const worker = new Worker(URL.createObjectURL(new Blob([source])));" ++
            "  const timer = setTimeout(() => resolve(false), 8000);" ++
            "  worker.onmessage = (e) => {" ++
            "    clearTimeout(timer);" ++
            "    worker.terminate();" ++
            "    resolve(JSON.stringify(e.data) === JSON.stringify(['200 basic', '200 basic']));" ++
            "  };" ++
            "}))()",
        );
        checkCase("e2e_dedicated_worker", *passed, *failed, "worker-same-origin-fetch-stays-same-origin-across-redirect", ok);
    }

    // Case 5: same-origin worker script redirect still loads
    if (shouldRunCase(case_filter, "same-origin-worker-script-redirect-loads")) {
        const host_url = std.fmt.bufPrint(&url_buf, "http://127.0.0.1:{d}/__fixtures/worker-host.html", .{http_port}) catch "";
        const nav_ok = client.navigate(host_url);
        let expr_buf: [1536]u8 = undefined;
        const expr = std.fmt.bufPrint(
            &expr_buf,
            "(() => new Promise(async (resolve) => {{" ++
            "  const key = 'same_' + Math.random().toString(36).slice(2);" ++
            "  const terminal = 'http://127.0.0.1:{d}/__fixtures/worker-hop/' + key + '.js';" ++
            "  const start = '/__fixtures/cors-redirect?to=' + encodeURIComponent(terminal);" ++
            "  const outcome = await new Promise((res) => {{" ++
            "    const w = new Worker(start);" ++
            "    w.onmessage = (e) => res({{ message: e.data }});" ++
            "    w.onerror = () => res({{ error: true }});" ++
            "  }});" ++
            "  const hits = await Promise.all(['/__fixtures/worker-hop-hits/' + key, '/__fixtures/worker-hop-hits/back-' + key].map((u) => fetch(u).then((r) => r.json()).then((b) => b.hits)));" ++
            "  resolve(hits[0] === 1 && hits[1] === 0 && outcome.message === 'hop:' + key);" ++
            "}}))()",
            .{http_port},
        ) catch "";
        const ok = nav_ok && client.evalTrue(expr);
        checkCase("e2e_dedicated_worker", *passed, *failed, "same-origin-worker-script-redirect-loads", ok);
    }

    // Case 6: cross-origin worker script redirect is refused before the hop
    if (shouldRunCase(case_filter, "cross-origin-worker-script-redirect-refused")) {
        const host_url = std.fmt.bufPrint(&url_buf, "http://127.0.0.1:{d}/__fixtures/worker-host.html", .{http_port}) catch "";
        const nav_ok = client.navigate(host_url);
        const ok = nav_ok && client.evalTrue(
            "(() => new Promise(async (resolve) => {" ++
            "  const key = 'cross_' + Math.random().toString(36).slice(2);" ++
            "  const terminal = 'https://ks-alt.invalid/__fixtures/worker-hop/' + key + '.js';" ++
            "  const start = '/__fixtures/cors-redirect?to=' + encodeURIComponent(terminal);" ++
            "  const outcome = await new Promise((res) => {" ++
            "    const w = new Worker(start);" ++
            "    w.onmessage = (e) => res({ message: e.data });" ++
            "    w.onerror = () => res({ error: true });" ++
            "  });" ++
            "  const hits = await Promise.all(['/__fixtures/worker-hop-hits/' + key, '/__fixtures/worker-hop-hits/back-' + key].map((u) => fetch(u).then((r) => r.json()).then((b) => b.hits)));" ++
            "  resolve(hits[0] === 0 && hits[1] === 0 && outcome.error === true);" ++
            "}))()",
        );
        checkCase("e2e_dedicated_worker", *passed, *failed, "cross-origin-worker-script-redirect-refused", ok);
    }

    // Case 7: redirect that leaves the creator origin is refused before the foreign hop
    if (shouldRunCase(case_filter, "redirect-leaving-creator-origin-refused")) {
        const host_url = std.fmt.bufPrint(&url_buf, "http://127.0.0.1:{d}/__fixtures/worker-host.html", .{http_port}) catch "";
        const nav_ok = client.navigate(host_url);
        let expr_buf: [1536]u8 = undefined;
        const expr = std.fmt.bufPrint(
            &expr_buf,
            "(() => new Promise(async (resolve) => {{" ++
            "  const key = 'via_' + Math.random().toString(36).slice(2);" ++
            "  const terminal = 'http://127.0.0.1:{d}/__fixtures/worker-hop/' + key + '.js';" ++
            "  const target = 'https://ks-alt.invalid/__fixtures/worker-hop-back?key=' + key + '&to=' + encodeURIComponent(terminal);" ++
            "  const start = '/__fixtures/cors-redirect?to=' + encodeURIComponent(target);" ++
            "  const outcome = await new Promise((res) => {{" ++
            "    const w = new Worker(start);" ++
            "    w.onmessage = (e) => res({{ message: e.data }});" ++
            "    w.onerror = () => res({{ error: true }});" ++
            "  }});" ++
            "  const hits = await Promise.all(['/__fixtures/worker-hop-hits/' + key, '/__fixtures/worker-hop-hits/back-' + key].map((u) => fetch(u).then((r) => r.json()).then((b) => b.hits)));" ++
            "  resolve(hits[0] === 0 && hits[1] === 0 && outcome.error === true);" ++
            "}}))()",
            .{http_port},
        ) catch "";
        const ok = nav_ok && client.evalTrue(expr);
        checkCase("e2e_dedicated_worker", *passed, *failed, "redirect-leaving-creator-origin-refused", ok);
    }

    // Case 8: page-replaced URL origin cannot widen a worker script redirect
    if (shouldRunCase(case_filter, "page-replaced-URL-origin-cannot-widen-redirect")) {
        const host_url = std.fmt.bufPrint(&url_buf, "http://127.0.0.1:{d}/__fixtures/worker-host.html", .{http_port}) catch "";
        const nav_ok = client.navigate(host_url);
        const ok = nav_ok && client.evalTrue(
            "(() => new Promise(async (resolve) => {" ++
            "  const key = 'poison_' + Math.random().toString(36).slice(2);" ++
            "  const terminal = 'https://ks-alt.invalid/__fixtures/worker-hop/' + key + '.js';" ++
            "  const start = '/__fixtures/cors-redirect?to=' + encodeURIComponent(terminal);" ++
            "  const outcome = await new Promise((res) => {" ++
            "    var NativeURL = URL;" ++
            "    var pageOrigin = new NativeURL(location.href).origin;" ++
            "    var descriptor = Object.getOwnPropertyDescriptor(NativeURL.prototype, 'origin');" ++
            "    Object.defineProperty(NativeURL.prototype, 'origin', { configurable: true, get: function () { return pageOrigin; } });" ++
            "    var restore = function () { Object.defineProperty(NativeURL.prototype, 'origin', descriptor); };" ++
            "    var w = new Worker(start);" ++
            "    w.onmessage = function (e) { restore(); res({ message: e.data }); };" ++
            "    w.onerror = function () { restore(); res({ error: true }); };" ++
            "  });" ++
            "  const hits = await Promise.all(['/__fixtures/worker-hop-hits/' + key, '/__fixtures/worker-hop-hits/back-' + key].map((u) => fetch(u).then((r) => r.json()).then((b) => b.hits)));" ++
            "  resolve(hits[0] === 0 && hits[1] === 0 && outcome.error === true);" ++
            "}))()",
        );
        checkCase("e2e_dedicated_worker", *passed, *failed, "page-replaced-URL-origin-cannot-widen-redirect", ok);
    }

    // Case 9: transferred buffers detach on sender and arrive intact
    if (shouldRunCase(case_filter, "transferred-buffers-detach-on-sender-and-arrive-intact")) {
        const set_ok = client.setContent("<p>x</p>");
        const ok = set_ok && client.evalTrue(
            "(() => new Promise(async (resolve) => {" ++
            "  var source = 'self.onmessage = function (e) {' +" ++
            "    'var bytes = new Uint8Array(e.data); var sum = 0;' +" ++
            "    'for (var i = 0; i < bytes.length; i++) sum += bytes[i];' +" ++
            "    'var back = new Uint8Array([sum & 255]).buffer;' +" ++
            "    'postMessage({ sum: sum, length: bytes.length, back: back }, [back]); };';" ++
            "  var worker = new Worker(URL.createObjectURL(new Blob([source])));" ++
            "  var buffer = new Uint8Array([1, 2, 3, 4]).buffer;" ++
            "  var reply = await new Promise(function (res) { worker.onmessage = function (e) { res(e.data); }; worker.postMessage(buffer, [buffer]); });" ++
            "  worker.terminate();" ++
            "  var portThrew = '';" ++
            "  try { var port = new MessageChannel().port1; new Worker(URL.createObjectURL(new Blob(['']))).postMessage(port, [port]); } catch (err) { portThrew = err.name; }" ++
            "  var out = { detached: buffer.byteLength, sum: reply.sum, length: reply.length, back: Array.from(new Uint8Array(reply.back)), backIsBuffer: reply.back instanceof ArrayBuffer, portThrew: portThrew };" ++
            "  var exp = { detached: 0, sum: 10, length: 4, back: [10], backIsBuffer: true, portThrew: 'DataCloneError' };" ++
            "  resolve(JSON.stringify(out) === JSON.stringify(exp));" ++
            "}))()",
        );
        checkCase("e2e_dedicated_worker", *passed, *failed, "transferred-buffers-detach-on-sender-and-arrive-intact", ok);
    }

    // Case 10: terminate and self.close free slot for next worker
    if (shouldRunCase(case_filter, "terminate-and-self-close-free-slot")) {
        const set_ok = client.setContent("<p>x</p>");
        const ok = set_ok && client.evalTrue(
            "(() => new Promise(async (resolve) => {" ++
            "  const blob = (src) => URL.createObjectURL(new Blob([src]));" ++
            "  const firstReply = (w) => new Promise((res) => { w.onmessage = (e) => res(e.data); w.onerror = () => res('error'); });" ++
            "  const a = new Worker(blob(\"postMessage('a')\"));" ++
            "  const aSaid = await firstReply(a);" ++
            "  const b = new Worker(blob(\"postMessage('b')\"));" ++
            "  const bSaid = await firstReply(b);" ++
            "  a.terminate();" ++
            "  const c = new Worker(blob(\"postMessage('c'); close(); postMessage('same task'); setTimeout(function () { postMessage('later task'); }, 0)\"));" ++
            "  const cSaid = [];" ++
            "  await new Promise((res) => { c.onmessage = (e) => cSaid.push(e.data); setTimeout(res, 500); });" ++
            "  const d = new Worker(blob(\"postMessage('d')\"));" ++
            "  const dSaid = await firstReply(d);" ++
            "  d.terminate();" ++
            "  resolve(aSaid === 'a' && bSaid === 'error' && JSON.stringify(cSaid) === JSON.stringify(['c', 'same task']) && dSaid === 'd');" ++
            "}))()",
        );
        checkCase("e2e_dedicated_worker", *passed, *failed, "terminate-and-self-close-free-slot", ok);
    }

    // Case 11: uncaught worker errors fire error unless handled
    if (shouldRunCase(case_filter, "uncaught-worker-errors-fire-error-unless-handled")) {
        * = client.navigate("about:blank");
        const set_ok = client.setContent("<p>x</p>");
        const ok = set_ok && client.evalTrue(
            "(() => new Promise(async (resolve) => {" ++
            "  const run = (src, message) => new Promise((res) => {" ++
            "    const w = new Worker(URL.createObjectURL(new Blob([src])));" ++
            "    w.onerror = (e) => { e.preventDefault(); res({ error: e.message, line: e.lineno, file: e.filename.slice(0, 5) }); w.terminate(); };" ++
            "    w.onmessage = (e) => { res({ message: e.data }); w.terminate(); };" ++
            "    w.postMessage(message);" ++
            "  });" ++
            "  const thrown = await run(\"self.onmessage = function () {\\n  throw new Error('boom');\\n};\", 1);" ++
            "  const handled = await run(\"self.onerror = function () { postMessage('handled'); return true; };\\nself.onmessage = function () { throw new Error('quiet'); };\", 1);" ++
            "  const exp = { thrown: { error: 'Uncaught Error: boom', line: 2, file: 'blob:' }, handled: { message: 'handled' } };" ++
            "  resolve(JSON.stringify({ thrown, handled }) === JSON.stringify(exp));" ++
            "}))()",
        );
        checkCase("e2e_dedicated_worker", *passed, *failed, "uncaught-worker-errors-fire-error-unless-handled", ok);
    }

    // Case 12: worker script that does not parse fires plain Event
    if (shouldRunCase(case_filter, "worker-script-syntax-error-fires-plain-Event")) {
        const set_ok = client.setContent("<p>x</p>");
        const ok = set_ok && client.evalTrue(
            "(() => new Promise((resolve) => {" ++
            "  var w = new Worker(URL.createObjectURL(new Blob(['postMessage(1;'])));" ++
            "  w.onerror = function (e) { resolve(e.constructor.name === 'Event'); w.terminate(); };" ++
            "  w.onmessage = function () { resolve(false); w.terminate(); };" ++
            "}))()",
        );
        checkCase("e2e_dedicated_worker", *passed, *failed, "worker-script-syntax-error-fires-plain-Event", ok);
    }

    // Case 13: posted undefined arrives as undefined, null transfer throws TypeError
    if (shouldRunCase(case_filter, "posted-undefined-and-null-transfer-TypeError")) {
        const set_ok = client.setContent("<p>x</p>");
        const ok = set_ok && client.evalTrue(
            "(() => new Promise(async (resolve) => {" ++
            "  const run = (src) => new Promise((res) => {" ++
            "    var w = new Worker(URL.createObjectURL(new Blob([src])));" ++
            "    w.onerror = (e) => { res({ error: e.constructor.name }); w.terminate(); };" ++
            "    w.onmessage = (e) => { res({ message: e.data === undefined ? 'undefined' : e.data }); w.terminate(); };" ++
            "  });" ++
            "  const u = await run('postMessage(undefined)');" ++
            "  const nt = await run('try { postMessage(false, [null]); } catch (e) { postMessage(e.constructor.name); }');" ++
            "  resolve(u.message === 'undefined' && nt.message === 'TypeError');" ++
            "}))()",
        );
        checkCase("e2e_dedicated_worker", *passed, *failed, "posted-undefined-and-null-transfer-TypeError", ok);
    }

    // Case 14: posting SharedArrayBuffer throws DataCloneError on both sides
    if (shouldRunCase(case_filter, "posting-SharedArrayBuffer-throws-DataCloneError")) {
        const set_ok = client.setContent("<p>x</p>");
        const ok = set_ok && client.evalTrue(
            "(() => new Promise(async (resolve) => {" ++
            "  var fromPage = 'posted';" ++
            "  var w = new Worker(URL.createObjectURL(new Blob([''])));" ++
            "  try { w.postMessage({ nested: [new Uint8Array(new SharedArrayBuffer(4))] }); } catch (e) { fromPage = e.name; }" ++
            "  w.terminate();" ++
            "  var fromWorker = await new Promise((res) => {" ++
            "    var w2 = new Worker(URL.createObjectURL(new Blob(['try { postMessage(new SharedArrayBuffer(4)); } catch (e) { postMessage(e.name); }'])));" ++
            "    w2.onmessage = (e) => { res(e.data); w2.terminate(); };" ++
            "    w2.onerror = () => { res('error'); w2.terminate(); };" ++
            "  });" ++
            "  resolve(fromPage === 'DataCloneError' && fromWorker === 'DataCloneError');" ++
            "}))()",
        );
        checkCase("e2e_dedicated_worker", *passed, *failed, "posting-SharedArrayBuffer-throws-DataCloneError", ok);
    }

    // Case 15: worker's clock starts at its creation
    if (shouldRunCase(case_filter, "worker-clock-starts-at-creation")) {
        const set_ok = client.setContent("<p>x</p>");
        const ok = set_ok && client.evalTrue(
            "(() => new Promise((resolve) => {" ++
            "  var w = new Worker(URL.createObjectURL(new Blob(['postMessage([performance.now(), performance.timeOrigin + performance.now()])'])));" ++
            "  w.onmessage = (e) => {" ++
            "    w.terminate();" ++
            "    var workerNow = e.data[0], workerEpoch = e.data[1];" ++
            "    resolve(workerNow > 0 && workerNow < 60000 && Math.abs(performance.timeOrigin + performance.now() - workerEpoch) < 60000);" ++
            "  };" ++
            "  w.onerror = () => { w.terminate(); resolve(false); };" ++
            "}))()",
        );
        checkCase("e2e_dedicated_worker", *passed, *failed, "worker-clock-starts-at-creation", ok);
    }

    // Case 16: cross-origin and module workers throw at construction
    if (shouldRunCase(case_filter, "cross-origin-and-module-workers-throw-at-construction")) {
        const host_url = std.fmt.bufPrint(&url_buf, "http://127.0.0.1:{d}/__fixtures/worker-host.html", .{http_port}) catch "";
        const nav_ok = client.navigate(host_url);
        const ok = nav_ok && client.evalTrue(
            "(() => {" ++
            "  const nameOf = (fn) => { try { fn(); return 'constructed'; } catch (err) { return String(Reflect.get(Object(err), 'name')); } };" ++
            "  const out = {" ++
            "    crossOrigin: nameOf(() => new Worker('https://example.com/w.js'))," ++
            "    module: nameOf(() => new Worker('/__fixtures/worker-echo.js', { type: 'module' }))," ++
            "    shared: nameOf(() => new SharedWorker('/__fixtures/worker-echo.js'))," ++
            "    noArguments: nameOf(() => Reflect.construct(Worker, []))" ++
            "  };" ++
            "  const exp = { crossOrigin: 'SecurityError', module: 'NotSupportedError', shared: 'SecurityError', noArguments: 'TypeError' };" ++
            "  return JSON.stringify(out) === JSON.stringify(exp);" ++
            "})()",
        );
        checkCase("e2e_dedicated_worker", *passed, *failed, "cross-origin-and-module-workers-throw-at-construction", ok);
    }

    // Case 17: the page's CSP gates blob: and data: workers
    if (shouldRunCase(case_filter, "page-CSP-gates-blob-and-data-workers")) {
        const set_ok = client.navigate("data:text/html;charset=utf-8,%3Cmeta%20http-equiv%3D%22Content-Security-Policy%22%20content%3D%22script-src%20'unsafe-inline'%20blob%3A%22%3E");
        const ok = set_ok && client.evalTrue(
            "(() => new Promise(async (resolve) => {" ++
            "  const firstReply = (url) => new Promise((res) => {" ++
            "    const w = new Worker(url);" ++
            "    w.onmessage = (e) => { res(e.data); w.terminate(); };" ++
            "    w.onerror = () => res('error');" ++
            "  });" ++
            "  const b = await firstReply(URL.createObjectURL(new Blob([\"postMessage('up')\"])));" ++
            "  const d = await firstReply(\"data:text/javascript,postMessage('up')\");" ++
            "  resolve(b === 'up' && d === 'error');" ++
            "}))()",
        );
        checkCase("e2e_dedicated_worker", *passed, *failed, "page-CSP-gates-blob-and-data-workers", ok);
    }

    // Case 18: Clerk's timer worker ticks
    if (shouldRunCase(case_filter, "Clerk-timer-worker-ticks")) {
        const set_ok = client.setContent("<p>x</p>");
        const ok = set_ok && client.evalTrue(
            "(() => new Promise((resolve) => {" ++
            "  const source = 'var timers = {}; self.addEventListener(\"message\", function (e) { if (e.data.type === \"setTimeout\") { timers[e.data.id] = setTimeout(function () { self.postMessage({ id: e.data.id }); }, e.data.ms); } });';" ++
            "  const worker = new Worker(URL.createObjectURL(new Blob([source])));" ++
            "  const fired = [];" ++
            "  const timer = setTimeout(() => resolve(false), 8000);" ++
            "  worker.addEventListener('message', (e) => {" ++
            "    fired.push(e.data.id);" ++
            "    if (fired.length === 2) { clearTimeout(timer); worker.terminate(); resolve(JSON.stringify(fired) === JSON.stringify([1, 2])); }" ++
            "  });" ++
            "  worker.postMessage({ type: 'setTimeout', id: 2, ms: 60 });" ++
            "  worker.postMessage({ type: 'setTimeout', id: 1, ms: 10 });" ++
            "}))()",
        );
        checkCase("e2e_dedicated_worker", *passed, *failed, "Clerk-timer-worker-ticks", ok);
    }

    // Case 19: navigating away terminates old document's workers
    if (shouldRunCase(case_filter, "navigating-away-terminates-old-document-workers")) {
        const set1 = client.setContent("<p>first</p>");
        const r1 = set1 && client.evalTrue(
            "(() => new Promise((resolve) => {" ++
            "  const w = new Worker(URL.createObjectURL(new Blob([\"postMessage('up')\"])));" ++
            "  w.onmessage = (e) => resolve(e.data === 'up');" ++
            "  w.onerror = () => resolve(false);" ++
            "}))()",
        );
        const set2 = client.setContent("<p>second</p>");
        const r2 = set2 && client.evalTrue(
            "(() => new Promise((resolve) => {" ++
            "  const w = new Worker(URL.createObjectURL(new Blob([\"postMessage('up')\"])));" ++
            "  w.onmessage = (e) => resolve(e.data === 'up');" ++
            "  w.onerror = () => resolve(false);" ++
            "}))()",
        );
        checkCase("e2e_dedicated_worker", *passed, *failed, "navigating-away-terminates-old-document-workers", r1 && r2);
    }

    // Case 20: worker started during load reaches its page
    if (shouldRunCase(case_filter, "worker-started-during-load-reaches-page")) {
        const load_url = std.fmt.bufPrint(&url_buf, "http://127.0.0.1:{d}/__fixtures/worker-at-load.html", .{http_port}) catch "";
        const nav_ok = client.navigate(load_url);
        let ok = nav_ok && waitForTitlePrefix(*client, "WORKER:", 10000);
        if (ok) {
            let expr_buf: [512]u8 = undefined;
            const expr = std.fmt.bufPrint(
                &expr_buf,
                "(() => {{ const d = JSON.parse(document.title.slice('WORKER:'.length)); return d.origin === 'http://127.0.0.1:{d}' && d.body === 'kitesurf-xhr-ok'; }})()",
                .{http_port},
            ) catch "";
            ok = client.evalTrue(expr);
        }
        checkCase("e2e_dedicated_worker", *passed, *failed, "worker-started-during-load-reaches-page", ok);
    }

    // Case 21: setDocumentContent frees the slot for the new document's workers
    if (shouldRunCase(case_filter, "setDocumentContent-frees-slot-for-new-document-workers")) {
        const host_url = std.fmt.bufPrint(&url_buf, "http://127.0.0.1:{d}/__fixtures/worker-host.html", .{http_port}) catch "";
        const nav_ok = client.navigate(host_url);
        const first_ok = nav_ok && client.evalTrue(
            "(() => new Promise((resolve) => {" ++
            "  const w = new Worker(URL.createObjectURL(new Blob([\"postMessage('up')\"])));" ++
            "  w.onmessage = (e) => resolve(e.data === 'up');" ++
            "}))()",
        );
        let ok = false;
        if (first_ok) {
            const set_ok = client.setContent(
                "<script>var w = new Worker(URL.createObjectURL(new Blob(['postMessage(\"second\")'])));" ++
                "w.onmessage = function (e) { document.title = 'DOC:' + e.data; };" ++
                "w.onerror = function () { document.title = 'DOC:error'; };</script>",
            );
            ok = set_ok && waitForTitlePrefix(*client, "DOC:", 10000) && client.evalTrue("document.title === 'DOC:second'");
        }
        checkCase("e2e_dedicated_worker", *passed, *failed, "setDocumentContent-frees-slot-for-new-document-workers", ok);
    }

    // Case 22: worker created in an OOPIF reports to that frame
    if (shouldRunCase(case_filter, "worker-created-in-OOPIF-reports-to-frame")) {
        const oopif_url = std.fmt.bufPrint(&url_buf, "http://localhost:{d}/__fixtures/oopif-host-worker.html", .{http_port}) catch "";
        const nav_ok = client.navigate(oopif_url);
        let ok = nav_ok && waitForTitlePrefix(*client, "OOPIF-WORKER:", 15000);
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const d = JSON.parse(document.title.slice('OOPIF-WORKER:'.length));" ++
                "  return d.worker === 'error' && d.message === 'Failed to start worker: no isolate slot is free for this worker';" ++
                "})()",
            );
        }
        checkCase("e2e_dedicated_worker", *passed, *failed, "worker-created-in-OOPIF-reports-to-frame", ok);
    }

    std.debug.print("[e2e_dedicated_worker] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
