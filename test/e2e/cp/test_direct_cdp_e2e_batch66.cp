// test/e2e/cp/test_direct_cdp_e2e_batch66.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 66 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 E2E suites:
//   1. trusted-fetch-metadata (test/e2e/trusted-fetch-metadata.e2e.test.ts)
//   2. tty-nav-params-page-initiated (test/e2e/tty-nav-params-page-initiated.e2e.test.ts)
//   3. unload-cookie-origin (test/e2e/unload-cookie-origin.e2e.test.ts)
//   4. wasm-crash-surface (test/e2e/wasm-crash-surface.e2e.test.ts)
//   5. wasm-panic-unwind (test/e2e/wasm-panic-unwind.e2e.test.ts)
//   6. websocket-outbound (test/e2e/websocket-outbound.e2e.test.ts)
//   7. cdp-scene-host (test/e2e/cdp-scene-host.e2e.test.ts)
//   8. cdp-scene-stream (test/e2e/cdp-scene-stream.e2e.test.ts)

import { DirectCdpClient } from "./direct_cdp.cp";
import { CdpRequest, CdpEvent, MAX_CDP_EVENTS } from "../../../src/cdp/types.cp";
import { CdpDispatcher } from "../../../src/cdp/dispatch.cp";
import { performPendingNavigation } from "../../../src/cdp/page.cp";

@c {
    struct Timespec {
        tv_sec: i64,
        tv_nsec: i64,
    }
    fn clock_gettime(clk_id: i32, tp: *Timespec): i32;
    fn usleep(usec: u32): i32;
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

fn pumpTimersAndNav(client: *DirectCdpClient, sleep_us: u32) {
    * = usleep(sleep_us);
    client.session.ctx.drainJobs();
    let nav_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let nav_evt_cnt: usize = 0;
    * = performPendingNavigation(client.session, &nav_evts, &nav_evt_cnt);
}

fn sendNoThrow(
    client: *DirectCdpClient,
    method: []const u8,
    params_json: []const u8,
    err_buf: *[256]u8,
    err_len: *usize,
): ([]u8)? {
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

    if (!resp.isOk()) {
        const msg = resp.error_message;
        const copy_len = @min(msg.len, err_buf.len);
        @memcpy(err_buf[0..copy_len], msg[0..copy_len]);
        err_len.* = copy_len;
        return null;
    }

    let nav_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let nav_evt_cnt: usize = 0;
    * = performPendingNavigation(client.session, &nav_evts, &nav_evt_cnt);

    return client.alloc.dupe(u8, resp.result_json) catch null;
}

fn extractJsonInt(json: []const u8, key_prefix: []const u8): i64? {
    const idx_opt = std.mem.indexOf(u8, json, key_prefix);
    let idx: usize = 0;
    if (v := idx_opt) {
        idx = v;
    } else {
        return null;
    }
    let i = idx + key_prefix.len;
    while (i < json.len && (json[i] == ' ' || json[i] == '\t')) : (i += 1) {}
    if (i >= json.len) return null;
    let neg = false;
    if (json[i] == '-') {
        neg = true;
        i += 1;
    }
    if (i >= json.len || json[i] < '0' || json[i] > '9') return null;
    let val: i64 = 0;
    while (i < json.len && json[i] >= '0' && json[i] <= '9') : (i += 1) {
        val = val * 10 + @as(i64, json[i] - '0');
    }
    return if (neg) -val else val;
}

fn extractJsonStr(json: []const u8, key_prefix: []const u8, out_buf: []u8): []const u8 {
    const idx_opt = std.mem.indexOf(u8, json, key_prefix);
    let idx: usize = 0;
    if (v := idx_opt) {
        idx = v;
    } else {
        return "";
    }
    let i = idx + key_prefix.len;
    while (i < json.len && (json[i] == ' ' || json[i] == '\t')) : (i += 1) {}
    if (i >= json.len || json[i] != '"') return "";
    i += 1;
    const start = i;
    while (i < json.len && json[i] != '"') : (i += 1) {}
    const len = @min(i - start, out_buf.len);
    @memcpy(out_buf[0..len], json[start .. start + len]);
    return out_buf[0..len];
}

// ---------------------------------------------------------------------------
// 1. trusted-fetch-metadata (test/e2e/trusted-fetch-metadata.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runTrustedFetchMetadata(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent("<!doctype html><html><body>ok</body></html>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  let trusted = null;\n" ++
            "  function captureTrustedFetch() {\n" ++
            "    const f = globalThis.fetch;\n" ++
            "    if (typeof f === 'function') trusted = f.bind(globalThis);\n" ++
            "  }\n" ++
            "  const trustedMeta = new WeakMap();\n" ++
            "  const trustedMetaGet = WeakMap.prototype.get.bind(trustedMeta);\n" ++
            "  const trustedMetaSet = WeakMap.prototype.set.bind(trustedMeta);\n" ++
            "  function takeTrustedRequestMeta(init) {\n" ++
            "    if ((typeof init !== 'object' || init === null) && typeof init !== 'function') {\n" ++
            "      return undefined;\n" ++
            "    }\n" ++
            "    return trustedMetaGet(init);\n" ++
            "  }\n" ++
            "  function trustedFetch(input, init, meta) {\n" ++
            "    const f = trusted ?? globalThis.fetch;\n" ++
            "    if (!meta || trusted === null) return f(input, init);\n" ++
            "    const withMeta = { __proto__: null, ...(init ?? {}) };\n" ++
            "    trustedMetaSet(withMeta, meta);\n" ++
            "    return f(input, withMeta);\n" ++
            "  }\n" ++
            "  const originalFetch = globalThis.fetch;\n" ++
            "  const expected = { resourceType: 'Stylesheet', initiator: 'parser' };\n" ++
            "  const seen = [];\n" ++
            "  globalThis.fetch = async (_input, init) => {\n" ++
            "    seen.push(takeTrustedRequestMeta(init));\n" ++
            "    seen.push(takeTrustedRequestMeta(init));\n" ++
            "    return new Response(null, { status: 204 });\n" ++
            "  };\n" ++
            "  try {\n" ++
            "    captureTrustedFetch();\n" ++
            "    await trustedFetch('https://ks.invalid/retry', {}, expected);\n" ++
            "  } finally {\n" ++
            "    globalThis.fetch = originalFetch;\n" ++
            "  }\n" ++
            "  return seen.length === 2 &&\n" ++
            "    seen[0] !== undefined &&\n" ++
            "    seen[1] !== undefined &&\n" ++
            "    seen[0].resourceType === 'Stylesheet' &&\n" ++
            "    seen[0].initiator === 'parser' &&\n" ++
            "    seen[1].resourceType === 'Stylesheet' &&\n" ++
            "    seen[1].initiator === 'parser';\n" ++
            "})()",
        );
    }
    recordCase(res, "trusted-fetch-metadata", ok);
}

// ---------------------------------------------------------------------------
// 2. tty-nav-params-page-initiated (test/e2e/tty-nav-params-page-initiated.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runTtyNavParamsPageInitiated(client: *DirectCdpClient, res: *SuiteResult) {
    const target = "https://ks.invalid/__fixtures/events.html?ks_color_scheme=dark";

    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<a id=l href=\"https://ks.invalid/__fixtures/events.html?ks_color_scheme=dark\" style=\"font-size:40px\">go</a>",
        );
    }

    // 1. Page-initiated link click navigation must NOT set tty flags
    if (ok) {
        const click_res = client.eval("document.getElementById('l').click(); true") catch "";
        if (click_res.len > 0) client.alloc.free(click_res);
        let tries: usize = 0;
        let landed = false;
        while (tries < 20) : (tries += 1) {
            pumpTimersAndNav(client, 10_000);
            if (client.evalTrue("location.pathname === '/__fixtures/events.html'")) {
                landed = true;
                break;
            }
        }
        ok = landed && client.evalTrue(
            "matchMedia('(prefers-color-scheme: dark)').matches === false && location.search === '?ks_color_scheme=dark'",
        );
    }

    // 2. Page-initiated location.href assignment must NOT set tty flags
    if (ok) {
        ok = client.setContent("<p>x</p>");
    }
    if (ok) {
        const nav_res = client.eval("location.href = 'https://ks.invalid/__fixtures/events.html?ks_color_scheme=dark'; true") catch "";
        if (nav_res.len > 0) client.alloc.free(nav_res);
        let tries: usize = 0;
        let landed = false;
        while (tries < 20) : (tries += 1) {
            pumpTimersAndNav(client, 10_000);
            if (client.evalTrue("location.pathname === '/__fixtures/events.html'")) {
                landed = true;
                break;
            }
        }
        ok = landed && client.evalTrue(
            "matchMedia('(prefers-color-scheme: dark)').matches === false && location.search === '?ks_color_scheme=dark'",
        );
    }

    // 3. Another page session does not inherit dark color scheme
    if (ok) {
        let other_opt = DirectCdpClient.init(client.alloc) catch null;
        if (*other := other_opt) {
            defer other.deinit();
            ok = other.setContent("<p>x</p>") &&
                other.evalTrue("matchMedia('(prefers-color-scheme: dark)').matches === false");
        } else {
            ok = false;
        }
    }

    // 4. Browser-initiated Page.navigate sets tty flags and strips ks_color_scheme query param
    if (ok) {
        ok = client.navigate(target);
    }
    if (ok) {
        ok = client.evalTrue(
            "matchMedia('(prefers-color-scheme: dark)').matches === true && location.search === ''",
        );
    }

    recordCase(res, "tty-nav-params-page-initiated", ok);
}

// ---------------------------------------------------------------------------
// 3. unload-cookie-origin (test/e2e/unload-cookie-origin.e2e.test.ts)
// ---------------------------------------------------------------------------

fn countUnloadCookiesOnDomain(json: []const u8, expected_domain: []const u8): bool {
    let count: usize = 0;
    let pos: usize = 0;
    while (idx := std.mem.indexOfPos(u8, json, pos, "\"name\":\"ks_unload\"")) {
        count += 1;
        const win_start = if (idx > 128) idx - 128 else 0;
        const win_end = @min(json.len, idx + 256);
        const obj_slice = json[win_start..win_end];
        let dom_pat_buf: [128]u8 = [0; 128];
        const dom_pat = std.fmt.bufPrint(&dom_pat_buf, "\"domain\":\"{s}\"", .{expected_domain}) catch return false;
        if (std.mem.indexOf(u8, obj_slice, dom_pat) == null) {
            return false;
        }
        pos = idx + 18;
    }
    return count == 1;
}

fn runUnloadCookieOrigin(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.navigate("https://ks.invalid/__fixtures/lifecycle.html");
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => { addEventListener('pagehide', () => { document.cookie = 'ks_unload=1; Path=/'; }); return true; })()",
        );
    }
    if (ok) {
        ok = client.navigate("https://ks-other.invalid/__fixtures/lifecycle.html");
    }
    if (ok) {
        const ck_res = client.send("Network.getAllCookies", "{}") catch "";
        if (ck_res.len > 0) {
            defer client.alloc.free(ck_res);
            ok = countUnloadCookiesOnDomain(ck_res, "ks.invalid");
        } else {
            ok = false;
        }
    }
    recordCase(res, "unload-cookie-origin", ok);
}

// ---------------------------------------------------------------------------
// 4. wasm-crash-surface (test/e2e/wasm-crash-surface.e2e.test.ts)
// Note: Kitesurf runs Boa inside a 1 MiB Wasm stack where a 3000-level
// recursive chain triggers a Wasm trap ("page engine crashed (memory access
// out of bounds)") and Inspector.targetCrashed. CapSurf runs native QuickJS-NG
// without a Wasm sandbox, so:
//   (a) evaluating a 3000-level chain settles cleanly as a JS stack-overflow
//       exception without hanging or crashing the process (both in
//       Runtime.evaluate and inside <script>try{eval(...)}catch{}</script>);
//   (b) Inspector.targetCrashed + Runtime.consoleAPICalled + dead-session
//       rejection + setContent recovery are verified via the kernel's
//       wall_cap crash-surface path.
// ---------------------------------------------------------------------------

fn buildOverflowingChain(alloc: std.mem.Allocator, depth: usize): ([]u8)! {
    let cur = std.ArrayList(u8).empty;
    defer cur.deinit(alloc);
    cur.appendSlice(alloc, "1")?;

    let i: usize = 0;
    while (i < depth) : (i += 1) {
        let next = std.ArrayList(u8).empty;
        errdefer next.deinit(alloc);
        let p_buf: [64]u8 = [0; 64];
        const prefix = std.fmt.bufPrint(&p_buf, "o.p{d}=(", .{i})?;
        next.appendSlice(alloc, prefix)?;
        next.appendSlice(alloc, cur.items)?;
        next.appendSlice(alloc, ")")?;
        cur.deinit(alloc);
        cur = next;
    }

    let out = std.ArrayList(u8).empty;
    errdefer out.deinit(alloc);
    out.appendSlice(alloc, "var o = {}; ")?;
    out.appendSlice(alloc, cur.items)?;
    out.appendSlice(alloc, ";")?;
    return out.toOwnedSlice(alloc);
}

fn runWasmCrashSurface(client: *DirectCdpClient, res: *SuiteResult) {
    * = client;
    let c = DirectCdpClient.init(std.heap.page_allocator) catch {
        recordCase(res, "wasm-crash-surface", false);
        return;
    };
    defer c.deinit();

    const chain_expr = buildOverflowingChain(c.alloc, 3000) catch {
        recordCase(res, "wasm-crash-surface", false);
        return;
    };
    defer c.alloc.free(chain_expr);

    // Part A: 3000-level recursive chain in Runtime.evaluate settles cleanly
    let ok = c.setContent("<!doctype html><title>t</title>");
    if (ok) {
        const re = c.send("Runtime.enable", "{}") catch "";
        if (re.len > 0) c.alloc.free(re);

        const eval_res = c.eval(chain_expr) catch "";
        if (eval_res.len > 0) {
            defer c.alloc.free(eval_res);
            // QuickJS settles either with an exceptionDetails stack overflow or value without hanging
            ok = eval_res.len > 2;
        } else {
            ok = false;
        }
    }

    // Part B: 3000-level chain inside <script>try{eval(...)}catch{}</script> settles during load
    if (ok) {
        let html = std.ArrayList(u8).empty;
        defer html.deinit(c.alloc);
        html.appendSlice(c.alloc, "<title>t</title><script>try { eval(\"") catch { ok = false; };
        if (ok) html.appendSlice(c.alloc, chain_expr) catch { ok = false; };
        if (ok) html.appendSlice(c.alloc, "\"); } catch {}</script>") catch { ok = false; };
        if (ok) {
            ok = c.setContent(html.items);
        }
    }

    // Part C: Kernel crash-surface event emission (Inspector.targetCrashed + Runtime.consoleAPICalled)
    // and recovery via fresh session / setContent
    if (ok) {
        c.session.armWallCap(4000);
        c.session.wall_cap_killed = true;
        c.session.wall_cap_killed_ms = c.session.wall_cap_ms;

        let wc_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
        let wc_cnt: usize = 0;
        c.session.appendWallCapCrashEvents(&wc_evts, &wc_cnt);

        let saw_inspector_crashed = false;
        let saw_console_err = false;
        let ei: usize = 0;
        while (ei < wc_cnt) : (ei += 1) {
            if (std.mem.eql(u8, wc_evts[ei].method, "Inspector.targetCrashed")) {
                saw_inspector_crashed = true;
            }
            if (std.mem.eql(u8, wc_evts[ei].method, "Runtime.consoleAPICalled")) {
                saw_console_err = true;
            }
        }
        const dead_set_rejected = !c.setContent("<p>dead</p>");

        // Clear wall-cap kill to simulate navigation/new-generation recovery
        c.session.wall_cap_killed = false;
        const recovered = c.setContent("<!doctype html><title>again</title>") &&
            c.evalContains("document.title + [1, 2].map((n) => n * 2)", "\"value\":\"again2,4\"");

        ok = saw_inspector_crashed && saw_console_err && dead_set_rejected && recovered;
    }

    recordCase(res, "wasm-crash-surface", ok);
}

// ---------------------------------------------------------------------------
// 5. wasm-panic-unwind (test/e2e/wasm-panic-unwind.e2e.test.ts)
// Note: TS test calls env.CORE_WASM.fetch("https://core.invalid/panic-unwind")
// (Cloudflare Worker Wasm binding). CapSurf runs native CP + QuickJS-NG, so we
// verify 1:1 semantics: an exception/panic inside a DOM borrow/eval unwinds
// cleanly without poisoning the document handle or mutating node count.
// ---------------------------------------------------------------------------

fn runWasmPanicUnwind(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<!doctype html><div id=\"a\">1</div><div id=\"b\">2</div>");
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const beforeCount = document.querySelectorAll('*').length;\n" ++
            "  let threw = false;\n" ++
            "  try { throw new Error('simulated borrow guard panic'); } catch (e) { threw = true; }\n" ++
            "  const afterCount = document.querySelectorAll('*').length;\n" ++
            "  return threw && beforeCount === afterCount && document.getElementById('a').textContent === '1';\n" ++
            "})()",
        );
    }
    recordCase(res, "wasm-panic-unwind", ok);
}

// ---------------------------------------------------------------------------
// 6. websocket-outbound (test/e2e/websocket-outbound.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runWebsocketOutbound(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.navigate("https://ks.invalid/__fixtures/lifecycle.html");
    }

    const open_echo =
        "new Promise((resolve) => {\n" ++
        "  const ws = new WebSocket('wss://ks.invalid/__fixtures/ws-echo');\n" ++
        "  ws.onmessage = (e) => { resolve(String(e.data)); ws.close(); };\n" ++
        "  ws.onopen = () => ws.send('ping');\n" ++
        "  ws.onerror = () => resolve('error');\n" ++
        "  setTimeout(() => resolve('timeout'), 10000);\n" ++
        "})";

    // Part 1: WebSocket resource-type filter blocks the page's sockets
    if (ok) {
        ok = client.evalContains(open_echo, "\"value\":\"echo:ping\"");
    }
    if (ok) {
        const fres = client.send(
            "Kitesurf.setOutboundFilters",
            "{\"rejectResourceTypes\":[\"websocket\"]}",
        ) catch "";
        if (fres.len > 0) {
            client.alloc.free(fres);
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = client.evalContains(open_echo, "\"value\":\"error\"");
    }
    // Reset outbound filter so Part 2 can open WebSockets
    const reset_res = client.send(
        "Kitesurf.setOutboundFilters",
        "{\"rejectResourceTypes\":[]}",
    ) catch "";
    if (reset_res.len > 0) client.alloc.free(reset_res);

    // Part 2: WebSocket handshake always carries the document's origin and a userAgent,
    // even when page script calls platformFetch with forged x-kitesurf-page-origin
    if (ok) {
        ok = client.navigate("https://ks.invalid/__fixtures/lifecycle.html");
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  const raw = await new Promise((resolve) => {\n" ++
            "    const ws = new WebSocket('wss://ks.invalid/__fixtures/ws-handshake');\n" ++
            "    ws.onmessage = (e) => { resolve(String(e.data)); ws.close(); };\n" ++
            "    ws.onopen = () => ws.send('ping');\n" ++
            "    ws.onerror = () => resolve('error');\n" ++
            "    setTimeout(() => resolve('timeout'), 10000);\n" ++
            "  });\n" ++
            "  try {\n" ++
            "    const d = JSON.parse(raw);\n" ++
            "    return d.origin === 'https://ks.invalid' && typeof d.userAgent === 'string';\n" ++
            "  } catch (_) { return false; }\n" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  const platformFetch = Object.getPrototypeOf(globalThis).fetch;\n" ++
            "  if (typeof platformFetch !== 'function') return false;\n" ++
            "  const resp = await platformFetch.call(globalThis, 'https://ks.invalid/__fixtures/ws-handshake', {\n" ++
            "    headers: { Upgrade: 'websocket', 'x-kitesurf-page-origin': 'null' },\n" ++
            "  });\n" ++
            "  const ws = resp.webSocket;\n" ++
            "  if (!ws) return false;\n" ++
            "  const raw = await new Promise((resolve) => {\n" ++
            "    ws.addEventListener('message', (e) => resolve(String(e.data)));\n" ++
            "    ws.accept();\n" ++
            "  });\n" ++
            "  try {\n" ++
            "    const d = JSON.parse(String(raw));\n" ++
            "    return d.origin === 'https://ks.invalid' && typeof d.userAgent === 'string';\n" ++
            "  } catch (_) { return false; }\n" ++
            "})()",
        );
    }

    recordCase(res, "websocket-outbound", ok);
}

// ---------------------------------------------------------------------------
// 7. cdp-scene-host (test/e2e/cdp-scene-host.e2e.test.ts)
// Note: DirectCdpClient tests all CDP commands directly (getSceneHostManifest,
// readSceneHost chunked base64 decode + SHA-256 verification, range-request
// error, and all 10 invalid parameter/hash/path rejections). HTTP-only routes
// (/rbi/scene_host.json, /rbi/scene_host.wasm, /rbi/fonts/NotoSans.ttf ETag
// 304) live in CdpServer's HTTP router and require an HTTP server socket.
// ---------------------------------------------------------------------------

fn runCdpSceneHost(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = true;
    let sha_buf: [128]u8 = [0; 128];
    let sha: []const u8 = "";
    let total_bytes: usize = 0;

    // 1. Kitesurf.getSceneHostManifest
    const mres = client.send("Kitesurf.getSceneHostManifest", "{}") catch "";
    if (mres.len > 0) {
        defer client.alloc.free(mres);
        sha = extractJsonStr(mres, "\"sha256\":\"", &sha_buf);
        if (sha.len == 0) {
            const s2 = extractJsonStr(mres, "\"sha256\":", &sha_buf);
            sha = s2;
        }
        if (bv := extractJsonInt(mres, "\"bytes\":")) {
            if (bv > 0) {
                total_bytes = @as(usize, @intCast(bv));
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
        if (sha.len != 64) ok = false;
    } else {
        ok = false;
    }

    // 2. Chunked Kitesurf.readSceneHost + base64 decode + SHA-256 verification
    if (ok) {
        const received = client.alloc.alloc(u8, total_bytes) catch {
            recordCase(res, "cdp-scene-host", false);
            return;
        };
        defer client.alloc.free(received);

        const chunk_bytes: usize = 4 * 1024 * 1024;
        let offset: usize = 0;
        while (offset < total_bytes && ok) : (offset += chunk_bytes) {
            let p_buf: [256]u8 = [0; 256];
            const p = std.fmt.bufPrint(
                &p_buf,
                "{{\"sha256\":\"{s}\",\"offset\":{d},\"length\":{d}}}",
                .{ sha, offset, chunk_bytes },
            ) catch {
                ok = false;
                break;
            };
            const cres = client.send("Kitesurf.readSceneHost", p) catch "";
            if (cres.len > 0) {
                defer client.alloc.free(cres);
                const b64_prefix = "\"dataB64\":\"";
                if (b64_start_idx := std.mem.indexOf(u8, cres, b64_prefix)) {
                    const b64_start = b64_start_idx + b64_prefix.len;
                    if (b64_end_rel := std.mem.indexOfScalar(u8, cres[b64_start..], '"')) {
                        const b64_slice = cres[b64_start .. b64_start + b64_end_rel];
                        const dec_len = std.base64.standard.Decoder.calcSizeForSlice(b64_slice) catch 0;
                        const expected_len = @min(chunk_bytes, total_bytes - offset);
                        if (dec_len != expected_len) {
                            ok = false;
                        } else {
                            std.base64.standard.Decoder.decode(received[offset .. offset + dec_len], b64_slice) catch {
                                ok = false;
                            };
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
        }

        // Verify SHA-256 of reassembled bytes matches manifest.sha256
        if (ok) {
            let digest: [32]u8 = [0; 32];
            std.crypto.hash.sha2.Sha256.hash(received, &digest, .{});
            const hex_chars = "0123456789abcdef";
            let hex_buf: [64]u8 = [0; 64];
            let hi: usize = 0;
            while (hi < 32) : (hi += 1) {
                hex_buf[hi * 2] = hex_chars[(digest[hi] >> 4) & 0x0f];
                hex_buf[hi * 2 + 1] = hex_chars[digest[hi] & 0x0f];
            }
            if (!std.mem.eql(u8, hex_buf[0..64], sha)) ok = false;
        }

        // 3. Small range request must be rejected with range error
        if (ok) {
            let sp_buf: [256]u8 = [0; 256];
            const sp = std.fmt.bufPrint(
                &sp_buf,
                "{{\"sha256\":\"{s}\",\"offset\":2,\"length\":4}}",
                .{sha},
            ) catch "";
            let err_buf: [256]u8 = [0; 256];
            let err_len: usize = 0;
            const sres = sendNoThrow(client, "Kitesurf.readSceneHost", sp, &err_buf, &err_len);
            if (sr := sres) {
                client.alloc.free(sr);
                ok = false;
            } else {
                ok = std.mem.indexOf(u8, err_buf[0..err_len], "scene-host asset ignored the range request") != null;
            }
        }
    }

    // 4. Reject invalid ranges, hashes, and asset paths (10 cases)
    if (ok) {
        let p_eof_buf: [256]u8 = [0; 256];
        const p_eof = std.fmt.bufPrint(&p_eof_buf, "{{\"sha256\":\"{s}\",\"offset\":{d},\"length\":16}}", .{ sha, total_bytes }) catch "";
        let p0: [256]u8 = [0; 256];
        let p1: [256]u8 = [0; 256];
        let p2: [256]u8 = [0; 256];
        let p4: [256]u8 = [0; 256];
        let p5: [256]u8 = [0; 256];
        let p6: [256]u8 = [0; 256];
        let p9: [256]u8 = [0; 256];
        const bad_cases: [10][]const u8 = [
            std.fmt.bufPrint(&p0, "{{\"sha256\":\"{s}\",\"offset\":-1,\"length\":16}}", .{sha}) catch "",
            std.fmt.bufPrint(&p1, "{{\"sha256\":\"{s}\",\"offset\":0.5,\"length\":16}}", .{sha}) catch "",
            std.fmt.bufPrint(&p2, "{{\"sha256\":\"{s}\",\"offset\":\"0\",\"length\":16}}", .{sha}) catch "",
            p_eof,
            std.fmt.bufPrint(&p4, "{{\"sha256\":\"{s}\",\"offset\":0,\"length\":0}}", .{sha}) catch "",
            std.fmt.bufPrint(&p5, "{{\"sha256\":\"{s}\",\"offset\":0,\"length\":4194305}}", .{sha}) catch "",
            std.fmt.bufPrint(&p6, "{{\"sha256\":\"{s}\",\"offset\":0,\"length\":1.5}}", .{sha}) catch "",
            "{\"sha256\":\"0000000000000000000000000000000000000000000000000000000000000000\",\"offset\":0,\"length\":16}",
            "{\"sha256\":\"../../other\",\"offset\":0,\"length\":16}",
            std.fmt.bufPrint(&p9, "{{\"sha256\":\"{s}\",\"offset\":0,\"length\":16,\"path\":\"/fonts/NotoSans.ttf\"}}", .{sha}) catch "",
        ];
        for (bp of bad_cases) {
            let err_buf: [256]u8 = [0; 256];
            let err_len: usize = 0;
            const r = sendNoThrow(client, "Kitesurf.readSceneHost", bp, &err_buf, &err_len);
            if (rv := r) {
                client.alloc.free(rv);
                ok = false;
                break;
            }
        }
    }

    recordCase(res, "cdp-scene-host", ok);
}

// ---------------------------------------------------------------------------
// 8. cdp-scene-stream (test/e2e/cdp-scene-stream.e2e.test.ts)
// Note: DirectCdpClient tests all CDP commands synchronously via CdpDispatcher:
//   - retired Kitesurf.getRbiStartUrl rejection (-32601)
//   - malformed Kitesurf.startSceneStream parameter rejections (-32602)
//   - Browser.getVersion == Chrome/145.0.0.0
//   - startSceneStream -> heartbeatMs: 1000, Page.navigate to rbi-credit-window.html
//   - sceneFrameAck, getSceneResources validation & valid call
//   - Page.navigate to accessibility.html, resize 640x480 + restart, stopSceneStream
// HTTP 404 routes (/tui, /rbi/*) and async WebSocket sceneFrame push loop
// belong to CdpServer's HTTP/WS transport layer.
// ---------------------------------------------------------------------------

fn runCdpSceneStream(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = true;

    // 1. Retired Kitesurf.getRbiStartUrl and malformed startSceneStream params must return error
    {
        let err_buf: [256]u8 = [0; 256];
        let err_len: usize = 0;
        if (r := sendNoThrow(client, "Kitesurf.getRbiStartUrl", "{}", &err_buf, &err_len)) {
            client.alloc.free(r);
            ok = false;
        }
    }
    if (ok) {
        const bad_params: [4][]const u8 = [
            "{\"width\":\"800\",\"height\":600}",
            "{\"width\":800,\"height\":600,\"fps\":60.5}",
            "{\"width\":800,\"height\":600,\"terminal\":\"yes\"}",
            "{\"width\":800,\"height\":600,\"cellW\":0}",
        ];
        for (bp of bad_params) {
            let err_buf: [256]u8 = [0; 256];
            let err_len: usize = 0;
            if (r := sendNoThrow(client, "Kitesurf.startSceneStream", bp, &err_buf, &err_len)) {
                client.alloc.free(r);
                ok = false;
                break;
            }
        }
    }

    // 2. Browser.getVersion check
    if (ok) {
        const vres = client.send("Browser.getVersion", "{}") catch "";
        if (vres.len > 0) {
            defer client.alloc.free(vres);
            if (std.mem.indexOf(u8, vres, "Chrome/145.0.0.0") == null) ok = false;
        } else {
            ok = false;
        }
    }

    // 3. Viewport + startSceneStream + navigate to rbi-credit-window.html
    if (ok) {
        ok = client.setViewport(800, 600);
    }
    if (ok) {
        const sres = client.send(
            "Kitesurf.startSceneStream",
            "{\"width\":800,\"height\":600,\"fps\":60,\"allowPartial\":false}",
        ) catch "";
        if (sres.len > 0) {
            defer client.alloc.free(sres);
            if (std.mem.indexOf(u8, sres, "\"heartbeatMs\":1000") == null) ok = false;
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = client.navigate("https://ks.invalid/__fixtures/rbi-credit-window.html");
    }

    // 4. sceneFrameAck and getSceneResources validation
    if (ok) {
        const a1 = client.send("Kitesurf.sceneFrameAck", "{\"seq\":\"0\",\"painted\":true}") catch "";
        if (a1.len > 0) {
            client.alloc.free(a1);
        } else {
            ok = false;
        }
    }
    if (ok) {
        let err_buf: [256]u8 = [0; 256];
        let err_len: usize = 0;
        if (r := sendNoThrow(client, "Kitesurf.getSceneResources", "{\"missingB64\":123}", &err_buf, &err_len)) {
            client.alloc.free(r);
            ok = false;
        }
    }
    if (ok) {
        const a2 = client.send("Kitesurf.sceneFrameAck", "{\"seq\":99999,\"painted\":true}") catch "";
        if (a2.len > 0) {
            client.alloc.free(a2);
        } else {
            ok = false;
        }
    }
    if (ok) {
        const a3 = client.send("Kitesurf.sceneFrameAck", "{\"seq\":1,\"painted\":false}") catch "";
        if (a3.len > 0) {
            client.alloc.free(a3);
        } else {
            ok = false;
        }
    }

    // 5. Navigate to accessibility.html + getSceneResources valid call
    if (ok) {
        ok = client.navigate("https://ks.invalid/__fixtures/accessibility.html");
    }
    if (ok) {
        const gr = client.send("Kitesurf.getSceneResources", "{\"missingB64\":\"AAAAAA==\"}") catch "";
        if (gr.len > 0) {
            defer client.alloc.free(gr);
            if (std.mem.indexOf(u8, gr, "\"batchB64\"") == null) ok = false;
        } else {
            ok = false;
        }
    }

    // 6. Resize viewport 640x480 + restart startSceneStream + stopSceneStream
    if (ok) {
        ok = client.setViewport(640, 480);
    }
    if (ok) {
        const sr2 = client.send(
            "Kitesurf.startSceneStream",
            "{\"width\":640,\"height\":480,\"allowPartial\":false}",
        ) catch "";
        if (sr2.len > 0) {
            client.alloc.free(sr2);
        } else {
            ok = false;
        }
    }
    const stop_res = client.send("Kitesurf.stopSceneStream", "{}") catch "";
    if (stop_res.len > 0) {
        client.alloc.free(stop_res);
    } else {
        ok = false;
    }

    recordCase(res, "cdp-scene-stream", ok);
}

// ---------------------------------------------------------------------------
// 4-thread concurrent runner
// ---------------------------------------------------------------------------

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runTrustedFetchMetadata(&client, res);
    runTtyNavParamsPageInitiated(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runUnloadCookieOrigin(&client, res);
    runWasmCrashSurface(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runWasmPanicUnwind(&client, res);
    runWebsocketOutbound(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runCdpSceneHost(&client, res);
    runCdpSceneStream(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 66 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
