// test/e2e/cp/test_direct_cdp_e2e_batch72.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 72 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 demo E2E suites:
//   1. network-stylesheet-headers-demo (test/e2e/demo/network-stylesheet-headers-demo.e2e.test.ts)
//   2. offscreen-canvas-demo (test/e2e/demo/offscreen-canvas-demo.e2e.test.ts)
//   3. oopif-detach-teardown (test/e2e/demo/oopif-detach-teardown.e2e.test.ts)
//   4. oopif-heap-usage (test/e2e/demo/oopif-heap-usage.e2e.test.ts)
//   5. oopif-late-spawn (test/e2e/demo/oopif-late-spawn.e2e.test.ts)
//   6. oopif-postmessage (test/e2e/demo/oopif-postmessage.e2e.test.ts)
//   7. oopif-runtime-evaluate (test/e2e/demo/oopif-runtime-evaluate.e2e.test.ts)
//   8. oopif-worker-budget (test/e2e/demo/oopif-worker-budget.e2e.test.ts)

import { DirectCdpClient } from "./direct_cdp.cp";
import { CdpRequest, CdpEvent, MAX_CDP_EVENTS } from "../../../src/cdp/types.cp";
import { CdpDispatcher } from "../../../src/cdp/dispatch.cp";
import { performPendingNavigation } from "../../../src/cdp/page.cp";
import { inflate } from "cap:pack";

@c {
    struct Timespec {
        tv_sec: i64,
        tv_nsec: i64,
    }
    fn clock_gettime(clk_id: i32, tp: *Timespec): i32;
    fn usleep(usec: u32): i32;
}

const MAX_CAPTURED_EVENTS: usize = 256;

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

fn appendSlice(buf: []u8, pos: *usize, s: []const u8): bool {
    if (pos.* + s.len > buf.len) return false;
    std.mem.copyForwards(u8, buf[pos.* .. pos.* + s.len], s);
    pos.* += s.len;
    return true;
}

fn appendJsonQuoted(buf: []u8, pos: *usize, s: []const u8): bool {
    if (!appendSlice(buf, pos, "\"")) return false;
    const hex = "0123456789abcdef";
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (c == '"') {
            if (!appendSlice(buf, pos, "\\\"")) return false;
        } else if (c == '\\') {
            if (!appendSlice(buf, pos, "\\\\")) return false;
        } else if (c == '\n') {
            if (!appendSlice(buf, pos, "\\n")) return false;
        } else if (c == '\r') {
            if (!appendSlice(buf, pos, "\\r")) return false;
        } else if (c == '\t') {
            if (!appendSlice(buf, pos, "\\t")) return false;
        } else if (c < 0x20) {
            const esc: [6]u8 = [
                '\\',
                'u',
                '0',
                '0',
                hex[@as(usize, (c >> 4) & 0x0f)],
                hex[@as(usize, c & 0x0f)],
            ];
            if (!appendSlice(buf, pos, esc[0..])) return false;
        } else {
            if (pos.* + 1 > buf.len) return false;
            buf[pos.*] = c;
            pos.* += 1;
        }
    }
    return appendSlice(buf, pos, "\"");
}

fn sendCmdOk(client: *DirectCdpClient, method: []const u8, params: []const u8): bool {
    const send_fn = DirectCdpClient.send;
    const res = send_fn(client, method, params) catch return false;
    client.alloc.free(res);
    return true;
}

struct EventLog {
    alloc: std.mem.Allocator,
    methods: [MAX_CAPTURED_EVENTS][]u8,
    params: [MAX_CAPTURED_EVENTS][]u8,
    sids: [MAX_CAPTURED_EVENTS][]u8,
    total: usize = 0,

    static fn init(alloc: std.mem.Allocator): EventLog {
        return EventLog{
            alloc: alloc,
            methods: [""; MAX_CAPTURED_EVENTS],
            params: [""; MAX_CAPTURED_EVENTS],
            sids: [""; MAX_CAPTURED_EVENTS],
            total: 0,
        };
    }

    fn deinit(*_) {
        let i: usize = 0;
        while (i < _.total) : (i += 1) {
            if (_.methods[i].len > 0) _.alloc.free(_.methods[i]);
            if (_.params[i].len > 0) _.alloc.free(_.params[i]);
            if (_.sids[i].len > 0) _.alloc.free(_.sids[i]);
            _.methods[i] = "";
            _.params[i] = "";
            _.sids[i] = "";
        }
        _.total = 0;
    }

    fn push(*_, src_evts: *[MAX_CDP_EVENTS]CdpEvent, src_cnt: usize) {
        let i: usize = 0;
        while (i < src_cnt) : (i += 1) {
            if (_.total < MAX_CAPTURED_EVENTS) {
                _.methods[_.total] = _.alloc.dupe(u8, src_evts[i].method) catch "";
                _.params[_.total] = _.alloc.dupe(u8, src_evts[i].params_json) catch "";
                _.sids[_.total] = _.alloc.dupe(u8, src_evts[i].session_id) catch "";
                _.total += 1;
            }
        }
    }
}

fn drainScriptEvents(client: *DirectCdpClient, log: *EventLog) {
    let script_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    const sc_cnt = client.session.pollScriptEvents(&script_evts);
    log.push(&script_evts, sc_cnt);
}

fn pumpTimersAndNav(client: *DirectCdpClient, sleep_us: u32, log: *EventLog) {
    * = usleep(sleep_us);
    client.session.pumpTimers();
    client.session.ctx.drainJobs();
    drainScriptEvents(client, log);
    let nav_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let nav_evt_cnt: usize = 0;
    * = performPendingNavigation(client.session, &nav_evts, &nav_evt_cnt);
    log.push(&nav_evts, nav_evt_cnt);
    drainScriptEvents(client, log);
}

fn sendWithSessionAndEvents(
    client: *DirectCdpClient,
    session_id: []const u8,
    method: []const u8,
    params_json: []const u8,
    log: *EventLog,
): ([]u8)! {
    const id = client.next_id;
    client.next_id += 1;

    let out_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let evt_cnt: usize = 0;

    const req = CdpRequest{
        id: id,
        method: method,
        params_raw: params_json,
        session_id: session_id,
    };
    const resp = CdpDispatcher.dispatch(client.session, req, client.out_buf, &out_evts, &evt_cnt);
    log.push(&out_evts, evt_cnt);
    if (!resp.isOk()) {
        return error.CdpCommandFailed;
    }

    if (std.mem.eql(u8, resp.result_json, "{\"__capsurf_promise_pending\":true}")) {
        if (slot := client.session.takeLastParkedPromiseSlot()) {
            let polls: usize = 0;
            while (polls < 5000) : (polls += 1) {
                let res_len: usize = 0;
                const st = client.session.tryResolveParkedPromiseSlot(slot, true, client.out_buf, &res_len);
                if (st == 0) {
                    * = usleep(1000);
                    continue;
                }
                client.session.freeParkedPromiseSlot(slot);
                let nav_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
                let nav_evt_cnt: usize = 0;
                * = performPendingNavigation(client.session, &nav_evts, &nav_evt_cnt);
                log.push(&nav_evts, nav_evt_cnt);
                drainScriptEvents(client, log);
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
    log.push(&nav_evts, nav_evt_cnt);
    drainScriptEvents(client, log);

    return client.alloc.dupe(u8, resp.result_json);
}

fn evalWithContext(
    client: *DirectCdpClient,
    session_id: []const u8,
    context_id: i64,
    expr: []const u8,
    await_promise: bool,
    log: *EventLog,
): ([]u8)! {
    const cap = expr.len * 6 + 160;
    const buf = client.alloc.alloc(u8, cap)?;
    defer client.alloc.free(buf);

    let pos: usize = 0;
    if (!appendSlice(buf, &pos, "{\"expression\":")) return error.OutOfMemory;
    if (!appendJsonQuoted(buf, &pos, expr)) return error.OutOfMemory;
    if (context_id > 0) {
        let cid_buf: [64]u8 = [0; 64];
        const cid_kv = std.fmt.bufPrint(&cid_buf, ",\"contextId\":{d}", .{context_id}) catch return error.OutOfMemory;
        if (!appendSlice(buf, &pos, cid_kv)) return error.OutOfMemory;
    }
    if (await_promise) {
        if (!appendSlice(buf, &pos, ",\"returnByValue\":true,\"awaitPromise\":true}")) return error.OutOfMemory;
    } else {
        if (!appendSlice(buf, &pos, ",\"returnByValue\":true}")) return error.OutOfMemory;
    }
    return sendWithSessionAndEvents(client, session_id, "Runtime.evaluate", buf[0..pos], log);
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

fn extractJsonString(alloc: std.mem.Allocator, json: []const u8, key: []const u8): ([]u8)? {
    let pat_buf: [128]u8 = [0; 128];
    const pat = std.fmt.bufPrint(&pat_buf, "\"{s}\":\"", .{key}) catch return null;
    const idx_opt = std.mem.indexOf(u8, json, pat);
    let idx: usize = 0;
    if (v := idx_opt) {
        idx = v;
    } else {
        return null;
    }
    let i = idx + pat.len;
    let out: std.ArrayList(u8) = .empty;
    errdefer out.deinit(alloc);
    while (i < json.len) : (i += 1) {
        const ch = json[i];
        if (ch == '"') {
            return out.toOwnedSlice(alloc) catch null;
        }
        if (ch == '\\' && i + 1 < json.len) {
            i += 1;
            const esc = json[i];
            if (esc == 'n') {
                out.append(alloc, '\n') catch return null;
            } else if (esc == 'r') {
                out.append(alloc, '\r') catch return null;
            } else if (esc == 't') {
                out.append(alloc, '\t') catch return null;
            } else {
                out.append(alloc, esc) catch return null;
            }
        } else {
            out.append(alloc, ch) catch return null;
        }
    }
    return null;
}

fn findChildExecContextId(log: *EventLog, origin: []const u8): i64? {
    let orig_pat_buf: [128]u8 = [0; 128];
    const orig_pat = std.fmt.bufPrint(&orig_pat_buf, "\"origin\":\"{s}\"", .{origin}) catch return null;
    let fallback: i64? = null;
    let i: usize = log.total;
    while (i > 0) {
        i -= 1;
        if (std.mem.eql(u8, log.methods[i], "Runtime.executionContextsCleared")) break;
        if (!std.mem.eql(u8, log.methods[i], "Runtime.executionContextCreated")) continue;
        const p = log.params[i];
        if (std.mem.indexOf(u8, p, orig_pat) == null) continue;
        if (cid := extractJsonInt(p, "\"id\":")) {
            if (cid > 1) {
                if (std.mem.indexOf(u8, p, "\"isDefault\":true") != null) return cid;
                if (fallback == null) fallback = cid;
            }
        }
    }
    return fallback;
}

fn containsIgnoreCase(haystack: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (haystack.len < needle.len) return false;
    let i: usize = 0;
    while (i + needle.len <= haystack.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(haystack[i .. i + needle.len], needle)) return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// PNG decoder for oopif-worker-budget screenshot verification
// ---------------------------------------------------------------------------

struct DecodedPng {
    width: u32,
    height: u32,
    rgba: []u8,
}

fn readBeU32(b: []const u8, off: usize): u32 {
    return (@as(u32, b[off]) << 24) |
        (@as(u32, b[off + 1]) << 16) |
        (@as(u32, b[off + 2]) << 8) |
        @as(u32, b[off + 3]);
}

fn paethPredictor(a: u8, b: u8, c: u8): u8 {
    const ai: i32 = @as(i32, a);
    const bi: i32 = @as(i32, b);
    const ci: i32 = @as(i32, c);
    const p: i32 = ai + bi - ci;
    const pa: i32 = @intCast(@abs(p - ai));
    const pb: i32 = @intCast(@abs(p - bi));
    const pc: i32 = @intCast(@abs(p - ci));
    if (pa <= pb && pa <= pc) return a;
    if (pb <= pc) return b;
    return c;
}

fn decodePng(alloc: std.mem.Allocator, png: []const u8): (DecodedPng)? {
    if (png.len < 8) return null;
    let off: usize = 8;
    let width: u32 = 0;
    let height: u32 = 0;
    let color_type: u8 = 6;

    let idat: std.ArrayList(u8) = .empty;
    defer idat.deinit(alloc);

    while (off + 12 <= png.len) {
        const len = readBeU32(png, off);
        const ctype = png[off + 4 .. off + 8];
        if (off + 12 + len > png.len) break;
        const body = png[off + 8 .. off + 8 + len];
        if (std.mem.eql(u8, ctype, "IHDR")) {
            if (body.len < 13) return null;
            width = readBeU32(body, 0);
            height = readBeU32(body, 4);
            color_type = body[9];
            if (body[8] != 8 || body[12] != 0 || (color_type != 6 && color_type != 2)) {
                return null;
            }
        } else if (std.mem.eql(u8, ctype, "IDAT")) {
            idat.appendSlice(alloc, body) catch return null;
        } else if (std.mem.eql(u8, ctype, "IEND")) {
            break;
        }
        off += 12 + len;
    }

    if (width == 0 || height == 0 || idat.items.len == 0) return null;
    const raw_opt = inflate(idat.items);
    let raw: []u8 = undefined;
    if (v := raw_opt) {
        raw = v;
    } else {
        return null;
    }

    const bpp: usize = if (color_type == 6) 4 else 3;
    const stride: usize = @as(usize, width) * bpp;
    const expected_raw: usize = @as(usize, height) * (1 + stride);
    if (raw.len < expected_raw) return null;

    let line = alloc.alloc(u8, stride) catch return null;
    defer alloc.free(line);
    const prev = alloc.alloc(u8, stride) catch return null;
    defer alloc.free(prev);
    @memset(prev, 0);

    const out_len: usize = @as(usize, width) * @as(usize, height) * 4;
    let rgba = alloc.alloc(u8, out_len) catch return null;
    errdefer alloc.free(rgba);

    let src: usize = 0;
    let y: u32 = 0;
    while (y < height) : (y += 1) {
        const filter = raw[src];
        src += 1;
        let i: usize = 0;
        while (i < stride) : (i += 1) {
            const x = raw[src + i];
            const a: u8 = if (i >= bpp) line[i - bpp] else 0;
            const b: u8 = prev[i];
            const c: u8 = if (i >= bpp) prev[i - bpp] else 0;
            let val: u16 = @as(u16, x);
            if (filter == 1) {
                val = @as(u16, x) + @as(u16, a);
            } else if (filter == 2) {
                val = @as(u16, x) + @as(u16, b);
            } else if (filter == 3) {
                val = @as(u16, x) + ((@as(u16, a) + @as(u16, b)) >> 1);
            } else if (filter == 4) {
                val = @as(u16, x) + @as(u16, paethPredictor(a, b, c));
            }
            line[i] = @truncate(val & 0xFF);
        }
        src += stride;

        let x: u32 = 0;
        while (x < width) : (x += 1) {
            const spx = @as(usize, x) * bpp;
            const dpx = (@as(usize, y) * @as(usize, width) + @as(usize, x)) * 4;
            rgba[dpx] = line[spx];
            rgba[dpx + 1] = line[spx + 1];
            rgba[dpx + 2] = line[spx + 2];
            rgba[dpx + 3] = if (bpp == 4) line[spx + 3] else 255;
        }
        @memcpy(prev, line);
    }

    return DecodedPng{
        width: width,
        height: height,
        rgba: rgba,
    };
}

fn captureScreenshotPng(client: *DirectCdpClient, alloc: std.mem.Allocator): ([]u8)? {
    const res = client.send("Page.captureScreenshot", "{\"format\":\"png\"}") catch return null;
    defer client.alloc.free(res);
    const b64_opt = extractJsonString(alloc, res, "data");
    let b64: []u8 = undefined;
    if (v := b64_opt) {
        b64 = v;
    } else {
        return null;
    }
    defer alloc.free(b64);
    const dec_len = std.base64.standard.Decoder.calcSizeForSlice(b64) catch return null;
    const out = alloc.alloc(u8, dec_len) catch return null;
    std.base64.standard.Decoder.decode(out, b64) catch {
        alloc.free(out);
        return null;
    };
    return out;
}

fn sampleNearRgb(png: DecodedPng, x: u32, y: u32, tr: u8, tg: u8, tb: u8): bool {
    if (x >= png.width || y >= png.height) return false;
    const idx = (@as(usize, y) * @as(usize, png.width) + @as(usize, x)) * 4;
    const dr = @abs(@as(i32, png.rgba[idx]) - @as(i32, tr));
    const dg = @abs(@as(i32, png.rgba[idx + 1]) - @as(i32, tg));
    const db = @abs(@as(i32, png.rgba[idx + 2]) - @as(i32, tb));
    return dr <= 15 && dg <= 15 && db <= 15;
}

// ---------------------------------------------------------------------------
// 1. network-stylesheet-headers-demo
// ---------------------------------------------------------------------------

fn runNetworkStylesheetHeadersDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(1280, 720);
    let log = EventLog.init(client.alloc);
    defer log.deinit();

    if (ok) {
        const en = sendWithSessionAndEvents(client, "", "Network.enable", "{}", &log) catch "";
        if (en.len == 0) ok = false else client.alloc.free(en);
    }
    if (ok) {
        const nav = sendWithSessionAndEvents(
            client,
            "",
            "Page.navigate",
            "{\"url\":\"http://127.0.0.1:8787/__fixtures/external-sheet.html\"}",
            &log,
        ) catch "";
        if (nav.len == 0) ok = false else client.alloc.free(nav);
    }
    if (ok) {
        let polls: usize = 0;
        let css_req_idx: isize = -1;
        let css_req_id: []u8 = "";
        let css_finished = false;
        while (polls < 30) : (polls += 1) {
            let i: usize = 0;
            while (i < log.total) : (i += 1) {
                if (css_req_idx < 0 && std.mem.eql(u8, log.methods[i], "Network.requestWillBeSent")) {
                    if (std.mem.indexOf(u8, log.params[i], "\"url\":\"http://127.0.0.1:8787/__fixtures/external-sheet.css\"") != null) {
                        css_req_idx = @as(isize, @intCast(i));
                        if (rid := extractJsonString(client.alloc, log.params[i], "requestId")) {
                            css_req_id = rid;
                        }
                    }
                }
                if (css_req_id.len > 0 && std.mem.eql(u8, log.methods[i], "Network.loadingFinished")) {
                    let pat_buf: [128]u8 = [0; 128];
                    const pat = std.fmt.bufPrint(&pat_buf, "\"requestId\":\"{s}\"", .{css_req_id}) catch "";
                    if (pat.len > 0 && std.mem.indexOf(u8, log.params[i], pat) != null) {
                        css_finished = true;
                    }
                }
            }
            if (css_req_idx >= 0 && css_finished) break;
            pumpTimersAndNav(client, 10_000, &log);
        }

        if (css_req_idx >= 0 && css_finished && css_req_id.len > 0) {
            const p = log.params[@as(usize, @intCast(css_req_idx))];
            const no_leak = !containsIgnoreCase(p, "\"x-kitesurf-");
            const has_ua = containsIgnoreCase(p, "\"user-agent\":") && std.mem.indexOf(u8, p, "Mozilla") != null;
            const has_accept = containsIgnoreCase(p, "\"accept\":\"text/css,*/*;q=0.1\"");
            const has_lang = containsIgnoreCase(p, "\"accept-language\":\"");
            const has_ref = containsIgnoreCase(p, "\"referer\":\"") && std.mem.indexOf(u8, p, "127.0.0.1:8787") != null;

            let body_ok = false;
            let body_req_buf: [256]u8 = [0; 256];
            const body_req = std.fmt.bufPrint(&body_req_buf, "{{\"requestId\":\"{s}\"}}", .{css_req_id}) catch "";
            if (body_req.len > 0) {
                if (body_res := sendWithSessionAndEvents(client, "", "Network.getResponseBody", body_req, &log) catch null) {
                    defer client.alloc.free(body_res);
                    const b64_false = std.mem.indexOf(u8, body_res, "\"base64Encoded\":false") != null;
                    if (body_str := extractJsonString(client.alloc, body_res, "body")) {
                        defer client.alloc.free(body_str);
                        const expected_css =
                            "/*\n" ++
                            " * Copyright (c) 2026 Cloudflare, Inc.\n" ++
                            " * Licensed under the Apache 2.0 license found in the LICENSE file or at:\n" ++
                            " * https://opensource.org/licenses/Apache-2.0\n" ++
                            " */\n" ++
                            "\n" ++
                            "p#x { color: rgb(0, 128, 0); font-size: 24px; }\n" ++
                            "body { font-family: sans-serif; }\n";
                        body_ok = b64_false && std.mem.eql(u8, body_str, expected_css);
                    }
                }
            }
            ok = no_leak && has_ua && has_accept && has_lang && has_ref && body_ok;
        } else {
            ok = false;
        }
        if (css_req_id.len > 0) client.alloc.free(css_req_id);
    }
    recordCase(res, "network-stylesheet-headers-demo", ok);
}

// ---------------------------------------------------------------------------
// 2. offscreen-canvas-demo
// ---------------------------------------------------------------------------

fn runOffscreenCanvasDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(1280, 720);
    if (ok) {
        ok = client.navigate("http://127.0.0.1:8787/__fixtures/inline-script.html");
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const oc = new OffscreenCanvas(120, 60);\n" ++
            "  const ctx = oc.getContext('2d');\n" ++
            "  if (!ctx) return false;\n" ++
            "  ctx.font = '16px sans-serif';\n" ++
            "  const measured = ctx.measureText('Hello Radar').width;\n" ++
            "  const webgl = oc.getContext('webgl');\n" ++
            "  let noNew = 'no-throw';\n" ++
            "  try { OffscreenCanvas(1, 1); } catch (e) { noNew = (e && e.name) || 'threw'; }\n" ++
            "  let oneArg = 'no-throw';\n" ++
            "  try { new OffscreenCanvas(1); } catch (e) { oneArg = (e && e.name) || 'threw'; }\n" ++
            "  return oc.width === 120 && oc.height === 60 && typeof measured === 'number' && measured > 0 && webgl === null && noNew === 'TypeError' && oneArg === 'TypeError';\n" ++
            "})()",
        );
    }
    recordCase(res, "offscreen-canvas-demo", ok);
}

// ---------------------------------------------------------------------------
// 3. oopif-detach-teardown
// ---------------------------------------------------------------------------

fn runOopifDetachTeardown(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(1280, 720);
    let log = EventLog.init(client.alloc);
    defer log.deinit();

    if (ok) {
        const r1 = sendWithSessionAndEvents(client, "", "Runtime.enable", "{}", &log) catch "";
        if (r1.len == 0) ok = false else client.alloc.free(r1);
    }
    if (ok) {
        const p1 = sendWithSessionAndEvents(client, "", "Page.enable", "{}", &log) catch "";
        if (p1.len == 0) ok = false else client.alloc.free(p1);
    }
    if (ok) {
        const nav = sendWithSessionAndEvents(
            client,
            "",
            "Page.navigate",
            "{\"url\":\"http://localhost:8787/__fixtures/oopif-host.html\"}",
            &log,
        ) catch "";
        if (nav.len == 0) ok = false else client.alloc.free(nav);
    }

    let child_ctx_id: i64 = 0;
    if (ok) {
        let polls: usize = 0;
        while (polls < 30) : (polls += 1) {
            if (cid := findChildExecContextId(&log, "http://127.0.0.1:8787")) {
                child_ctx_id = cid;
                break;
            }
            pumpTimersAndNav(client, 10_000, &log);
        }
        ok = child_ctx_id > 0;
    }

    if (ok) {
        const before = evalWithContext(client, "", child_ctx_id, "1 + 1", false, &log) catch "";
        if (before.len == 0) {
            ok = false;
        } else {
            ok = std.mem.indexOf(u8, before, "\"value\":2") != null;
            client.alloc.free(before);
        }
    }

    if (ok) {
        const rem = evalWithContext(
            client,
            "",
            0,
            "document.querySelector('iframe').remove(); 'removed'",
            false,
            &log,
        ) catch "";
        if (rem.len > 0) client.alloc.free(rem);

        let polls: usize = 0;
        let saw_destroyed = false;
        let saw_detached = false;
        let dest_pat_buf: [64]u8 = [0; 64];
        const dest_pat = std.fmt.bufPrint(&dest_pat_buf, "\"executionContextId\":{d}", .{child_ctx_id}) catch "";
        while (polls < 30) : (polls += 1) {
            let i: usize = 0;
            while (i < log.total) : (i += 1) {
                if (std.mem.eql(u8, log.methods[i], "Runtime.executionContextDestroyed") &&
                    dest_pat.len > 0 && std.mem.indexOf(u8, log.params[i], dest_pat) != null)
                {
                    saw_destroyed = true;
                }
                if (std.mem.eql(u8, log.methods[i], "Page.frameDetached")) {
                    saw_detached = true;
                }
            }
            if (saw_destroyed && saw_detached) break;
            pumpTimersAndNav(client, 10_000, &log);
        }
        ok = saw_destroyed && saw_detached;
    }

    if (ok) {
        const after = evalWithContext(client, "", child_ctx_id, "1 + 1", false, &log) catch "";
        if (after.len == 0) {
            ok = false;
        } else {
            ok = containsIgnoreCase(after, "unknown or destroyed");
            client.alloc.free(after);
        }
    }

    recordCase(res, "oopif-detach-teardown", ok);
}

// ---------------------------------------------------------------------------
// 4. oopif-heap-usage
// ---------------------------------------------------------------------------

fn runOopifHeapUsage(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(1280, 720);
    let log = EventLog.init(client.alloc);
    defer log.deinit();

    if (ok) {
        const nav = sendWithSessionAndEvents(
            client,
            "",
            "Page.navigate",
            "{\"url\":\"http://localhost:8787/__fixtures/oopif-host-quads.html\"}",
            &log,
        ) catch "";
        if (nav.len == 0) ok = false else client.alloc.free(nav);
    }

    let target_id: []u8 = "";
    defer if (target_id.len > 0) client.alloc.free(target_id);

    if (ok) {
        let polls: usize = 0;
        while (polls < 40) : (polls += 1) {
            if (t_res := sendWithSessionAndEvents(client, "", "Target.getTargets", "{}", &log) catch null) {
                defer client.alloc.free(t_res);
                if (pos := std.mem.indexOf(u8, t_res, "\"type\":\"iframe\"")) {
                    const sub = t_res[if (pos > 128) pos - 128 else 0 .. @min(t_res.len, pos + 256)];
                    if (std.mem.indexOf(u8, sub, "http://127.0.0.1:8787") != null) {
                        if (tid := extractJsonString(client.alloc, sub, "targetId")) {
                            target_id = tid;
                            break;
                        }
                    }
                }
            }
            pumpTimersAndNav(client, 15_000, &log);
        }
        ok = target_id.len > 0;
    }

    let child_sid: []u8 = "";
    defer if (child_sid.len > 0) client.alloc.free(child_sid);

    if (ok) {
        let att_buf: [256]u8 = [0; 256];
        const att_params = std.fmt.bufPrint(&att_buf, "{{\"targetId\":\"{s}\",\"flatten\":true}}", .{target_id}) catch "";
        if (att_res := sendWithSessionAndEvents(client, "", "Target.attachToTarget", att_params, &log) catch null) {
            defer client.alloc.free(att_res);
            if (sid := extractJsonString(client.alloc, att_res, "sessionId")) {
                child_sid = sid;
            }
        }
        ok = child_sid.len > 0;
    }

    let child_ctx_id: i64 = 0;
    if (ok) {
        const r_en = sendWithSessionAndEvents(client, child_sid, "Runtime.enable", "{}", &log) catch "";
        if (r_en.len == 0) ok = false else client.alloc.free(r_en);
    }
    if (ok) {
        const n_en = sendWithSessionAndEvents(client, child_sid, "Network.enable", "{}", &log) catch "";
        if (n_en.len == 0) ok = false else client.alloc.free(n_en);
    }
    if (ok) {
        if (cid := findChildExecContextId(&log, "http://127.0.0.1:8787")) {
            child_ctx_id = cid;
        }
        ok = child_ctx_id > 0;
    }

    if (ok) {
        if (tree := sendWithSessionAndEvents(client, child_sid, "Page.getFrameTree", "{}", &log) catch null) {
            defer client.alloc.free(tree);
            let id_pat_buf: [128]u8 = [0; 128];
            const id_pat = std.fmt.bufPrint(&id_pat_buf, "\"id\":\"{s}\"", .{target_id}) catch "";
            ok = id_pat.len > 0 && std.mem.indexOf(u8, tree, id_pat) != null && std.mem.indexOf(u8, tree, "127.0.0.1:8787") != null;
        } else {
            ok = false;
        }
    }

    if (ok) {
        if (cu := sendWithSessionAndEvents(client, child_sid, "Runtime.getHeapUsage", "{}", &log) catch null) {
            defer client.alloc.free(cu);
            const used = extractJsonInt(cu, "\"usedSize\":") ?? 0;
            const total = extractJsonInt(cu, "\"totalSize\":") ?? 0;
            ok = used > 1_000_000 && total >= used;
        } else {
            ok = false;
        }
    }

    if (ok) {
        if (mu := sendWithSessionAndEvents(client, "", "Runtime.getHeapUsage", "{}", &log) catch null) {
            defer client.alloc.free(mu);
            const used = extractJsonInt(mu, "\"usedSize\":") ?? 0;
            ok = used > 1_000_000;
        } else {
            ok = false;
        }
    }

    if (ok) {
        let ready = false;
        let attempt: usize = 0;
        while (attempt < 20 && !ready) : (attempt += 1) {
            if (r := evalWithContext(client, "", child_ctx_id, "typeof document === 'object' ? document.title : ''", false, &log) catch null) {
                defer client.alloc.free(r);
                if (std.mem.indexOf(u8, r, "\"oopif-child-quads\"") != null) {
                    ready = true;
                    break;
                }
            }
            pumpTimersAndNav(client, 20_000, &log);
        }
        ok = ready;
    }

    if (ok) {
        if (probe := evalWithContext(client, "", child_ctx_id, "fetch(location.href + '?network-session-probe=1').then(r => r.status)", true, &log) catch null) {
            defer client.alloc.free(probe);
            ok = std.mem.indexOf(u8, probe, "\"value\":200") != null;
        } else {
            ok = false;
        }
    }

    if (ok) {
        if (cu2 := sendWithSessionAndEvents(client, child_sid, "Runtime.getHeapUsage", "{}", &log) catch null) {
            client.alloc.free(cu2);
        }
        let saw_probe = false;
        let polls: usize = 0;
        while (polls < 30 && !saw_probe) : (polls += 1) {
            let i: usize = 0;
            while (i < log.total) : (i += 1) {
                if (std.mem.eql(u8, log.methods[i], "Network.requestWillBeSent") &&
                    std.mem.indexOf(u8, log.params[i], "network-session-probe=1") != null)
                {
                    saw_probe = true;
                    break;
                }
            }
            if (!saw_probe) pumpTimersAndNav(client, 10_000, &log);
        }
        ok = saw_probe;
    }

    recordCase(res, "oopif-heap-usage", ok);
}

// ---------------------------------------------------------------------------
// 5. oopif-late-spawn
// ---------------------------------------------------------------------------

fn runOopifLateSpawn(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(1280, 720);
    let log = EventLog.init(client.alloc);
    defer log.deinit();

    if (ok) {
        const r_en = sendWithSessionAndEvents(client, "", "Runtime.enable", "{}", &log) catch "";
        if (r_en.len == 0) ok = false else client.alloc.free(r_en);
    }
    if (ok) {
        const nav = sendWithSessionAndEvents(
            client,
            "",
            "Page.navigate",
            "{\"url\":\"http://localhost:8787/__fixtures/oopif-dynamic-host.html\"}",
            &log,
        ) catch "";
        if (nav.len == 0) ok = false else client.alloc.free(nav);
    }

    let found_target = false;
    if (ok) {
        let i: usize = 0;
        while (i < 40 && !found_target) : (i += 1) {
            pumpTimersAndNav(client, 20_000, &log);
            if (t_res := sendWithSessionAndEvents(client, "", "Target.getTargets", "{}", &log) catch null) {
                defer client.alloc.free(t_res);
                if (pos := std.mem.indexOf(u8, t_res, "\"type\":\"iframe\"")) {
                    const sub = t_res[if (pos > 128) pos - 128 else 0 .. @min(t_res.len, pos + 256)];
                    if (std.mem.indexOf(u8, sub, "http://127.0.0.1:8787") != null) {
                        found_target = true;
                    }
                }
            }
        }
        ok = found_target;
    }

    let child_ctx_id: i64 = 0;
    if (ok) {
        let i: usize = 0;
        while (i < 40) : (i += 1) {
            if (cid := findChildExecContextId(&log, "http://127.0.0.1:8787")) {
                child_ctx_id = cid;
                break;
            }
            pumpTimersAndNav(client, 20_000, &log);
        }
        ok = child_ctx_id > 0;
    }

    if (ok) {
        let ready = false;
        let attempt: usize = 0;
        while (attempt < 30 && !ready) : (attempt += 1) {
            if (cid := findChildExecContextId(&log, "http://127.0.0.1:8787")) {
                child_ctx_id = cid;
            }
            if (r := evalWithContext(client, "", child_ctx_id, "document.title", false, &log) catch null) {
                defer client.alloc.free(r);
                if (std.mem.indexOf(u8, r, "\"oopif-child-quads\"") != null) {
                    ready = true;
                    break;
                }
            }
            pumpTimersAndNav(client, 20_000, &log);
            if (t_res := sendWithSessionAndEvents(client, "", "Target.getTargets", "{}", &log) catch null) {
                client.alloc.free(t_res);
            }
        }
        ok = ready;
    }

    recordCase(res, "oopif-late-spawn", ok);
}

// ---------------------------------------------------------------------------
// 6. oopif-postmessage
// ---------------------------------------------------------------------------

fn runOopifPostmessage(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(1280, 720);
    let log = EventLog.init(client.alloc);
    defer log.deinit();

    if (ok) {
        const r_en = sendWithSessionAndEvents(client, "", "Runtime.enable", "{}", &log) catch "";
        if (r_en.len == 0) ok = false else client.alloc.free(r_en);
    }
    if (ok) {
        const nav = sendWithSessionAndEvents(
            client,
            "",
            "Page.navigate",
            "{\"url\":\"http://localhost:8787/__fixtures/oopif-host-postmessage.html\"}",
            &log,
        ) catch "";
        if (nav.len == 0) ok = false else client.alloc.free(nav);
    }

    let child_ctx_id: i64 = 0;
    if (ok) {
        let i: usize = 0;
        while (i < 20) : (i += 1) {
            pumpTimersAndNav(client, 20_000, &log);
            if (cid := findChildExecContextId(&log, "http://127.0.0.1:8787")) {
                child_ctx_id = cid;
                break;
            }
        }
        pumpTimersAndNav(client, 50_000, &log);
        ok = child_ctx_id > 0;
    }

    if (ok) {
        const check_parent =
            "(() => {\n" ++
            "  const fc = window.__fromChild || [];\n" ++
            "  const hello = fc.find((m) => m.data && m.data.hello === 'from-child');\n" ++
            "  const wrong = fc.some((m) => m.data && m.data.hello === 'wrong-origin');\n" ++
            "  const sm = window.__selfMsg;\n" ++
            "  return !!hello && hello.origin === 'http://127.0.0.1:8787' && hello.hasSource === true && !wrong && !!sm && sm.origin === 'http://localhost:8787';\n" ++
            "})()";
        if (r1 := evalWithContext(client, "", 1, check_parent, false, &log) catch null) {
            defer client.alloc.free(r1);
            ok = std.mem.indexOf(u8, r1, "\"exceptionDetails\"") == null && std.mem.indexOf(u8, r1, "\"value\":true") != null;
        } else {
            ok = false;
        }
    }

    if (ok) {
        const check_child =
            "(() => {\n" ++
            "  const msgs = window.__msgs || [];\n" ++
            "  const pong = msgs.find((m) => m.data && m.data.reply === 'pong');\n" ++
            "  return !!pong && pong.data.echo === 2 && pong.origin === 'http://localhost:8787' && pong.sourceIsParent === true && window.__parentIsSelf === false;\n" ++
            "})()";
        if (r2 := evalWithContext(client, "", child_ctx_id, check_child, false, &log) catch null) {
            defer client.alloc.free(r2);
            ok = std.mem.indexOf(u8, r2, "\"exceptionDetails\"") == null && std.mem.indexOf(u8, r2, "\"value\":true") != null;
        } else {
            ok = false;
        }
    }

    recordCase(res, "oopif-postmessage", ok);
}

// ---------------------------------------------------------------------------
// 7. oopif-runtime-evaluate
// ---------------------------------------------------------------------------

fn runOopifRuntimeEvaluate(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(1280, 720);
    let log = EventLog.init(client.alloc);
    defer log.deinit();

    if (ok) {
        const r_en = sendWithSessionAndEvents(client, "", "Runtime.enable", "{}", &log) catch "";
        if (r_en.len == 0) ok = false else client.alloc.free(r_en);
    }
    if (ok) {
        const nav = sendWithSessionAndEvents(
            client,
            "",
            "Page.navigate",
            "{\"url\":\"http://localhost:8787/__fixtures/oopif-host-quads.html\"}",
            &log,
        ) catch "";
        if (nav.len == 0) ok = false else client.alloc.free(nav);
    }

    let oopif_ctx_id: i64 = 0;
    let has_main_ctx = false;
    if (ok) {
        let polls: usize = 0;
        while (polls < 30) : (polls += 1) {
            if (cid := findChildExecContextId(&log, "http://127.0.0.1:8787")) {
                oopif_ctx_id = cid;
            }
            let i: usize = 0;
            while (i < log.total) : (i += 1) {
                if (std.mem.eql(u8, log.methods[i], "Runtime.executionContextCreated")) {
                    const p = log.params[i];
                    if (std.mem.indexOf(u8, p, "\"isDefault\":true") != null &&
                        std.mem.indexOf(u8, p, "\"id\":1") != null)
                    {
                        has_main_ctx = true;
                    }
                    if (oopif_ctx_id > 1 && std.mem.indexOf(u8, p, "\"origin\":\"http://127.0.0.1:8787\"") != null &&
                        std.mem.indexOf(u8, p, "\"frameId\":\"") == null)
                    {
                        // keep checking frameId on the oopif context
                    }
                }
            }
            if (has_main_ctx && oopif_ctx_id > 1) break;
            pumpTimersAndNav(client, 10_000, &log);
        }
        ok = has_main_ctx && oopif_ctx_id > 1;
    }

    if (ok) {
        if (vp := evalWithContext(client, "", oopif_ctx_id, "JSON.stringify(globalThis.__fixtureInitialViewport)", false, &log) catch null) {
            defer client.alloc.free(vp);
            ok = std.mem.indexOf(u8, vp, "[400,300]") != null;
        } else {
            ok = false;
        }
    }

    if (ok) {
        if (c1 := evalWithContext(client, "", oopif_ctx_id, "globalThis.__ks_oopif_marker = 'child-realm'; globalThis.__ks_oopif_marker", false, &log) catch null) {
            defer client.alloc.free(c1);
            ok = std.mem.indexOf(u8, c1, "\"child-realm\"") != null;
        } else {
            ok = false;
        }
    }

    if (ok) {
        if (m1 := evalWithContext(client, "", 1, "typeof globalThis.__ks_oopif_marker === 'undefined' ? 'unset' : globalThis.__ks_oopif_marker", false, &log) catch null) {
            defer client.alloc.free(m1);
            ok = std.mem.indexOf(u8, m1, "\"unset\"") != null;
        } else {
            ok = false;
        }
    }

    if (ok) {
        if (m2 := evalWithContext(client, "", 1, "globalThis.__ks_oopif_marker = 'main-realm'", false, &log) catch null) {
            client.alloc.free(m2);
        } else {
            ok = false;
        }
    }

    if (ok) {
        if (c2 := evalWithContext(client, "", oopif_ctx_id, "globalThis.__ks_oopif_marker", false, &log) catch null) {
            defer client.alloc.free(c2);
            ok = std.mem.indexOf(u8, c2, "\"child-realm\"") != null;
        } else {
            ok = false;
        }
    }

    if (ok) {
        if (bogus := evalWithContext(client, "", 9999, "1", false, &log) catch null) {
            defer client.alloc.free(bogus);
            ok = std.mem.indexOf(u8, bogus, "unknown or destroyed") != null;
        } else {
            ok = false;
        }
    }

    recordCase(res, "oopif-runtime-evaluate", ok);
}

// ---------------------------------------------------------------------------
// 8. oopif-worker-budget
// ---------------------------------------------------------------------------

fn countOriginContexts(log: *EventLog, origin: []const u8): usize {
    let cnt: usize = 0;
    let orig_pat_buf: [128]u8 = [0; 128];
    const orig_pat = std.fmt.bufPrint(&orig_pat_buf, "\"origin\":\"{s}\"", .{origin}) catch return 0;
    let i: usize = 0;
    while (i < log.total) : (i += 1) {
        if (std.mem.eql(u8, log.methods[i], "Runtime.executionContextCreated") &&
            std.mem.indexOf(u8, log.params[i], orig_pat) != null &&
            std.mem.indexOf(u8, log.params[i], "\"isDefault\":true") != null)
        {
            cnt += 1;
        }
    }
    return cnt;
}

fn runOopifWorkerBudget(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(1280, 720);
    let log = EventLog.init(client.alloc);
    defer log.deinit();

    if (ok) {
        const r_en = sendWithSessionAndEvents(client, "", "Runtime.enable", "{}", &log) catch "";
        if (r_en.len == 0) ok = false else client.alloc.free(r_en);
    }
    if (ok) {
        const p_en = sendWithSessionAndEvents(client, "", "Page.enable", "{}", &log) catch "";
        if (p_en.len == 0) ok = false else client.alloc.free(p_en);
    }
    if (ok) {
        const nav = sendWithSessionAndEvents(
            client,
            "",
            "Page.navigate",
            "{\"url\":\"http://localhost:8787/__fixtures/oopif-host-budget.html\"}",
            &log,
        ) catch "";
        if (nav.len == 0) ok = false else client.alloc.free(nav);
    }

    if (ok) {
        let polls: usize = 0;
        while (polls < 30) : (polls += 1) {
            if (countOriginContexts(&log, "http://127.0.0.1:8787") > 0) break;
            pumpTimersAndNav(client, 15_000, &log);
        }
        pumpTimersAndNav(client, 50_000, &log);
        ok = countOriginContexts(&log, "http://127.0.0.1:8787") == 1;
    }

    if (ok) {
        if (png_bytes := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(png_bytes);
            if (shot := decodePng(client.alloc, png_bytes)) {
                defer client.alloc.free(shot.rgba);
                ok = sampleNearRgb(shot, 170, 120, 255, 0, 0) &&
                    sampleNearRgb(shot, 170, 340, 255, 255, 255);
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    if (ok) {
        const rem = evalWithContext(
            client,
            "",
            0,
            "document.getElementById('first').remove(); 'removed'",
            false,
            &log,
        ) catch "";
        if (rem.len > 0) client.alloc.free(rem);

        let saw_blue = false;
        let i: usize = 0;
        while (i < 40 && !saw_blue) : (i += 1) {
            pumpTimersAndNav(client, 20_000, &log);
            if (png_bytes := captureScreenshotPng(client, client.alloc)) {
                defer client.alloc.free(png_bytes);
                if (shot := decodePng(client.alloc, png_bytes)) {
                    defer client.alloc.free(shot.rgba);
                    if (sampleNearRgb(shot, 170, 120, 0, 0, 255)) {
                        saw_blue = true;
                    }
                }
            }
        }
        ok = saw_blue;
    }

    recordCase(res, "oopif-worker-budget", ok);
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
    runNetworkStylesheetHeadersDemo(&client, res);
    runOffscreenCanvasDemo(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runOopifDetachTeardown(&client, res);
    runOopifHeapUsage(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runOopifLateSpawn(&client, res);
    runOopifPostmessage(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runOopifRuntimeEvaluate(&client, res);
    runOopifWorkerBudget(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 72 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
