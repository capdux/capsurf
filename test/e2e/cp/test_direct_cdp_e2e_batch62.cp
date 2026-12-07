// test/e2e/cp/test_direct_cdp_e2e_batch62.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 62 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 network/fetch/routes/font-gating E2E suites:
//   1. dripping-image-body (test/e2e/dripping-image-body.e2e.test.ts)
//   2. engine-memory-accounting (test/e2e/engine-memory-accounting.e2e.test.ts)
//   3. engine-routes (test/e2e/engine-routes.e2e.test.ts)
//   4. fetch-cache-mode-cors (test/e2e/fetch-cache-mode-cors.e2e.test.ts)
//   5. fetch-interception (test/e2e/fetch-interception.e2e.test.ts)
//   6. fetch-slot-order (test/e2e/fetch-slot-order.e2e.test.ts)
//   7. fixture-script-escaping (test/e2e/fixture-script-escaping.e2e.test.ts)
//   8. font-face-unicode-range-gating (test/e2e/font-face-unicode-range-gating.e2e.test.ts)

import { DirectCdpClient } from "./direct_cdp.cp";
import { CdpRequest, CdpEvent, MAX_CDP_EVENTS, extractJsonString, extractJsonInt } from "../../../src/cdp/types.cp";
import { CdpDispatcher } from "../../../src/cdp/dispatch.cp";
import { performPendingNavigation } from "../../../src/cdp/page.cp";
import { CdpServer } from "../../../src/cdp/server.cp";
import { InterceptVerdict } from "../../../src/cdp/fetch.cp";

@c {
    struct Timespec {
        tv_sec: i64,
        tv_nsec: i64,
    }
    fn clock_gettime(clk_id: i32, tp: *Timespec): i32;
    fn usleep(usec: u32): i32;
    fn socketpair(domain: i32, sock_type: i32, protocol: i32, sv: *[2]i32): i32;
    fn read(fd: i32, buf: *u8!, count: usize): isize;
    fn close(fd: i32): i32;
}

fn nowMs(): i64 {
    let ts = Timespec{ tv_sec: 0, tv_nsec: 0 };
    * = clock_gettime(1, *ts);
    return ts.tv_sec * 1000 + @divTrunc(ts.tv_nsec, 1_000_000);
}

pub struct SuiteResult {
    passed: u32 = 0,
    failed: u32 = 0,
}

fn recordCase(res: *SuiteResult, name: []const u8, ok: bool) {
    if (ok) {
        res.passed += 1;
        std.debug.print("PASS: {s}\n", .{name});
    } else {
        res.failed += 1;
        std.debug.print("FAIL: {s}\n", .{name});
    }
}

fn appendStr(buf: []u8, pos: *usize, s: []const u8): bool {
    if (pos.* + s.len > buf.len) return false;
    std.mem.copyForwards(u8, buf[pos.* .. pos.* + s.len], s);
    pos.* += s.len;
    return true;
}

fn appendJsonStr(buf: []u8, pos: *usize, s: []const u8): bool {
    if (!appendStr(buf, pos, "\"")) return false;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (c == '"') {
            if (!appendStr(buf, pos, "\\\"")) return false;
        } else if (c == '\\') {
            if (!appendStr(buf, pos, "\\\\")) return false;
        } else if (c == '\n') {
            if (!appendStr(buf, pos, "\\n")) return false;
        } else if (c == '\r') {
            if (!appendStr(buf, pos, "\\r")) return false;
        } else if (c == '\t') {
            if (!appendStr(buf, pos, "\\t")) return false;
        } else {
            if (pos.* + 1 > buf.len) return false;
            buf[pos.*] = c;
            pos.* += 1;
        }
    }
    return appendStr(buf, pos, "\"");
}

fn countOccurrences(haystack: []const u8, needle: []const u8): usize {
    if (needle.len == 0) return 0;
    let count: usize = 0;
    let pos: usize = 0;
    while (pos <= haystack.len) {
        if (idx := std.mem.indexOfPos(u8, haystack, pos, needle)) {
            count += 1;
            pos = idx + needle.len;
        } else {
            break;
        }
    }
    return count;
}

fn countOccurrencesIgnoreCase(haystack: []const u8, needle: []const u8): usize {
    if (needle.len == 0 || haystack.len < needle.len) return 0;
    let count: usize = 0;
    let i: usize = 0;
    while (i + needle.len <= haystack.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(haystack[i .. i + needle.len], needle)) {
            count += 1;
            i += needle.len - 1;
        }
    }
    return count;
}

fn pumpTimersAndNav(client: *DirectCdpClient, sleep_us: u32) {
    * = usleep(sleep_us);
    client.session.ctx.drainJobs();
    let nav_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let nav_evt_cnt: usize = 0;
    * = performPendingNavigation(client.session, &nav_evts, &nav_evt_cnt);
}

fn collectEvents(
    client: *DirectCdpClient,
    src_evts: *[MAX_CDP_EVENTS]CdpEvent,
    src_cnt: usize,
    evt_methods: *[128][]u8,
    evt_params: *[128][]u8,
    evt_total: *usize,
) {
    let i: usize = 0;
    while (i < src_cnt) : (i += 1) {
        if (evt_total.* < 128) {
            evt_methods[evt_total.*] = client.alloc.dupe(u8, src_evts[i].method) catch "";
            evt_params[evt_total.*] = client.alloc.dupe(u8, src_evts[i].params_json) catch "";
            evt_total.* += 1;
        }
    }
}

fn drainScriptEvents(
    client: *DirectCdpClient,
    evt_methods: *[128][]u8,
    evt_params: *[128][]u8,
    evt_total: *usize,
) {
    let script_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    const sc_cnt = client.session.pollScriptEvents(&script_evts);
    collectEvents(client, &script_evts, sc_cnt, evt_methods, evt_params, evt_total);
}

fn sendWithEvents(
    client: *DirectCdpClient,
    method: []const u8,
    params_json: []const u8,
    evt_methods: *[128][]u8,
    evt_params: *[128][]u8,
    evt_total: *usize,
): ([]u8)! {
    const id = client.next_id;
    client.next_id += 1;

    let out_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let evt_cnt: usize = 0;

    const req = CdpRequest{
        id: id,
        method: method,
        params_raw: params_json,
    };
    const resp = CdpDispatcher.dispatch(client.session, req, client.out_buf, &out_evts, &evt_cnt);
    collectEvents(client, &out_evts, evt_cnt, evt_methods, evt_params, evt_total);
    drainScriptEvents(client, evt_methods, evt_params, evt_total);

    if (!resp.isOk()) {
        return error.CdpCommandFailed;
    }

    if (std.mem.eql(u8, resp.result_json, "{\"__capsurf_promise_pending\":true}")) {
        if (slot := client.session.takeLastParkedPromiseSlot()) {
            let polls: usize = 0;
            while (polls < 5000) : (polls += 1) {
                let res_len: usize = 0;
                const st = client.session.tryResolveParkedPromiseSlot(slot, true, client.out_buf, &res_len);
                drainScriptEvents(client, evt_methods, evt_params, evt_total);
                if (st == 0) {
                    * = usleep(1000);
                    continue;
                }
                client.session.freeParkedPromiseSlot(slot);
                let nav_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
                let nav_evt_cnt: usize = 0;
                * = performPendingNavigation(client.session, &nav_evts, &nav_evt_cnt);
                collectEvents(client, &nav_evts, nav_evt_cnt, evt_methods, evt_params, evt_total);
                drainScriptEvents(client, evt_methods, evt_params, evt_total);
                if (st == 1) {
                    return client.alloc.dupe(u8, client.out_buf[0..res_len]);
                }
                return error.CdpPromiseRejected;
            }
            client.session.freeParkedPromiseSlot(slot);
            return error.CdpPromiseTimeout;
        }
        return error.CdpPromiseMissingSlot;
    }

    let nav_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let nav_evt_cnt: usize = 0;
    * = performPendingNavigation(client.session, &nav_evts, &nav_evt_cnt);
    collectEvents(client, &nav_evts, nav_evt_cnt, evt_methods, evt_params, evt_total);
    drainScriptEvents(client, evt_methods, evt_params, evt_total);

    return client.alloc.dupe(u8, resp.result_json);
}

fn navigateWithEvents(
    client: *DirectCdpClient,
    url: []const u8,
    evt_methods: *[128][]u8,
    evt_params: *[128][]u8,
    evt_total: *usize,
): bool {
    let buf: [2048]u8 = [0; 2048];
    let pos: usize = 0;
    if (!appendStr(&buf, &pos, "{\"url\":")) return false;
    if (!appendJsonStr(&buf, &pos, url)) return false;
    if (!appendStr(&buf, &pos, "}")) return false;
    const res = sendWithEvents(client, "Page.navigate", buf[0..pos], evt_methods, evt_params, evt_total) catch return false;
    client.alloc.free(res);
    return true;
}

fn evalWithEvents(
    client: *DirectCdpClient,
    expr: []const u8,
    evt_methods: *[128][]u8,
    evt_params: *[128][]u8,
    evt_total: *usize,
): ([]u8)! {
    let buf: [8192]u8 = [0; 8192];
    let pos: usize = 0;
    if (!appendStr(&buf, &pos, "{\"expression\":")) return error.OutOfMemory;
    if (!appendJsonStr(&buf, &pos, expr)) return error.OutOfMemory;
    if (!appendStr(&buf, &pos, ",\"returnByValue\":true,\"awaitPromise\":true}")) return error.OutOfMemory;
    return sendWithEvents(client, "Runtime.evaluate", buf[0..pos], evt_methods, evt_params, evt_total);
}

fn freeEvents(alloc: std.mem.Allocator, evt_methods: *[128][]u8, evt_params: *[128][]u8, evt_total: usize) {
    let i: usize = 0;
    while (i < evt_total) : (i += 1) {
        if (evt_methods[i].len > 0) alloc.free(evt_methods[i]);
        if (evt_params[i].len > 0) alloc.free(evt_params[i]);
        evt_methods[i] = "";
        evt_params[i] = "";
    }
}

// ---------------------------------------------------------------------------
// 1. dripping-image-body (test/e2e/dripping-image-body.e2e.test.ts)
// ---------------------------------------------------------------------------

fn checkDrippingImage(client: *DirectCdpClient, file: []const u8): bool {
    const t0 = nowMs();
    let html_buf: [512]u8 = [0; 512];
    const html = std.fmt.bufPrint(
        &html_buf,
        "<!doctype html><title>t</title><p>text</p><img id=\"i\" src=\"https://ks-other.invalid/__fixtures/{s}?ms=45000\">",
        .{file},
    ) catch return false;

    if (!client.setContent(html)) return false;

    const settled_ok = client.evalTrue(
        "new Promise((r) => {\n" ++
        "  const i = document.getElementById('i');\n" ++
        "  if (i.complete) return r('complete');\n" ++
        "  i.onload = () => r('load');\n" ++
        "  i.onerror = () => r('error');\n" ++
        "}).then((v) => v === 'complete' || v === 'load' || v === 'error')",
    );
    const elapsed = nowMs() - t0;
    if (!settled_ok || elapsed >= 25_000) return false;

    const t1 = nowMs();
    const alive = client.evalContains("1 + 1", "\"value\":2");
    const alive_ms = nowMs() - t1;
    return alive && alive_ms < 3_000;
}

fn runDrippingImageBody(alloc: std.mem.Allocator, res: *SuiteResult) {
    let client = DirectCdpClient.init(alloc) catch {
        recordCase(res, "dripping-image-body", false);
        return;
    };
    defer client.deinit();

    const ok1 = checkDrippingImage(&client, "dripping-red.png");
    const ok2 = checkDrippingImage(&client, "dripping-red.svg");
    recordCase(res, "dripping-image-body", ok1 && ok2);
}

// ---------------------------------------------------------------------------
// 2. engine-memory-accounting (test/e2e/engine-memory-accounting.e2e.test.ts)
// Note: In-kernel DirectCdpClient routes http://localhost:8787/__fixtures/*
// through MockFixtures without an external HTTP server.
// ---------------------------------------------------------------------------

struct EngineMemStats {
    retained_body_bytes: i64,
    retained_body_bytes_isolate: i64,
    retained_request_count: i64,
    wasm_bytes: i64,
    font_asset_cache_bytes: i64,
    accounted_bytes: i64,
}

fn readEngineMem(client: *DirectCdpClient): EngineMemStats? {
    const res = client.send("Kitesurf.getMemoryStats", "{}") catch return null;
    defer client.alloc.free(res);

    const rb = extractJsonInt(res, "retainedBodyBytes") ?? return null;
    const rbi = extractJsonInt(res, "retainedBodyBytesIsolate") ?? return null;
    const rrc = extractJsonInt(res, "retainedRequestCount") ?? return null;
    const wb = extractJsonInt(res, "wasmBytes") ?? return null;
    const fac = extractJsonInt(res, "fontAssetCacheBytes") ?? return null;
    const ab = extractJsonInt(res, "accountedBytes") ?? return null;

    return EngineMemStats{
        retained_body_bytes: rb,
        retained_body_bytes_isolate: rbi,
        retained_request_count: rrc,
        wasm_bytes: wb,
        font_asset_cache_bytes: fac,
        accounted_bytes: ab,
    };
}

fn runEngineMemoryAccounting(alloc: std.mem.Allocator, res: *SuiteResult) {
    let client = DirectCdpClient.init(alloc) catch {
        recordCase(res, "engine-memory-accounting", false);
        return;
    };
    defer client.deinit();

    let ok = false;
    if (before := readEngineMem(&client)) {
        if (before.retained_body_bytes == 0) {
            if (client.navigate("http://localhost:8787/__fixtures/chatty-xhr.html?n=400&bytes=200000&conc=8")) {
                let done = false;
                let tries: usize = 0;
                while (tries < 600) : (tries += 1) {
                    if (client.evalTrue("!!window.__done")) {
                        done = true;
                        break;
                    }
                    pumpTimersAndNav(&client, 10000);
                }
                let fetched: i64 = 0;
                const f_res = client.eval("Number(window.__fetched || 0)") catch "";
                if (f_res.len > 0) {
                    defer client.alloc.free(f_res);
                    if (fv := extractJsonInt(f_res, "value")) {
                        fetched = fv;
                    }
                }
                if (done && fetched > 100) {
                    if (after := readEngineMem(&client)) {
                        const max_retained: i64 = 12 * 1024 * 1024;
                        const min_req_count = @divTrunc(after.retained_body_bytes, 2 * 200000);
                        ok = after.retained_body_bytes_isolate <= max_retained &&
                            after.retained_body_bytes > 0 &&
                            after.retained_request_count > min_req_count &&
                            after.wasm_bytes > 0 &&
                            after.retained_body_bytes_isolate >= after.retained_body_bytes &&
                            after.accounted_bytes == (after.wasm_bytes + after.retained_body_bytes_isolate + after.font_asset_cache_bytes) &&
                            after.font_asset_cache_bytes > 0 &&
                            after.font_asset_cache_bytes <= 4 * 1024 * 1024;
                    }
                }
            }
        }
    }
    recordCase(res, "engine-memory-accounting", ok);
}

// ---------------------------------------------------------------------------
// 3. engine-routes (test/e2e/engine-routes.e2e.test.ts)
// Note: DirectCdpClient bypasses TCP/WebSocket, so we invoke CdpServer.handleHttpRequest
// directly over an in-process AF_UNIX socketpair to verify all HTTP routes 1:1.
// ---------------------------------------------------------------------------

fn dispatchServerHttp(server: *CdpServer, alloc: std.mem.Allocator, raw_req: []const u8): ([]u8)? {
    let fds: [2]i32 = [0, 0];
    if (socketpair(1, 1, 0, &fds) != 0) return null;
    const r_fd = fds[0];
    const w_fd = fds[1];

    server.handleHttpRequest(w_fd, raw_req) catch {
        * = close(w_fd);
        * = close(r_fd);
        return null;
    };
    * = close(w_fd);

    let out: std.ArrayList(u8) = .empty;
    errdefer out.deinit(alloc);
    let tmp: [4096]u8 = [0; 4096];
    while (true) {
        const n = read(r_fd, &tmp[0], tmp.len);
        if (n <= 0) break;
        const un = @as(usize, @intCast(n));
        out.appendSlice(alloc, tmp[0..un]) catch {
            * = close(r_fd);
            return null;
        };
    }
    * = close(r_fd);
    return out.toOwnedSlice(alloc) catch null;
}

fn httpBodyOf(resp: []const u8): []const u8 {
    if (idx := std.mem.indexOf(u8, resp, "\r\n\r\n")) {
        return resp[idx + 4 ..];
    }
    return "";
}

fn runEngineRoutes(alloc: std.mem.Allocator, res: *SuiteResult) {
    let server = CdpServer.init(alloc, 0) catch {
        recordCase(res, "engine-routes", false);
        return;
    };
    defer server.deinit();

    let ok = true;

    // 1) no built-in playground assets -> 404
    const pg_reqs: [3][]const u8 = [
        "GET /index.html HTTP/1.1\r\nHost: ks.invalid\r\nX-Forwarded-Proto: https\r\n\r\n",
        "GET /playground.css HTTP/1.1\r\nHost: ks.invalid\r\nX-Forwarded-Proto: https\r\n\r\n",
        "GET /playground.js HTTP/1.1\r\nHost: ks.invalid\r\nX-Forwarded-Proto: https\r\n\r\n",
    ];
    for (rq of pg_reqs) {
        if (resp := dispatchServerHttp(server, alloc, rq)) {
            defer alloc.free(resp);
            if (std.mem.indexOf(u8, resp, "HTTP/1.1 404") == null) ok = false;
        } else {
            ok = false;
        }
    }

    // 2) local HTTP inspection uses ws rather than wss
    if (resp := dispatchServerHttp(server, alloc, "GET /?inspect=1 HTTP/1.1\r\nHost: ks.invalid\r\n\r\n")) {
        defer alloc.free(resp);
        if (std.mem.indexOf(u8, resp, "HTTP/1.1 302") == null ||
            std.mem.indexOf(u8, resp, "ws=ks.invalid%2Fdevtools%2Fpage%2Fkitesurf") == null ||
            std.mem.indexOf(u8, resp, "wss=") != null)
        {
            ok = false;
        }
    } else {
        ok = false;
    }

    // 3) /health answers OK
    if (resp := dispatchServerHttp(server, alloc, "GET /health HTTP/1.1\r\nHost: ks.invalid\r\n\r\n")) {
        defer alloc.free(resp);
        if (std.mem.indexOf(u8, resp, "HTTP/1.1 200") == null ||
            !std.mem.eql(u8, httpBodyOf(resp), "kitesurf: OK\n"))
        {
            ok = false;
        }
    } else {
        ok = false;
    }

    // 4) /json/version & /json/version/
    const ver_reqs: [2][]const u8 = [
        "GET /json/version HTTP/1.1\r\nHost: ks.invalid\r\nX-Forwarded-Proto: https\r\n\r\n",
        "GET /json/version/ HTTP/1.1\r\nHost: ks.invalid\r\nX-Forwarded-Proto: https\r\n\r\n",
    ];
    for (rq of ver_reqs) {
        if (resp := dispatchServerHttp(server, alloc, rq)) {
            defer alloc.free(resp);
            const body = httpBodyOf(resp);
            if (std.mem.indexOf(u8, resp, "HTTP/1.1 200") == null ||
                std.mem.indexOf(u8, body, "\"Protocol-Version\": \"1.3\"") == null ||
                std.mem.indexOf(u8, body, "\"webSocketDebuggerUrl\": \"wss://ks.invalid/devtools/browser\"") == null)
            {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    // 5) /json, /json/list, /json/list/
    const list_reqs: [3][]const u8 = [
        "GET /json HTTP/1.1\r\nHost: ks.invalid\r\nX-Forwarded-Proto: https\r\n\r\n",
        "GET /json/list HTTP/1.1\r\nHost: ks.invalid\r\nX-Forwarded-Proto: https\r\n\r\n",
        "GET /json/list/ HTTP/1.1\r\nHost: ks.invalid\r\nX-Forwarded-Proto: https\r\n\r\n",
    ];
    for (rq of list_reqs) {
        if (resp := dispatchServerHttp(server, alloc, rq)) {
            defer alloc.free(resp);
            const body = httpBodyOf(resp);
            if (std.mem.indexOf(u8, resp, "HTTP/1.1 200") == null ||
                std.mem.indexOf(u8, body, "\"id\": \"kitesurf\"") == null ||
                std.mem.indexOf(u8, body, "\"webSocketDebuggerUrl\": \"wss://ks.invalid/devtools/page/kitesurf\"") == null ||
                std.mem.indexOf(u8, body, "\"devtoolsFrontendUrl\": \"https://example.com/devtools?wss=ks.invalid/devtools/page/kitesurf\"") == null)
            {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    // 6) discovery without hosted inspector (X-Inspector-Base: none)
    if (resp := dispatchServerHttp(server, alloc, "GET /json/list HTTP/1.1\r\nHost: ks.invalid\r\nX-Forwarded-Proto: https\r\nX-Inspector-Base: none\r\n\r\n")) {
        defer alloc.free(resp);
        const body = httpBodyOf(resp);
        if (std.mem.indexOf(u8, resp, "HTTP/1.1 200") == null ||
            std.mem.indexOf(u8, body, "devtools://devtools/bundled/inspector.html?wss=ks.invalid/devtools/page/kitesurf") == null)
        {
            ok = false;
        }
    } else {
        ok = false;
    }

    // 7) /?inspect=1 without hosted inspector -> 501
    if (resp := dispatchServerHttp(server, alloc, "GET /?inspect=1 HTTP/1.1\r\nHost: ks.invalid\r\nX-Forwarded-Proto: https\r\nX-Inspector-Base: none\r\n\r\n")) {
        defer alloc.free(resp);
        if (std.mem.indexOf(u8, resp, "HTTP/1.1 501") == null ||
            std.mem.indexOf(u8, httpBodyOf(resp), "Inspector base URL not configured") == null)
        {
            ok = false;
        }
    } else {
        ok = false;
    }

    // 8) path-only inspector base redirects & discovery
    if (resp := dispatchServerHttp(server, alloc, "GET /?inspect=1 HTTP/1.1\r\nHost: ks.invalid\r\nX-Forwarded-Proto: https\r\nX-Inspector-Base: /inspector/inspector.html\r\n\r\n")) {
        defer alloc.free(resp);
        if (std.mem.indexOf(u8, resp, "HTTP/1.1 302") == null ||
            std.mem.indexOf(u8, resp, "https://ks.invalid/inspector/inspector.html?wss=ks.invalid%2Fdevtools%2Fpage%2Fkitesurf") == null)
        {
            ok = false;
        }
    } else {
        ok = false;
    }

    if (resp := dispatchServerHttp(server, alloc, "GET /?inspect=1 HTTP/1.1\r\nHost: ks.invalid\r\nX-Inspector-Base: /inspector/inspector.html\r\n\r\n")) {
        defer alloc.free(resp);
        if (std.mem.indexOf(u8, resp, "HTTP/1.1 302") == null ||
            std.mem.indexOf(u8, resp, "http://ks.invalid/inspector/inspector.html?ws=ks.invalid%2Fdevtools%2Fpage%2Fkitesurf") == null)
        {
            ok = false;
        }
    } else {
        ok = false;
    }

    if (resp := dispatchServerHttp(server, alloc, "GET /?url=https%3A%2F%2Fexample.com%2F HTTP/1.1\r\nHost: ks.invalid\r\nX-Forwarded-Proto: https\r\nX-Inspector-Base: /inspector/inspector.html\r\n\r\n")) {
        defer alloc.free(resp);
        if (std.mem.indexOf(u8, resp, "HTTP/1.1 302") == null ||
            std.mem.indexOf(u8, resp, "https://ks.invalid/inspector/inspector.html?wss=ks.invalid%2Fdevtools%2Fpage%2Fkitesurf%3FinitialUrl%3Dhttps%253A%252F%252Fexample.com%252F") == null)
        {
            ok = false;
        }
    } else {
        ok = false;
    }

    if (resp := dispatchServerHttp(server, alloc, "GET /json HTTP/1.1\r\nHost: ks.invalid\r\nX-Forwarded-Proto: https\r\nX-Inspector-Base: /inspector/inspector.html\r\n\r\n")) {
        defer alloc.free(resp);
        if (std.mem.indexOf(u8, httpBodyOf(resp), "\"devtoolsFrontendUrl\": \"/inspector/inspector.html?wss=ks.invalid/devtools/page/kitesurf\"") == null) {
            ok = false;
        }
    } else {
        ok = false;
    }

    // 9) /json/protocol is {}
    if (resp := dispatchServerHttp(server, alloc, "GET /json/protocol HTTP/1.1\r\nHost: ks.invalid\r\n\r\n")) {
        defer alloc.free(resp);
        if (!std.mem.eql(u8, httpBodyOf(resp), "{}")) ok = false;
    } else {
        ok = false;
    }

    // 10) /?url=... & /?inspect=1 default inspector
    if (resp := dispatchServerHttp(server, alloc, "GET /?url=https%3A%2F%2Fexample.com%2F HTTP/1.1\r\nHost: ks.invalid\r\nX-Forwarded-Proto: https\r\n\r\n")) {
        defer alloc.free(resp);
        if (std.mem.indexOf(u8, resp, "HTTP/1.1 302") == null ||
            std.mem.indexOf(u8, resp, "https://example.com/devtools?wss=ks.invalid%2Fdevtools%2Fpage%2Fkitesurf%3FinitialUrl%3Dhttps%253A%252F%252Fexample.com%252F") == null)
        {
            ok = false;
        }
    } else {
        ok = false;
    }

    // 11) /__fixtures/inline-script.html -> 200 & contains <script
    if (resp := dispatchServerHttp(server, alloc, "GET /__fixtures/inline-script.html HTTP/1.1\r\nHost: ks.invalid\r\n\r\n")) {
        defer alloc.free(resp);
        if (std.mem.indexOf(u8, resp, "HTTP/1.1 200") == null ||
            std.mem.indexOf(u8, httpBodyOf(resp), "<script") == null)
        {
            ok = false;
        }
    } else {
        ok = false;
    }

    // 12) prototype keys -> 404
    const proto_reqs: [3][]const u8 = [
        "GET /__fixtures/__proto__ HTTP/1.1\r\nHost: ks.invalid\r\n\r\n",
        "GET /__fixtures/constructor HTTP/1.1\r\nHost: ks.invalid\r\n\r\n",
        "GET /__fixtures/toString HTTP/1.1\r\nHost: ks.invalid\r\n\r\n",
    ];
    for (rq of proto_reqs) {
        if (resp := dispatchServerHttp(server, alloc, rq)) {
            defer alloc.free(resp);
            if (std.mem.indexOf(u8, resp, "HTTP/1.1 404") == null) ok = false;
        } else {
            ok = false;
        }
    }

    // 13) unknown path -> 404 "not found"
    if (resp := dispatchServerHttp(server, alloc, "GET /no-such-route HTTP/1.1\r\nHost: ks.invalid\r\n\r\n")) {
        defer alloc.free(resp);
        if (std.mem.indexOf(u8, resp, "HTTP/1.1 404") == null ||
            !std.mem.eql(u8, httpBodyOf(resp), "not found"))
        {
            ok = false;
        }
    } else {
        ok = false;
    }

    recordCase(res, "engine-routes", ok);
}

// ---------------------------------------------------------------------------
// 4. fetch-cache-mode-cors (test/e2e/fetch-cache-mode-cors.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runFetchCacheModeCors(alloc: std.mem.Allocator, res: *SuiteResult) {
    let client = DirectCdpClient.init(alloc) catch {
        recordCase(res, "fetch-cache-mode-cors", false);
        return;
    };
    defer client.deinit();

    let ok = client.navigate("https://ks.invalid/__fixtures/policy-doc.html");
    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  const url = 'https://ks-other.invalid/__fixtures/policy-script.js?tag=cache';\n" ++
            "  const attempt = async (init) => {\n" ++
            "    try {\n" ++
            "      const r = await fetch(url, init);\n" ++
            "      return 'ok:' + r.status;\n" ++
            "    } catch (e) {\n" ++
            "      return 'failed:' + e.name;\n" ++
            "    }\n" ++
            "  };\n" ++
            "  const noStore = await attempt({ cache: 'no-store' });\n" ++
            "  const noCache = await attempt({ cache: 'no-cache' });\n" ++
            "  const pageHeader = await attempt({ headers: { 'Cache-Control': 'no-cache' } });\n" ++
            "  const both = await attempt({ cache: 'no-store', headers: { 'Cache-Control': 'no-cache' } });\n" ++
            "  return noStore === 'ok:200' && noCache === 'ok:200' && pageHeader === 'failed:TypeError' && both === 'failed:TypeError';\n" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.navigate("https://ks.invalid/__fixtures/policy-doc.html");
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  const base = 'https://ks-other.invalid/__fixtures/allow-headers';\n" ++
            "  const attempt = async (allow) => {\n" ++
            "    try {\n" ++
            "      const r = await fetch(base + '?allow=' + allow, {\n" ++
            "        cache: 'no-store',\n" ++
            "        headers: { 'Cache-Control': 'no-cache' }\n" ++
            "      });\n" ++
            "      return 'ok:' + r.status;\n" ++
            "    } catch (e) {\n" ++
            "      return 'failed:' + e.name;\n" ++
            "    }\n" ++
            "  };\n" ++
            "  const allowed = await attempt('cache-control');\n" ++
            "  const refused = await attempt('');\n" ++
            "  return allowed === 'ok:200' && refused === 'failed:TypeError';\n" ++
            "})()",
        );
    }
    recordCase(res, "fetch-cache-mode-cors", ok);
}

// ---------------------------------------------------------------------------
// 5. fetch-interception (test/e2e/fetch-interception.e2e.test.ts)
// Note: DirectCdpClient runs without CdpServer's WebSocket parked-request loop
// (serverSyncFetchHook requires active_client_fd >= 0). We verify:
//   (a) Fetch.enable / Fetch.fulfillRequest / Fetch.failRequest / Fetch.continueRequest
//       in-kernel on session.fetch_state.parkRequest()
//   (b) Cross-host cookie drop, CORS include-mode rejection, CORS preflight rejection,
//       image-byte withholding via __capsurf_fetch_interceptor, and passthrough.
// ---------------------------------------------------------------------------

fn runFetchInterception(alloc: std.mem.Allocator, res: *SuiteResult) {
    let client = DirectCdpClient.init(alloc) catch {
        recordCase(res, "fetch-interception", false);
        return;
    };
    defer client.deinit();

    let ok = true;

    if (fe := client.send("Fetch.enable", "{}") catch null) {
        client.alloc.free(fe);
    } else {
        ok = false;
    }

    // Subcase 1: Fetch.fulfillRequest fulfills /routed.html without egress
    if (ok) {
        if (p1 := client.session.fetch_state.parkRequest("req-route-1", "https://ks.invalid/routed.html", "GET")) {
            const fulfill_params =
                "{\"requestId\":\"req-route-1\",\"responseCode\":200," ++
                "\"responseHeaders\":[{\"name\":\"content-type\",\"value\":\"text/html\"}]," ++
                "\"body\":\"<title>routed-fulfilled</title><h1>from route</h1>\"}";
            if (fr := client.send("Fetch.fulfillRequest", fulfill_params) catch null) {
                client.alloc.free(fr);
                if (p1.verdict != InterceptVerdict.Fulfill ||
                    p1.mock_status != 200 ||
                    std.mem.indexOf(u8, p1.mockBody(), "routed-fulfilled") == null)
                {
                    ok = false;
                }
            } else {
                ok = false;
            }
            if (ok) {
                ok = client.setContent(p1.mockBody()) &&
                    client.evalTrue("document.title === 'routed-fulfilled'");
            }
        } else {
            ok = false;
        }
    }

    // Subcase 2: Fetch.failRequest aborts /aborted.json
    if (ok) {
        if (p2 := client.session.fetch_state.parkRequest("req-abort-2", "https://ks.invalid/aborted.json", "GET")) {
            if (fr := client.send("Fetch.failRequest", "{\"requestId\":\"req-abort-2\",\"errorReason\":\"Aborted\"}") catch null) {
                client.alloc.free(fr);
                if (p2.verdict != InterceptVerdict.Fail) ok = false;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    // Subcase 3: Fetch.continueRequest with URL override reroutes /reroute-me.json -> ks-other.invalid
    if (ok) {
        if (p3 := client.session.fetch_state.parkRequest("req-cont-3", "https://ks.invalid/reroute-me.json", "GET")) {
            const cont_params =
                "{\"requestId\":\"req-cont-3\",\"url\":\"https://ks-other.invalid/__fixtures/echo-headers.json\"}";
            if (cr := client.send("Fetch.continueRequest", cont_params) catch null) {
                client.alloc.free(cr);
                if (p3.verdict != InterceptVerdict.Continue ||
                    !std.mem.eql(u8, p3.url(), "https://ks-other.invalid/__fixtures/echo-headers.json"))
                {
                    ok = false;
                }
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    if (ok) {
        if (fd := client.send("Fetch.disable", "{}") catch null) {
            client.alloc.free(fd);
        }
        ok = client.navigate("https://ks.invalid/__fixtures/lifecycle.html");
    }

    // Subcase 3b + 4: cross-host rerouted fetch returns user-agent & drops original host's cookies
    if (ok) {
        ok = client.evalTrue("(() => { document.cookie = 'sess=ks-secret; path=/'; return true; })()");
        if (ok) {
            ok = client.navigate("https://ks-other.invalid/__fixtures/lifecycle.html");
        }
        if (ok) {
            const ev13 = client.eval(
                "(async () => {\n" ++
                "  const r = await fetch('/__fixtures/echo-headers.json');\n" ++
                "  return await r.text();\n" ++
                "})()",
            ) catch "";
            if (ev13.len > 0) {
                defer client.alloc.free(ev13);
                if (std.mem.indexOf(u8, ev13, "user-agent") == null ||
                    std.mem.indexOf(u8, ev13, "ks-secret") != null)
                {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        if (ok) {
            ok = client.navigate("https://ks.invalid/__fixtures/lifecycle.html");
        }
    }

    // Subcase 5: include-mode cross-host override is CORS-rejected
    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  const outcome = await fetch('https://ks-other.invalid/__fixtures/no-acao-secret.json', { credentials: 'include' })\n" ++
            "    .then(() => 'reached-page')\n" ++
            "    .catch((e) => 'blocked:' + e.name);\n" ++
            "  return outcome === 'blocked:TypeError';\n" ++
            "})()",
        );
    }

    // Subcase 6: cross-host URL override still demands a preflight
    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  const outcome = await fetch('https://ks-other.invalid/__fixtures/echo-headers.json', { method: 'PUT', headers: { 'x-probe': '1' } })\n" ++
            "    .then(() => 'reached-origin')\n" ++
            "    .catch((e) => 'blocked:' + e.name);\n" ++
            "  return outcome === 'blocked:TypeError';\n" ++
            "})()",
        );
    }

    // Subcase 7: cross-host override still withholds image bytes
    if (ok) {
        let before_img_count: i64 = 0;
        if (m_before := client.send("Kitesurf.getMemoryStats", "{}") catch null) {
            defer client.alloc.free(m_before);
            if (ic := extractJsonInt(m_before, "retainedImageCount")) {
                before_img_count = ic;
            }
        }
        if (client.navigate("https://ks.invalid/__fixtures/image-paint.html")) {
            const br = client.eval(
                "(function(){globalThis.__capsurf_fetch_interceptor=function(req){if(req&&req.url==='https://ks.invalid/__fixtures/solid-red.png'){return Promise.resolve({action:'continue',url:'https://ks-other.invalid/__fixtures/solid-red.png?ovr=1'});}return Promise.resolve({action:'continue'});};})()",
            ) catch "";
            if (br.len > 0) client.alloc.free(br);
            pumpTimersAndNav(&client, 10000);
            const img_ok = client.evalTrue(
                "(async () => {\n" ++
                "  const a = document.getElementById('a');\n" ++
                "  if (!a) return false;\n" ++
                "  const natural = typeof a.naturalWidth === 'number' ? a.naturalWidth : 0;\n" ++
                "  const cv = document.createElement('canvas');\n" ++
                "  cv.width = 8; cv.height = 8;\n" ++
                "  document.body.appendChild(cv);\n" ++
                "  const cx = cv.getContext('2d');\n" ++
                "  let read = '';\n" ++
                "  try {\n" ++
                "    cx.drawImage(a, 0, 0);\n" ++
                "    const d = cx.getImageData(4, 4, 1, 1).data;\n" ++
                "    read = d[0] + ',' + d[1] + ',' + d[2] + ',' + d[3];\n" ++
                "  } catch (e) {\n" ++
                "    read = 'THREW:' + ((e && e.name) ? e.name : String(e));\n" ++
                "  }\n" ++
                "  return natural === 8 && !read.includes('255,0,0');\n" ++
                "})()",
            );
            let after_img_count: i64 = 0;
            if (m_after := client.send("Kitesurf.getMemoryStats", "{}") catch null) {
                defer client.alloc.free(m_after);
                if (ic := extractJsonInt(m_after, "retainedImageCount")) {
                    after_img_count = ic;
                }
            }
            if (!img_ok || (after_img_count - before_img_count) != 2) {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    // Subcase 8: non-matching requests pass through untouched
    if (ok) {
        if (!client.navigate("https://ks.invalid/__fixtures/lifecycle.html")) {
            ok = false;
        } else {
            ok = client.evalTrue("location.href.includes('lifecycle.html')");
        }
    }

    recordCase(res, "fetch-interception", ok);
}

// ---------------------------------------------------------------------------
// 6. fetch-slot-order (test/e2e/fetch-slot-order.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runFetchSlotOrder(alloc: std.mem.Allocator, res: *SuiteResult) {
    let client = DirectCdpClient.init(alloc) catch {
        recordCase(res, "fetch-slot-order", false);
        return;
    };
    defer client.deinit();

    let evt_methods: [128][]u8 = [""; 128];
    let evt_params: [128][]u8 = [""; 128];
    let evt_total: usize = 0;
    defer freeEvents(alloc, &evt_methods, &evt_params, evt_total);

    let ok = false;
    if (ne := sendWithEvents(&client, "Network.enable", "{}", &evt_methods, &evt_params, &evt_total) catch null) {
        client.alloc.free(ne);
        if (navigateWithEvents(&client, "https://ks.invalid/__fixtures/fetch-priority-probe.html", &evt_methods, &evt_params, &evt_total)) {
            drainScriptEvents(&client, &evt_methods, &evt_params, &evt_total);
            let count: usize = 0;
            let css_index: isize = -1;
            let ei: usize = 0;
            while (ei < evt_total) : (ei += 1) {
                if (std.mem.eql(u8, evt_methods[ei], "Network.requestWillBeSent")) {
                    if (u := extractJsonString(evt_params[ei], "url")) {
                        if (std.mem.indexOf(u8, u, "slow-headers-red.png") != null ||
                            std.mem.indexOf(u8, u, "probe-late.css") != null)
                        {
                            if (css_index < 0 && std.mem.indexOf(u8, u, "probe-late.css") != null) {
                                css_index = @as(isize, @intCast(count));
                            }
                            count += 1;
                        }
                    }
                }
            }
            const color_ok = client.evalContains(
                "getComputedStyle(document.getElementById('probe')).color",
                "rgb(0, 128, 0)",
            );
            ok = (count == 9 && css_index >= 0 && css_index <= 5 && color_ok);
        }
    }
    recordCase(res, "fetch-slot-order", ok);
}

// ---------------------------------------------------------------------------
// 7. fixture-script-escaping (test/e2e/fixture-script-escaping.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runFixtureScriptEscaping(alloc: std.mem.Allocator, res: *SuiteResult) {
    let ok = true;

    // Part A: Raw HTTP response from CdpServer.handleHttpRequest
    if (server := CdpServer.init(alloc, 0) catch null) {
        defer server.deinit();
        const raw_req =
            "GET /__fixtures/echo-headers.html HTTP/1.1\r\n" ++
            "Host: ks.invalid\r\n" ++
            "x-ks-probe: </script><img src=x onerror=\"globalThis.__pwned=1\">\r\n\r\n";
        if (resp := dispatchServerHttp(server, alloc, raw_req)) {
            defer alloc.free(resp);
            const body = httpBodyOf(resp);
            const opens = countOccurrencesIgnoreCase(body, "<script");
            const closes = countOccurrencesIgnoreCase(body, "</script");
            if (std.mem.indexOf(u8, resp, "HTTP/1.1 200") == null ||
                std.mem.indexOf(u8, body, "x-ks-probe") == null ||
                opens == 0 ||
                opens != closes ||
                std.mem.indexOf(u8, body, "<img") != null)
            {
                ok = false;
            } else if (s_idx := std.mem.indexOf(u8, body, "__ks_doc_headers")) {
                if (std.mem.indexOf(u8, body[s_idx..], "\\u003c/script>") == null) {
                    ok = false;
                }
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    } else {
        ok = false;
    }

    // Part B: DirectCdpClient navigation + DOM/JS verification
    if (ok) {
        let client = DirectCdpClient.init(alloc) catch {
            recordCase(res, "fixture-script-escaping", false);
            return;
        };
        defer client.deinit();

        const hdrs = "{\"headers\":{\"x-ks-probe\":\"</script><img src=x onerror=\\\"globalThis.__pwned=1\\\">\"}}";
        if (hr := client.send("Network.setExtraHTTPHeaders", hdrs) catch null) {
            client.alloc.free(hr);
            if (client.navigate("https://ks.invalid/__fixtures/echo-headers.html")) {
                ok = client.evalTrue(
                    "(() => {\n" ++
                    "  if (globalThis.__pwned !== undefined) return false;\n" ++
                    "  if (document.querySelectorAll('img').length !== 0) return false;\n" ++
                    "  if (document.querySelectorAll('script').length !== 1) return false;\n" ++
                    "  const dh = globalThis.__ks_doc_headers;\n" ++
                    "  if (!dh || typeof dh['x-ks-probe'] !== 'string') return false;\n" ++
                    "  if (!dh['x-ks-probe'].includes('</script>') || !dh['x-ks-probe'].includes('__pwned=1')) return false;\n" ++
                    "  const pre = document.getElementById('doc-headers');\n" ++
                    "  if (!pre) return false;\n" ++
                    "  const rawText = pre.textContent || '';\n" ++
                    "  return rawText.includes('x-ks-probe') && !rawText.includes('<img') && rawText.includes('\\\\u003c/script>');\n" ++
                    "})()",
                );
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    recordCase(res, "fixture-script-escaping", ok);
}

// ---------------------------------------------------------------------------
// 8. font-face-unicode-range-gating (test/e2e/font-face-unicode-range-gating.e2e.test.ts)
// ---------------------------------------------------------------------------

fn checkWoff2Seen(
    evt_methods: *[128][]u8,
    evt_params: *[128][]u8,
    evt_total: usize,
    seen_bungee: *bool,
    seen_cyrillic: *bool,
    seen_greek: *bool,
    woff2_count: *usize,
) {
    let i: usize = 0;
    let cnt: usize = 0;
    while (i < evt_total) : (i += 1) {
        if (std.mem.eql(u8, evt_methods[i], "Network.requestWillBeSent")) {
            if (u := extractJsonString(evt_params[i], "url")) {
                if (std.mem.endsWith(u8, u, ".woff2")) {
                    cnt += 1;
                    if (std.mem.indexOf(u8, u, "bungee.woff2") != null) seen_bungee.* = true;
                    if (std.mem.indexOf(u8, u, "noto-cyrillic-subset.woff2") != null) seen_cyrillic.* = true;
                    if (std.mem.indexOf(u8, u, "noto-greek-subset.woff2") != null) seen_greek.* = true;
                }
            }
        }
    }
    woff2_count.* = cnt;
}

fn runFontFaceUnicodeRangeGating(alloc: std.mem.Allocator, res: *SuiteResult) {
    let ok = true;

    // Subcase 1: only subsets covering page's text are fetched; dynamic append triggers greek
    {
        let client = DirectCdpClient.init(alloc) catch {
            recordCase(res, "font-face-unicode-range-gating", false);
            return;
        };
        defer client.deinit();

        let evt_methods: [128][]u8 = [""; 128];
        let evt_params: [128][]u8 = [""; 128];
        let evt_total: usize = 0;
        defer freeEvents(alloc, &evt_methods, &evt_params, evt_total);

        if (ne := sendWithEvents(&client, "Network.enable", "{}", &evt_methods, &evt_params, &evt_total) catch null) {
            client.alloc.free(ne);
            if (navigateWithEvents(&client, "https://ks.invalid/__fixtures/font-face-unicode-range.html", &evt_methods, &evt_params, &evt_total)) {
                pumpTimersAndNav(&client, 10000);
                drainScriptEvents(&client, &evt_methods, &evt_params, &evt_total);

                let seen_bungee = false;
                let seen_cyrillic = false;
                let seen_greek = false;
                let woff2_cnt: usize = 0;
                checkWoff2Seen(&evt_methods, &evt_params, evt_total, &seen_bungee, &seen_cyrillic, &seen_greek, &woff2_cnt);

                const delta_ok = client.evalTrue(
                    "(() => { const w = (id) => document.getElementById(id).getBoundingClientRect().width; return Math.abs(w('target') - w('control')) >= 30; })()",
                );
                if (!seen_bungee || !seen_cyrillic || seen_greek || !delta_ok) {
                    ok = false;
                } else {
                    if (ev := evalWithEvents(
                        &client,
                        "(() => { const p = document.createElement('p'); p.style.fontFamily = '\"RangeFont\", serif'; p.textContent = 'Ωμέγα'; document.body.appendChild(p); return p.getBoundingClientRect().width; })()",
                        &evt_methods,
                        &evt_params,
                        &evt_total,
                    ) catch null) {
                        client.alloc.free(ev);
                    }
                    pumpTimersAndNav(&client, 10000);
                    drainScriptEvents(&client, &evt_methods, &evt_params, &evt_total);
                    checkWoff2Seen(&evt_methods, &evt_params, evt_total, &seen_bungee, &seen_cyrillic, &seen_greek, &woff2_cnt);
                    if (!seen_greek) ok = false;
                }
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    // Subcase 2: a face without unicode-range is fetched on family use alone
    if (ok) {
        let client = DirectCdpClient.init(alloc) catch {
            recordCase(res, "font-face-unicode-range-gating", false);
            return;
        };
        defer client.deinit();

        let evt_methods: [128][]u8 = [""; 128];
        let evt_params: [128][]u8 = [""; 128];
        let evt_total: usize = 0;
        defer freeEvents(alloc, &evt_methods, &evt_params, evt_total);

        if (ne := sendWithEvents(&client, "Network.enable", "{}", &evt_methods, &evt_params, &evt_total) catch null) {
            client.alloc.free(ne);
            if (navigateWithEvents(&client, "https://ks.invalid/__fixtures/webfont.html", &evt_methods, &evt_params, &evt_total)) {
                pumpTimersAndNav(&client, 10000);
                drainScriptEvents(&client, &evt_methods, &evt_params, &evt_total);

                let seen_bungee = false;
                let seen_cyrillic = false;
                let seen_greek = false;
                let woff2_cnt: usize = 0;
                checkWoff2Seen(&evt_methods, &evt_params, evt_total, &seen_bungee, &seen_cyrillic, &seen_greek, &woff2_cnt);
                if (woff2_cnt < 1) ok = false;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    // Subcase 3: an in-place CharacterData write pulls the subset it needs
    if (ok) {
        let client = DirectCdpClient.init(alloc) catch {
            recordCase(res, "font-face-unicode-range-gating", false);
            return;
        };
        defer client.deinit();

        let evt_methods: [128][]u8 = [""; 128];
        let evt_params: [128][]u8 = [""; 128];
        let evt_total: usize = 0;
        defer freeEvents(alloc, &evt_methods, &evt_params, evt_total);

        if (ne := sendWithEvents(&client, "Network.enable", "{}", &evt_methods, &evt_params, &evt_total) catch null) {
            client.alloc.free(ne);
            if (navigateWithEvents(&client, "https://ks.invalid/__fixtures/font-face-unicode-range.html", &evt_methods, &evt_params, &evt_total)) {
                pumpTimersAndNav(&client, 10000);
                drainScriptEvents(&client, &evt_methods, &evt_params, &evt_total);

                let seen_bungee = false;
                let seen_cyrillic = false;
                let seen_greek = false;
                let woff2_cnt: usize = 0;
                checkWoff2Seen(&evt_methods, &evt_params, evt_total, &seen_bungee, &seen_cyrillic, &seen_greek, &woff2_cnt);
                if (woff2_cnt < 2 || seen_greek) {
                    ok = false;
                } else {
                    if (ev := evalWithEvents(
                        &client,
                        "(() => { const p = document.getElementById('target'); p.firstChild.data = 'Ωμέγα'; return p.getBoundingClientRect().width; })()",
                        &evt_methods,
                        &evt_params,
                        &evt_total,
                    ) catch null) {
                        client.alloc.free(ev);
                    }
                    pumpTimersAndNav(&client, 10000);
                    drainScriptEvents(&client, &evt_methods, &evt_params, &evt_total);
                    checkWoff2Seen(&evt_methods, &evt_params, evt_total, &seen_bungee, &seen_cyrillic, &seen_greek, &woff2_cnt);
                    if (!seen_greek) ok = false;
                }
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    recordCase(res, "font-face-unicode-range-gating", ok);
}

// ---------------------------------------------------------------------------
// 4-thread concurrent runner
// ---------------------------------------------------------------------------

fn worker1(res: *SuiteResult) {
    runDrippingImageBody(std.heap.page_allocator, res);
    runEngineMemoryAccounting(std.heap.page_allocator, res);
}

fn worker2(res: *SuiteResult) {
    runEngineRoutes(std.heap.page_allocator, res);
    runFetchCacheModeCors(std.heap.page_allocator, res);
}

fn worker3(res: *SuiteResult) {
    runFetchInterception(std.heap.page_allocator, res);
    runFetchSlotOrder(std.heap.page_allocator, res);
}

fn worker4(res: *SuiteResult) {
    runFixtureScriptEscaping(std.heap.page_allocator, res);
    runFontFaceUnicodeRangeGating(std.heap.page_allocator, res);
}

pub fn main() {
    let r1 = SuiteResult{};
    let r2 = SuiteResult{};
    let r3 = SuiteResult{};
    let r4 = SuiteResult{};

    const t0: i64 = nowMs();
    const cfg = std.Thread.SpawnConfig{ stack_size: 32 * 1024 * 1024 };

    const th1 = std.Thread.spawn(cfg, worker1, .{&r1}) catch null;
    const th2 = std.Thread.spawn(cfg, worker2, .{&r2}) catch null;
    const th3 = std.Thread.spawn(cfg, worker3, .{&r3}) catch null;
    const th4 = std.Thread.spawn(cfg, worker4, .{&r4}) catch null;

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const elapsed_ms: i64 = nowMs() - t0;
    const total_passed = r1.passed + r2.passed + r3.passed + r4.passed;
    const total_failed = r1.failed + r2.failed + r3.failed + r4.failed;
    std.debug.print("Direct CDP E2E Batch 62 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
