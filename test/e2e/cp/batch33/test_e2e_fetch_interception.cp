import {
    CdpClient,
    checkCase,
    shouldRunCase,
    appendJsonEscaped,
    extractJsonString,
    extractJsonInt,
    sleepMs,
} from "./batch33_helpers";
import { CdpFrameScanner } from "cap:cdp";

fn sendFulfillHtml(client: *CdpClient, req_id: []const u8, body_html: []const u8) {
    const enc_len = std.base64.standard.Encoder.calcSize(body_html.len);
    const b64 = client.alloc.alloc(u8, enc_len) catch return;
    defer client.alloc.free(b64);
    const encoded = std.base64.standard.Encoder.encode(b64, body_html);

    let buf: std.ArrayList(u8) = .empty;
    defer buf.deinit(client.alloc);
    buf.appendSlice(client.alloc, "{\"requestId\":\"") catch return;
    appendJsonEscaped(client.alloc, *buf, req_id) catch return;
    buf.appendSlice(client.alloc, "\",\"responseCode\":200,\"responseHeaders\":[{\"name\":\"content-type\",\"value\":\"text/html\"}],\"body\":\"") catch return;
    buf.appendSlice(client.alloc, encoded) catch return;
    buf.appendSlice(client.alloc, "\"}") catch return;

    * = client.sendAsync(client.sessionId(), "Fetch.fulfillRequest", buf.items) catch return;
}

fn sendFailRequest(client: *CdpClient, req_id: []const u8) {
    let buf: std.ArrayList(u8) = .empty;
    defer buf.deinit(client.alloc);
    buf.appendSlice(client.alloc, "{\"requestId\":\"") catch return;
    appendJsonEscaped(client.alloc, *buf, req_id) catch return;
    buf.appendSlice(client.alloc, "\",\"errorReason\":\"Aborted\"}") catch return;

    * = client.sendAsync(client.sessionId(), "Fetch.failRequest", buf.items) catch return;
}

fn sendContinueRequest(client: *CdpClient, req_id: []const u8, override_url: ([]const u8)?) {
    let buf: std.ArrayList(u8) = .empty;
    defer buf.deinit(client.alloc);
    buf.appendSlice(client.alloc, "{\"requestId\":\"") catch return;
    appendJsonEscaped(client.alloc, *buf, req_id) catch return;
    if (u := override_url) {
        buf.appendSlice(client.alloc, "\",\"url\":\"") catch return;
        appendJsonEscaped(client.alloc, *buf, u) catch return;
    }
    buf.appendSlice(client.alloc, "\"}") catch return;

    * = client.sendAsync(client.sessionId(), "Fetch.continueRequest", buf.items) catch return;
}

fn handlePaused(client: *CdpClient, mode: u8, frame: []const u8) {
    const req_id = extractJsonString(frame, "requestId") orelse return;
    const url = extractJsonString(frame, "url") orelse "";

    if (mode == 0) {
        if (std.mem.endsWith(u8, url, "/routed.html")) {
            sendFulfillHtml(client, req_id, "<title>routed-fulfilled</title><h1>from route</h1>");
        } else {
            sendContinueRequest(client, req_id, null);
        }
    } else if (mode == 1) {
        if (std.mem.endsWith(u8, url, "/aborted.json")) {
            sendFailRequest(client, req_id);
        } else {
            sendContinueRequest(client, req_id, null);
        }
    } else if (mode == 2) {
        if (std.mem.endsWith(u8, url, "/reroute-me.json")) {
            sendContinueRequest(client, req_id, "https://ks-other.invalid/__fixtures/echo-headers.json");
        } else {
            sendContinueRequest(client, req_id, null);
        }
    } else if (mode == 3) {
        if (std.mem.endsWith(u8, url, "/reroute-me.json")) {
            sendContinueRequest(client, req_id, "https://ks-other.invalid/__fixtures/no-acao-secret.json");
        } else {
            sendContinueRequest(client, req_id, null);
        }
    } else if (mode == 4) {
        if (std.mem.eql(u8, url, "https://ks.invalid/__fixtures/solid-red.png")) {
            sendContinueRequest(client, req_id, "https://ks-other.invalid/__fixtures/solid-red.png?ovr=1");
        } else {
            sendContinueRequest(client, req_id, null);
        }
    } else {
        sendContinueRequest(client, req_id, null);
    }
}

fn sendAndPumpFetch(client: *CdpClient, method: []const u8, params_json: []const u8, mode: u8): ([]u8)! {
    const msg_id = client.sendAsync(client.sessionId(), method, params_json)?;
    let tries: usize = 0;
    while (tries < 2048) : (tries += 1) {
        const frame = client.tr.recvTextFrame() orelse return error.RecvFailed;
        if (rid_str := CdpFrameScanner.extractTopLevelField(frame, "id", true)) {
            if (rid := CdpFrameScanner.parseFastI64(rid_str)) {
                if (rid == msg_id) {
                    return frame;
                }
            }
            client.alloc.free(frame);
            continue;
        }
        if (std.mem.indexOf(u8, frame, "\"Fetch.requestPaused\"") != null) {
            handlePaused(client, mode, frame);
        }
        client.alloc.free(frame);
    }
    return error.Timeout;
}

fn navWithFetch(client: *CdpClient, url: []const u8, mode: u8): bool {
    let buf: std.ArrayList(u8) = .empty;
    defer buf.deinit(client.alloc);
    buf.appendSlice(client.alloc, "{\"url\":\"") catch return false;
    appendJsonEscaped(client.alloc, *buf, url) catch return false;
    buf.appendSlice(client.alloc, "\"}") catch return false;

    const res = sendAndPumpFetch(client, "Page.navigate", buf.items, mode) catch return false;
    defer client.alloc.free(res);
    return std.mem.indexOf(u8, res, "\"error\"") == null &&
        std.mem.indexOf(u8, res, "\"errorText\"") == null;
}

fn evalWithFetch(client: *CdpClient, expr: []const u8, mode: u8): ([]u8)! {
    let buf: std.ArrayList(u8) = .empty;
    defer buf.deinit(client.alloc);
    buf.appendSlice(client.alloc, "{\"expression\":\"")?;
    appendJsonEscaped(client.alloc, *buf, expr)?;
    buf.appendSlice(client.alloc, "\",\"returnByValue\":true,\"awaitPromise\":true}")?;
    return sendAndPumpFetch(client, "Runtime.evaluate", buf.items, mode);
}

fn evalContainsWithFetch(client: *CdpClient, expr: []const u8, needle: []const u8, mode: u8): bool {
    const res = evalWithFetch(client, expr, mode) catch return false;
    defer client.alloc.free(res);
    return std.mem.indexOf(u8, res, needle) != null;
}

fn enableFetch(client: *CdpClient): bool {
    const res = client.send("Fetch.enable", "{}") catch return false;
    defer client.alloc.free(res);
    return std.mem.indexOf(u8, res, "\"error\"") == null;
}

fn readRetainedImageCount(client: *CdpClient): i64? {
    const res = client.send("Kitesurf.getMemoryStats", "{}") catch return null;
    defer client.alloc.free(res);
    return extractJsonInt(res, "retainedImageCount");
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    if (shouldRunCase(case_filter, "setRequestInterception: respond fulfills a navigation without egress")) {
        let ok = false;
        if (c := CdpClient.launch(alloc, port, dir) catch null) {
            let client = c;
            defer client.deinit();
            defer client.close();
            if (enableFetch(*client) && navWithFetch(*client, "https://ks.invalid/routed.html", 0)) {
                ok = evalContainsWithFetch(*client, "document.title", "\"value\":\"routed-fulfilled\"", 0);
            }
        }
        checkCase("e2e_fetch_interception", *passed, *failed, "setRequestInterception: respond fulfills a navigation without egress", ok);
    }

    if (shouldRunCase(case_filter, "setRequestInterception: abort surfaces a network error to the page")) {
        let ok = false;
        if (c := CdpClient.launch(alloc, port, dir) catch null) {
            let client = c;
            defer client.deinit();
            defer client.close();
            if (enableFetch(*client) && navWithFetch(*client, "https://ks.invalid/__fixtures/lifecycle.html", 1)) {
                ok = evalContainsWithFetch(*client, "fetch('/aborted.json').then(() => 'resolved', () => 'rejected')", "\"value\":\"rejected\"", 1);
            }
        }
        checkCase("e2e_fetch_interception", *passed, *failed, "setRequestInterception: abort surfaces a network error to the page", ok);
    }

    if (shouldRunCase(case_filter, "setRequestInterception: continue with URL override reroutes the fetch")) {
        let ok = false;
        if (c := CdpClient.launch(alloc, port, dir) catch null) {
            let client = c;
            defer client.deinit();
            defer client.close();
            if (enableFetch(*client) && navWithFetch(*client, "https://ks.invalid/__fixtures/lifecycle.html", 2)) {
                ok = evalContainsWithFetch(*client, "fetch('/reroute-me.json').then((r) => r.text())", "user-agent", 2);
            }
        }
        checkCase("e2e_fetch_interception", *passed, *failed, "setRequestInterception: continue with URL override reroutes the fetch", ok);
    }

    if (shouldRunCase(case_filter, "setRequestInterception: cross-host URL override drops the original host's cookies")) {
        let ok = false;
        if (c := CdpClient.launch(alloc, port, dir) catch null) {
            let client = c;
            defer client.deinit();
            defer client.close();
            if (enableFetch(*client) && navWithFetch(*client, "https://ks.invalid/__fixtures/lifecycle.html", 2)) {
                const c_res = evalWithFetch(*client, "document.cookie = 'sess=ks-secret; path=/'", 2) catch "";
                if (c_res.len > 0) alloc.free(c_res);
                ok = evalContainsWithFetch(
                    *client,
                    "fetch('/reroute-me.json').then((r) => r.json()).then((b) => !(b && b.cookie ? String(b.cookie) : '').includes('ks-secret'))",
                    "\"value\":true",
                    2,
                );
            }
        }
        checkCase("e2e_fetch_interception", *passed, *failed, "setRequestInterception: cross-host URL override drops the original host's cookies", ok);
    }

    if (shouldRunCase(case_filter, "setRequestInterception: include-mode cross-host override is CORS-rejected")) {
        let ok = false;
        if (c := CdpClient.launch(alloc, port, dir) catch null) {
            let client = c;
            defer client.deinit();
            defer client.close();
            if (enableFetch(*client) && navWithFetch(*client, "https://ks.invalid/__fixtures/lifecycle.html", 3)) {
                const c_res = evalWithFetch(*client, "document.cookie = 'sess=ks-secret; path=/'", 3) catch "";
                if (c_res.len > 0) alloc.free(c_res);
                ok = evalContainsWithFetch(
                    *client,
                    "fetch('/reroute-me.json', { credentials: 'include' }).then(() => 'reached-page').catch((e) => 'blocked:' + e.name)",
                    "\"value\":\"blocked:TypeError\"",
                    3,
                );
            }
        }
        checkCase("e2e_fetch_interception", *passed, *failed, "setRequestInterception: include-mode cross-host override is CORS-rejected", ok);
    }

    if (shouldRunCase(case_filter, "setRequestInterception: cross-host URL override still demands a preflight")) {
        let ok = false;
        if (c := CdpClient.launch(alloc, port, dir) catch null) {
            let client = c;
            defer client.deinit();
            defer client.close();
            if (enableFetch(*client) && navWithFetch(*client, "https://ks.invalid/__fixtures/lifecycle.html", 2)) {
                ok = evalContainsWithFetch(
                    *client,
                    "fetch('/reroute-me.json', { method: 'PUT', headers: { 'x-probe': '1' } }).then(() => 'reached-origin').catch((e) => 'blocked:' + e.name)",
                    "\"value\":\"blocked:TypeError\"",
                    2,
                );
            }
        }
        checkCase("e2e_fetch_interception", *passed, *failed, "setRequestInterception: cross-host URL override still demands a preflight", ok);
    }

    if (shouldRunCase(case_filter, "setRequestInterception: cross-host override still withholds image bytes")) {
        let ok = false;
        if (c := CdpClient.launch(alloc, port, dir) catch null) {
            let client = c;
            defer client.deinit();
            defer client.close();
            if (enableFetch(*client)) {
                if (b := readRetainedImageCount(*client)) {
                    if (navWithFetch(*client, "https://ks.invalid/__fixtures/image-paint.html", 4)) {
                        const bridge_res = evalWithFetch(
                            *client,
                            "(function(){globalThis.__capsurf_fetch_interceptor=function(req){if(req&&req.url==='https://ks.invalid/__fixtures/solid-red.png'){return Promise.resolve({action:'continue',url:'https://ks-other.invalid/__fixtures/solid-red.png?ovr=1'});}return Promise.resolve({action:'continue'});};})()",
                            4,
                        ) catch "";
                        if (bridge_res.len > 0) alloc.free(bridge_res);
                        let tries: usize = 0;
                        while (tries < 100) : (tries += 1) {
                            if (evalContainsWithFetch(*client, "((document.getElementById('a')?.naturalWidth ?? 0) > 0)", "\"value\":true", 4)) break;
                            sleepMs(50);
                        }
                        const nat_res = evalWithFetch(*client, "document.getElementById('a')?.naturalWidth ?? -1", 4) catch "";
                        const nat_ok = std.mem.indexOf(u8, nat_res, "\"value\":8") != null;
                        if (nat_res.len > 0) alloc.free(nat_res);
                        const read_res = evalWithFetch(
                            *client,
                            "(async () => {" ++
                            "  const a = document.getElementById('a');" ++
                            "  const cv = document.createElement('canvas');" ++
                            "  cv.width = 8; cv.height = 8;" ++
                            "  document.body.appendChild(cv);" ++
                            "  const cx = cv.getContext('2d');" ++
                            "  let read = '';" ++
                            "  try {" ++
                            "    cx.drawImage(a, 0, 0);" ++
                            "    await new Promise((r) => setTimeout(r, 300));" ++
                            "    const d = cx.getImageData(4, 4, 1, 1).data;" ++
                            "    read = d[0] + ',' + d[1] + ',' + d[2] + ',' + d[3];" ++
                            "  } catch (e) {" ++
                            "    read = 'THREW:' + ((e && e.name) ? e.name : String(e));" ++
                            "  }" ++
                            "  return read;" ++
                            "})()",
                            4,
                        ) catch "";
                        const read_ok = read_res.len > 0 && std.mem.indexOf(u8, read_res, "255,0,0") == null && std.mem.indexOf(u8, read_res, "\"result\"") != null;
                        if (a := readRetainedImageCount(*client)) {
                            ok = (a - b == 2) && nat_ok && read_ok;
                        }
                        if (read_res.len > 0) alloc.free(read_res);
                    }
                }
            }
        }
        checkCase("e2e_fetch_interception", *passed, *failed, "setRequestInterception: cross-host override still withholds image bytes", ok);
    }

    if (shouldRunCase(case_filter, "setRequestInterception: non-matching requests pass through untouched")) {
        let ok = false;
        if (c := CdpClient.launch(alloc, port, dir) catch null) {
            let client = c;
            defer client.deinit();
            defer client.close();
            if (enableFetch(*client) && navWithFetch(*client, "https://ks.invalid/__fixtures/lifecycle.html", 5)) {
                ok = evalContainsWithFetch(*client, "location.href", "lifecycle.html", 5);
            }
        }
        checkCase("e2e_fetch_interception", *passed, *failed, "setRequestInterception: non-matching requests pass through untouched", ok);
    }

    std.debug.print("[e2e_fetch_interception] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
