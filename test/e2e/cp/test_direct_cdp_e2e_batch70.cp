// test/e2e/cp/test_direct_cdp_e2e_batch70.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 70 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 demo E2E suites:
//   1. forms-post-submit-demo (test/e2e/demo/forms-post-submit-demo.e2e.test.ts)
//   2. hit-test-demo (test/e2e/demo/hit-test-demo.e2e.test.ts)
//   3. iframe-bitmap-paint (test/e2e/demo/iframe-bitmap-paint.e2e.test.ts)
//   4. iframe-content-document-demo (test/e2e/demo/iframe-content-document-demo.e2e.test.ts)
//   5. iframe-dynamic-cdp-demo (test/e2e/demo/iframe-dynamic-cdp-demo.e2e.test.ts)
//   6. iframe-frame-tree-demo (test/e2e/demo/iframe-frame-tree-demo.e2e.test.ts)
//   7. iframe-nested-frame-tree (test/e2e/demo/iframe-nested-frame-tree.e2e.test.ts)
//   8. img-load-events-demo (test/e2e/demo/img-load-events-demo.e2e.test.ts)

import { DirectCdpClient } from "./direct_cdp.cp";
import { CdpRequest, CdpEvent, MAX_CDP_EVENTS, extractJsonString } from "../../../src/cdp/types.cp";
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

    struct SockAddrIn {
        sin_family: u16,
        sin_port: u16,
        sin_addr: u32,
        sin_zero: [8]u8,
    }
    fn socket(domain: i32, stype: i32, protocol: i32): i32;
    fn setsockopt(fd: i32, level: i32, optname: i32, optval: *const i32, optlen: u32): i32;
    fn bind(fd: i32, addr: *const SockAddrIn, addrlen: u32): i32;
    fn getsockname(fd: i32, addr: *SockAddrIn, addrlen: *u32): i32;
    fn listen(fd: i32, backlog: i32): i32;
    fn accept(fd: i32, addr: *!?, addrlen: *!?): i32;
    fn read(fd: i32, buf: [*]u8!, count: usize): isize;
    fn write(fd: i32, buf: [*]const u8!, count: usize): isize;
    fn shutdown(fd: i32, how: i32): i32;
    fn close(fd: i32): i32;
    struct PollFd {
        fd: i32,
        events: i16,
        revents: i16,
    }
    fn poll(fds: *PollFd, nfds: usize, timeout: i32): i32;
}

fn nowMs(): i64 {
    let ts = Timespec{ tv_sec: 0, tv_nsec: 0 };
    * = clock_gettime(1, *ts);
    return ts.tv_sec * 1000 + @divTrunc(ts.tv_nsec, 1_000_000);
}

fn htons(v: u16): u16 {
    return ((v & 0xFF) << 8) | ((v >> 8) & 0xFF);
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

// ---------------------------------------------------------------------------
// JSON & DOM helpers
// ---------------------------------------------------------------------------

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

fn queryNodeId(client: *DirectCdpClient, selector: []const u8): i64? {
    const doc_res = client.send("DOM.getDocument", "{\"depth\":0}") catch return null;
    defer client.alloc.free(doc_res);
    const root_opt = extractJsonInt(doc_res, "\"nodeId\":");
    let root_id: i64 = 0;
    if (v := root_opt) {
        root_id = v;
    } else {
        return null;
    }

    let buf: [512]u8 = [0; 512];
    const params = std.fmt.bufPrint(
        &buf,
        "{{\"nodeId\":{d},\"selector\":\"{s}\"}}",
        .{ root_id, selector },
    ) catch return null;
    const q_res = client.send("DOM.querySelector", params) catch return null;
    defer client.alloc.free(q_res);
    const nid_opt = extractJsonInt(q_res, "\"nodeId\":");
    let nid: i64 = 0;
    if (v := nid_opt) {
        nid = v;
    } else {
        return null;
    }
    if (nid <= 0) return null;
    return nid;
}

struct BoxCenter {
    x: f64,
    y: f64,
}

fn getBoxCenter(client: *DirectCdpClient, node_id: i64): (BoxCenter)? {
    let buf: [128]u8 = [0; 128];
    const params = std.fmt.bufPrint(&buf, "{{\"nodeId\":{d}}}", .{node_id}) catch return null;
    const res = client.send("DOM.getBoxModel", params) catch return null;
    defer client.alloc.free(res);

    const c_idx = std.mem.indexOf(u8, res, "\"content\":[") orelse return null;
    let i = c_idx + 11;
    let nums: [8]f64 = [0.0; 8];
    let n_idx: usize = 0;
    while (i < res.len && n_idx < 8) {
        while (i < res.len && (res[i] == ' ' || res[i] == ',' || res[i] == '\t')) : (i += 1) {}
        if (i >= res.len || res[i] == ']') break;
        const start = i;
        while (i < res.len) : (i += 1) {
            const ch = res[i];
            if ((ch >= '0' && ch <= '9') || ch == '-' || ch == '+' || ch == '.' || ch == 'e' || ch == 'E') {
                continue;
            }
            break;
        }
        if (i == start) break;
        nums[n_idx] = std.fmt.parseFloat(f64, res[start..i]) catch 0.0;
        n_idx += 1;
    }
    if (n_idx < 6) return null;
    return BoxCenter{
        x: (nums[0] + nums[2]) / 2.0,
        y: (nums[1] + nums[5]) / 2.0,
    };
}

fn dispatchClickAt(client: *DirectCdpClient, x: f64, y: f64): bool {
    let buf: [256]u8 = [0; 256];
    const params = std.fmt.bufPrint(
        &buf,
        "{{\"type\":\"click\",\"x\":{d:.2},\"y\":{d:.2},\"button\":\"left\",\"clickCount\":1}}",
        .{ x, y },
    ) catch return false;
    const res = client.send("Input.dispatchMouseEvent", params) catch return false;
    defer client.alloc.free(res);
    return std.mem.indexOf(u8, res, "\"error\"") == null;
}

fn dispatchEnterKey(client: *DirectCdpClient): bool {
    const down_params = "{\"type\":\"keyDown\",\"key\":\"Enter\",\"code\":\"Enter\",\"windowsVirtualKeyCode\":13,\"nativeVirtualKeyCode\":13}";
    const up_params = "{\"type\":\"keyUp\",\"key\":\"Enter\",\"code\":\"Enter\",\"windowsVirtualKeyCode\":13,\"nativeVirtualKeyCode\":13}";
    const r1 = client.send("Input.dispatchKeyEvent", down_params) catch return false;
    defer client.alloc.free(r1);
    const r2 = client.send("Input.dispatchKeyEvent", up_params) catch return false;
    defer client.alloc.free(r2);
    return true;
}

fn waitForEvalTrue(client: *DirectCdpClient, expr: []const u8, max_iters: usize): bool {
    let i: usize = 0;
    while (i < max_iters) : (i += 1) {
        let nav_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
        let nav_cnt: usize = 0;
        * = performPendingNavigation(client.session, &nav_evts, &nav_cnt);
        if (client.evalTrue(expr)) return true;
        * = usleep(10_000);
    }
    return false;
}

// ---------------------------------------------------------------------------
// EventLog & event-capturing DirectCdpClient wrapper
// ---------------------------------------------------------------------------

struct CapturedEvent {
    method: []u8,
    params: []u8,
}

struct EventLog {
    alloc: std.mem.Allocator,
    items: std.ArrayList(CapturedEvent),

    static fn init(alloc: std.mem.Allocator): EventLog {
        return EventLog{
            alloc: alloc,
            items: .empty,
        };
    }

    fn deinit(*_) {
        for (ev of _.items.items) {
            _.alloc.free(ev.method);
            _.alloc.free(ev.params);
        }
        _.items.deinit(_.alloc);
    }

    fn record(*_, ev: CdpEvent) {
        if (ev.method.len == 0) return;
        const m_copy = _.alloc.dupe(u8, ev.method) catch return;
        const p_copy = _.alloc.dupe(u8, ev.params_json) catch {
            _.alloc.free(m_copy);
            return;
        };
        _.items.append(_.alloc, CapturedEvent{ method: m_copy, params: p_copy }) catch {
            _.alloc.free(m_copy);
            _.alloc.free(p_copy);
        };
    }

    fn countMethod(self_method: []const u8, log: *const EventLog, start_idx: usize): usize {
        let cnt: usize = 0;
        let i: usize = start_idx;
        while (i < log.items.items.len) : (i += 1) {
            if (std.mem.eql(u8, log.items.items[i].method, self_method)) {
                cnt += 1;
            }
        }
        return cnt;
    }
}

fn countEventsByMethod(log: *const EventLog, start_idx: usize, method: []const u8): usize {
    let cnt: usize = 0;
    let i: usize = start_idx;
    while (i < log.items.items.len) : (i += 1) {
        if (std.mem.eql(u8, log.items.items[i].method, method)) {
            cnt += 1;
        }
    }
    return cnt;
}

fn hasLifecycleEvent(log: *const EventLog, start_idx: usize, name: []const u8): bool {
    let i: usize = start_idx;
    while (i < log.items.items.len) : (i += 1) {
        const ev = log.items.items[i];
        if (std.mem.eql(u8, ev.method, "Page.lifecycleEvent")) {
            if (ev_name := extractJsonString(ev.params, "name")) {
                if (std.mem.eql(u8, ev_name, name)) return true;
            }
        }
    }
    return false;
}

fn sendWithEvents(
    client: *DirectCdpClient,
    log: *EventLog,
    method: []const u8,
    params_json: []const u8,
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
    let ei: usize = 0;
    while (ei < evt_cnt) : (ei += 1) {
        log.record(out_evts[ei]);
    }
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
                let ni: usize = 0;
                while (ni < nav_evt_cnt) : (ni += 1) {
                    log.record(nav_evts[ni]);
                }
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
    let ni: usize = 0;
    while (ni < nav_evt_cnt) : (ni += 1) {
        log.record(nav_evts[ni]);
    }

    return client.alloc.dupe(u8, resp.result_json);
}

fn navigateWithEvents(client: *DirectCdpClient, log: *EventLog, url: []const u8): bool {
    let buf: [2048]u8 = [0; 2048];
    const params = std.fmt.bufPrint(&buf, "{{\"url\":\"{s}\"}}", .{url}) catch return false;
    const res = sendWithEvents(client, log, "Page.navigate", params) catch return false;
    client.alloc.free(res);
    return true;
}

fn evalTrueWithEvents(client: *DirectCdpClient, log: *EventLog, expr: []const u8): bool {
    const cap = expr.len * 2 + 128;
    let buf = client.alloc.alloc(u8, cap) catch return false;
    defer client.alloc.free(buf);
    let pos: usize = 0;
    const prefix = "{\"expression\":\"";
    const suffix = "\",\"returnByValue\":true,\"awaitPromise\":true}";
    if (prefix.len + suffix.len + expr.len * 2 > buf.len) return false;
    @memcpy(buf[0..prefix.len], prefix);
    pos = prefix.len;
    let i: usize = 0;
    while (i < expr.len) : (i += 1) {
        const c = expr[i];
        if (c == '"' || c == '\\') {
            buf[pos] = '\\';
            buf[pos + 1] = c;
            pos += 2;
        } else if (c == '\n') {
            buf[pos] = '\\';
            buf[pos + 1] = 'n';
            pos += 2;
        } else if (c == '\r') {
            buf[pos] = '\\';
            buf[pos + 1] = 'r';
            pos += 2;
        } else {
            buf[pos] = c;
            pos += 1;
        }
    }
    @memcpy(buf[pos .. pos + suffix.len], suffix);
    pos += suffix.len;
    const res = sendWithEvents(client, log, "Runtime.evaluate", buf[0..pos]) catch return false;
    defer client.alloc.free(res);
    if (std.mem.indexOf(u8, res, "\"exceptionDetails\"") != null) return false;
    return std.mem.indexOf(u8, res, "\"value\":true") != null;
}

// ---------------------------------------------------------------------------
// PNG Decoder helpers (for Suite 3: iframe-bitmap-paint)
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
    const raw = inflate(idat.items) orelse return null;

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
    const send_fn = DirectCdpClient.send;
    const res = send_fn(client, "Page.captureScreenshot", "{\"format\":\"png\"}") catch return null;
    defer client.alloc.free(res);
    const b64 = extractJsonString(res, "data") orelse return null;
    const dec_len = std.base64.standard.Decoder.calcSizeForSlice(b64) catch return null;
    let out = alloc.alloc(u8, dec_len) catch return null;
    std.base64.standard.Decoder.decode(out, b64) catch {
        alloc.free(out);
        return null;
    };
    return out;
}

fn pixelNear(png: DecodedPng, x: u32, y: u32, wr: u8, wg: u8, wb: u8): bool {
    if (x >= png.width || y >= png.height) return false;
    const off = (@as(usize, y) * @as(usize, png.width) + @as(usize, x)) * 4;
    const dr = @abs(@as(i32, png.rgba[off]) - @as(i32, wr));
    const dg = @abs(@as(i32, png.rgba[off + 1]) - @as(i32, wg));
    const db = @abs(@as(i32, png.rgba[off + 2]) - @as(i32, wb));
    return dr <= 12 && dg <= 12 && db <= 12;
}

// ---------------------------------------------------------------------------
// Thread-local POSIX HTTP server for Suite 1: forms-post-submit-demo
// ---------------------------------------------------------------------------

struct FormServerCtx {
    listen_fd: i32,
    port: u16,
    stop: bool = false,
}

fn parseHeaderValue(req: []const u8, name: []const u8): []const u8 {
    let i: usize = 0;
    while (i < req.len) {
        const line_end = std.mem.indexOfPos(u8, req, i, "\r\n") orelse req.len;
        const line = req[i..line_end];
        if (line.len == 0) break;
        if (colon := std.mem.indexOfScalar(u8, line, ':')) {
            const k = std.mem.trim(u8, line[0..colon], " \t");
            if (std.ascii.eqlIgnoreCase(k, name)) {
                return std.mem.trim(u8, line[colon + 1 ..], " \t");
            }
        }
        if (line_end >= req.len) break;
        i = line_end + 2;
    }
    return "";
}

fn formServerThread(ctx: *FormServerCtx) {
    let req_buf: [16384]u8 = [0; 16384];
    let resp_buf: [32768]u8 = [0; 32768];
    let count: u32 = 0;
    while (!ctx.stop && count < 64) {
        let pfd = PollFd{ fd: ctx.listen_fd, events: 1, revents: 0 };
        const pr = unsafe { poll(&pfd, 1, 50) };
        if (pr <= 0) continue;
        const cfd = accept(ctx.listen_fd, null, null);
        if (cfd < 0) break;
        count += 1;

        let total: usize = 0;
        let hdr_end: usize = 0;
        let content_len: usize = 0;
        let attempts: u32 = 0;
        while (attempts < 40 && total < req_buf.len) : (attempts += 1) {
            const n = unsafe { read(cfd, req_buf[total..].ptr, req_buf.len - total) };
            if (n <= 0) break;
            total += @as(usize, @intCast(n));
            if (hdr_end == 0) {
                if (h := std.mem.indexOf(u8, req_buf[0..total], "\r\n\r\n")) {
                    hdr_end = h + 4;
                    const cl_str = parseHeaderValue(req_buf[0..h], "Content-Length");
                    if (cl_str.len > 0) {
                        content_len = std.fmt.parseInt(usize, cl_str, 10) catch 0;
                    }
                }
            }
            if (hdr_end > 0 && total >= hdr_end + content_len) break;
        }

        const req = req_buf[0..total];
        const first_line_end = std.mem.indexOf(u8, req, "\r\n") orelse req.len;
        const first_line = req[0..first_line_end];
        let method: []const u8 = "GET";
        let target: []const u8 = "/";
        if (sp1 := std.mem.indexOfScalar(u8, first_line, ' ')) {
            method = first_line[0..sp1];
            const rest = first_line[sp1 + 1 ..];
            if (sp2 := std.mem.indexOfScalar(u8, rest, ' ')) {
                target = rest[0..sp2];
            } else {
                target = rest;
            }
        }

        let body_html: []const u8 = "";
        if (std.mem.startsWith(u8, target, "/form-echo")) {
            let query: []const u8 = "";
            if (q_idx := std.mem.indexOfScalar(u8, target, '?')) {
                query = target[q_idx..];
            }
            const ctype = if (hdr_end > 0) parseHeaderValue(req[0..hdr_end], "Content-Type") else "";
            const req_body = if (hdr_end > 0 && total > hdr_end) req[hdr_end..total] else "";
            body_html = std.fmt.bufPrint(
                resp_buf[1024..],
                "<!doctype html><html><head><meta charset=\"utf-8\"><title>form-echo</title></head><body><div id=\"method\">{s}</div><div id=\"ctype\">{s}</div><div id=\"body\">{s}</div><div id=\"query\">{s}</div></body></html>",
                .{ method, ctype, req_body, query },
            ) catch "";
        } else {
            let fmethod: []const u8 = "post";
            if (std.mem.indexOf(u8, target, "method=get") != null) {
                fmethod = "get";
            }
            let extra: []const u8 = "";
            if (std.mem.indexOf(u8, target, "enctype=text") != null) {
                extra = "enctype=\"text/plain\"";
            } else if (std.mem.indexOf(u8, target, "enctype=multipart") != null) {
                extra = "enctype=\"multipart/form-data\"";
            }
            body_html = std.fmt.bufPrint(
                resp_buf[1024..],
                "<!doctype html><html><head><meta charset=\"utf-8\"><title>policy-doc</title></head><body><form id=\"f\" method=\"{s}\" action=\"http://127.0.0.1:{d}/form-echo\" {s}><input name=\"user\" value=\"rui\"><input name=\"lang\" value=\"pt\"><input id=\"s\" type=\"submit\" name=\"go\" value=\"Send\"></form></body></html>",
                .{ fmethod, ctx.port, extra },
            ) catch "";
        }

        const hdr = std.fmt.bufPrint(
            resp_buf[0..1024],
            "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\nContent-Length: {d}\r\n\r\n",
            .{ body_html.len },
        ) catch "";
        unsafe {
            * = write(cfd, hdr.ptr, hdr.len);
            if (body_html.len > 0) {
                * = write(cfd, body_html.ptr, body_html.len);
            }
        }
        * = close(cfd);
    }
}

fn clickSelectorCenter(client: *DirectCdpClient, selector: []const u8): bool {
    const nid = queryNodeId(client, selector) orelse return false;
    const center = getBoxCenter(client, nid) orelse return false;
    return dispatchClickAt(client, center.x, center.y);
}

// ---------------------------------------------------------------------------
// 1. forms-post-submit-demo (test/e2e/demo/forms-post-submit-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runFormsPostSubmitDemo(client: *DirectCdpClient, res: *SuiteResult) {
    const sfd = socket(2, 1, 0);
    if (sfd < 0) {
        recordCase(res, "forms-post-submit-demo", false);
        return;
    }
    const one: i32 = 1;
    * = setsockopt(sfd, 1, 2, &one, 4);
    let addr = SockAddrIn{
        sin_family: 2,
        sin_port: 0,
        sin_addr: 0x0100007F,
        sin_zero: [0; 8],
    };
    if (bind(sfd, &addr, @sizeOf(SockAddrIn)) < 0 || listen(sfd, 8) < 0) {
        * = close(sfd);
        recordCase(res, "forms-post-submit-demo", false);
        return;
    }
    let alen: u32 = @sizeOf(SockAddrIn);
    if (getsockname(sfd, &addr, &alen) < 0) {
        * = close(sfd);
        recordCase(res, "forms-post-submit-demo", false);
        return;
    }
    const http_port = htons(addr.sin_port);

    let srv_ctx = FormServerCtx{ listen_fd: sfd, port: http_port, stop: false };
    const srv_th = std.Thread.spawn(.{}, formServerThread, .{&srv_ctx}) catch {
        * = close(sfd);
        recordCase(res, "forms-post-submit-demo", false);
        return;
    };
    defer {
        srv_ctx.stop = true;
        * = shutdown(sfd, 2);
        * = close(sfd);
        srv_th.join();
    }

    let url_buf: [256]u8 = [0; 256];
    let ok = client.setViewport(800, 600);

    // Sub-case 1: forms-post-submit-click
    if (ok) {
        const url1 = std.fmt.bufPrint(&url_buf, "http://127.0.0.1:{d}/form?method=post", .{http_port}) catch "";
        ok = url1.len > 0 && client.navigate(url1);
        if (ok) ok = clickSelectorCenter(client, "#s");
        if (ok) ok = waitForEvalTrue(client, "document.title === 'form-echo'", 100);
        if (ok) {
            ok = client.evalTrue(
                "document.getElementById('method')?.textContent === 'POST' &&\n" ++
                "  (document.getElementById('ctype')?.textContent || '').includes('application/x-www-form-urlencoded') &&\n" ++
                "  document.getElementById('body')?.textContent === 'user=rui&lang=pt&go=Send' &&\n" ++
                "  document.getElementById('query')?.textContent === ''",
            );
        }
    }

    // Sub-case 2: forms-post-submit-enter
    if (ok) {
        const url2 = std.fmt.bufPrint(&url_buf, "http://127.0.0.1:{d}/form?method=post", .{http_port}) catch "";
        ok = url2.len > 0 && client.navigate(url2);
        if (ok) ok = clickSelectorCenter(client, "input[name='user']");
        if (ok) ok = dispatchEnterKey(client);
        if (ok) ok = waitForEvalTrue(client, "document.title === 'form-echo'", 100);
        if (ok) {
            ok = client.evalTrue(
                "document.getElementById('method')?.textContent === 'POST' &&\n" ++
                "  document.getElementById('body')?.textContent === 'user=rui&lang=pt&go=Send'",
            );
        }
    }

    // Sub-case 3: forms-post-submit-page-js
    if (ok) {
        const url3 = std.fmt.bufPrint(&url_buf, "http://127.0.0.1:{d}/form?method=post", .{http_port}) catch "";
        ok = url3.len > 0 && client.navigate(url3);
        if (ok) {
            * = client.evalTrue("(() => { document.getElementById('f').submit(); return true; })()");
            ok = waitForEvalTrue(client, "document.title === 'form-echo'", 100);
        }
        if (ok) {
            ok = client.evalTrue(
                "document.getElementById('method')?.textContent === 'POST' &&\n" ++
                "  document.getElementById('body')?.textContent === 'user=rui&lang=pt'",
            );
        }
    }

    // Sub-case 4: forms-get-submit-page-js
    if (ok) {
        const url4 = std.fmt.bufPrint(&url_buf, "http://127.0.0.1:{d}/form?method=get", .{http_port}) catch "";
        ok = url4.len > 0 && client.navigate(url4);
        if (ok) {
            * = client.evalTrue("(() => { document.getElementById('f').submit(); return true; })()");
            ok = waitForEvalTrue(client, "document.title === 'form-echo'", 100);
        }
        if (ok) {
            ok = client.evalTrue(
                "document.getElementById('method')?.textContent === 'GET' &&\n" ++
                "  document.getElementById('query')?.textContent === '?user=rui&lang=pt' &&\n" ++
                "  document.getElementById('body')?.textContent === ''",
            );
        }
    }

    // Sub-case 5: forms-post-submit-textplain
    if (ok) {
        const url5 = std.fmt.bufPrint(&url_buf, "http://127.0.0.1:{d}/form?method=post&enctype=text", .{http_port}) catch "";
        ok = url5.len > 0 && client.navigate(url5);
        if (ok) ok = clickSelectorCenter(client, "#s");
        if (ok) ok = waitForEvalTrue(client, "document.title === 'form-echo'", 100);
        if (ok) {
            ok = client.evalTrue(
                "document.getElementById('method')?.textContent === 'POST' &&\n" ++
                "  (document.getElementById('ctype')?.textContent || '').includes('text/plain') &&\n" ++
                "  document.getElementById('body')?.textContent === 'user=rui\\nlang=pt\\ngo=Send\\n'",
            );
        }
    }

    // Sub-case 6: forms-post-submit-multipart
    if (ok) {
        const url6 = std.fmt.bufPrint(&url_buf, "http://127.0.0.1:{d}/form?method=post&enctype=multipart", .{http_port}) catch "";
        ok = url6.len > 0 && client.navigate(url6);
        if (ok) ok = clickSelectorCenter(client, "#s");
        if (ok) ok = waitForEvalTrue(client, "document.title === 'form-echo'", 100);
        if (ok) {
            ok = client.evalTrue(
                "document.getElementById('method')?.textContent === 'POST' &&\n" ++
                "  (document.getElementById('ctype')?.textContent || '').includes('multipart/form-data; boundary=') &&\n" ++
                "  (document.getElementById('body')?.textContent || '').includes('Content-Disposition: form-data; name=\"user\"') &&\n" ++
                "  (document.getElementById('body')?.textContent || '').includes('rui')",
            );
        }
    }

    // Sub-case 7: forms-submit-page-js-navigates-its-own-page
    if (ok) {
        ok = client.navigate("data:text/html,<title>first</title>");
        let second = DirectCdpClient.init(std.heap.page_allocator) catch {
            recordCase(res, "forms-post-submit-demo", false);
            return;
        };
        defer second.deinit();
        if (ok) ok = second.setViewport(800, 600);
        if (ok) {
            const url7 = std.fmt.bufPrint(&url_buf, "http://127.0.0.1:{d}/form?method=get", .{http_port}) catch "";
            ok = url7.len > 0 && second.navigate(url7);
        }
        if (ok) {
            * = second.evalTrue("(() => { document.getElementById('f').submit(); return true; })()");
            ok = waitForEvalTrue(&second, "document.title === 'form-echo'", 100);
        }
        if (ok) {
            ok = second.evalTrue("document.getElementById('query')?.textContent === '?user=rui&lang=pt'") &&
                client.evalTrue("document.title === 'first'");
        }
    }

    recordCase(res, "forms-post-submit-demo", ok);
}

// ---------------------------------------------------------------------------
// 2. hit-test-demo (test/e2e/demo/hit-test-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runHitTestDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.navigate("http://127.0.0.1:8787/__fixtures/events.html");
    }
    if (ok) {
        ok = client.evalTrue("(() => { globalThis.__ks_path = []; return true; })()");
    }
    if (ok) {
        if (nid := queryNodeId(client, "#btn")) {
            if (center := getBoxCenter(client, nid)) {
                ok = dispatchClickAt(client, center.x, center.y);
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    if (ok) {
        * = usleep(50_000);
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const expected = ['window:capture','btn:target','btn:once','btn:preventDefault','body:bubble','window:bubble','target=btn'];\n" ++
            "  const path = globalThis.__ks_path;\n" ++
            "  return Array.isArray(path) && JSON.stringify(path) === JSON.stringify(expected) &&\n" ++
            "    document.querySelector('#counter').textContent === '1';\n" ++
            "})()",
        );
    }
    recordCase(res, "hit-test-demo", ok);
}

// ---------------------------------------------------------------------------
// 3. iframe-bitmap-paint (test/e2e/demo/iframe-bitmap-paint.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runIframeBitmapPaint(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.navigate("http://127.0.0.1:8787/__fixtures/iframe-bitmap.html");
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const el = document.querySelector('iframe#tgt');\n" ++
            "  if (!el) return false;\n" ++
            "  const nodeId = el._id;\n" ++
            "  if (typeof nodeId !== 'number' || nodeId <= 0) return false;\n" ++
            "  const W = 200, H = 150;\n" ++
            "  const rgba = new Uint8Array(W * H * 4);\n" ++
            "  for (let i = 0; i < rgba.length; i += 4) {\n" ++
            "    rgba[i] = 255; rgba[i + 1] = 0; rgba[i + 2] = 0; rgba[i + 3] = 255;\n" ++
            "  }\n" ++
            "  const internals = Reflect.get(globalThis, Symbol.for('kitesurf.internals'));\n" ++
            "  const dom = (typeof internals === 'object' && internals !== null) ? Reflect.get(internals, 'domDebug') : undefined;\n" ++
            "  const setIframeImage = (typeof dom === 'object' && dom !== null) ? Reflect.get(dom, 'setIframeImage') : undefined;\n" ++
            "  if (typeof setIframeImage !== 'function') return false;\n" ++
            "  const rc = setIframeImage.call(dom, nodeId, W, H, rgba);\n" ++
            "  return rc >= 0;\n" ++
            "})()",
        );
    }
    if (ok) {
        if (shot := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(shot);
            if (png := decodePng(client.alloc, shot)) {
                defer client.alloc.free(png.rgba);
                ok = pixelNear(png, 120, 95, 255, 0, 0) &&
                    pixelNear(png, 25, 25, 255, 0, 0) &&
                    pixelNear(png, 215, 165, 255, 0, 0) &&
                    pixelNear(png, 300, 95, 255, 255, 255) &&
                    pixelNear(png, 120, 200, 255, 255, 255);
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    recordCase(res, "iframe-bitmap-paint", ok);
}

// ---------------------------------------------------------------------------
// 4. iframe-content-document-demo (test/e2e/demo/iframe-content-document-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runIframeContentDocumentDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.navigate("http://127.0.0.1:8787/__fixtures/iframe-host.html");
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const f = document.querySelector('iframe[name=\"child-a\"]');\n" ++
            "  const b = document.querySelector('iframe[name=\"child-b\"]');\n" ++
            "  const cd = f && f.contentDocument;\n" ++
            "  const h1 = cd ? cd.querySelector('h1') : null;\n" ++
            "  return !!(f && f.tagName === 'IFRAME') &&\n" ++
            "    !!cd &&\n" ++
            "    !!(f && f.contentWindow) &&\n" ++
            "    /iframe-child\\.html/.test(cd.URL || '') &&\n" ++
            "    !!(h1 && h1.tagName === 'H1') &&\n" ++
            "    /child body/.test((cd.body && cd.body.textContent || '').trim()) &&\n" ++
            "    !!(b && b.contentDocument && b.contentDocument.body && b.contentDocument.body.children.length === 0) &&\n" ++
            "    !!(f && f.contentWindow && f.contentWindow.document === cd);\n" ++
            "})()",
        );
    }
    recordCase(res, "iframe-content-document-demo", ok);
}

// ---------------------------------------------------------------------------
// 5. iframe-dynamic-cdp-demo (test/e2e/demo/iframe-dynamic-cdp-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runIframeDynamicCdpDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let log = EventLog.init(client.alloc);
    defer log.deinit();

    let ok = client.setViewport(800, 600);
    if (ok) {
        const en = sendWithEvents(client, &log, "Page.enable", "{}") catch null;
        if (r := en) {
            client.alloc.free(r);
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = navigateWithEvents(client, &log, "http://127.0.0.1:8787/__fixtures/iframe-host.html");
    }
    const before_cnt = log.items.items.len;
    if (ok) {
        ok = evalTrueWithEvents(
            client,
            &log,
            "(() => {\n" ++
            "  const ifr = document.createElement('iframe');\n" ++
            "  ifr.src = '/__fixtures/iframe-child.html';\n" ++
            "  document.body.appendChild(ifr);\n" ++
            "  return true;\n" ++
            "})()",
        );
    }
    if (ok) {
        let polls: usize = 0;
        while (polls < 50) : (polls += 1) {
            let nav_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
            let nav_cnt: usize = 0;
            * = performPendingNavigation(client.session, &nav_evts, &nav_cnt);
            let ni: usize = 0;
            while (ni < nav_cnt) : (ni += 1) {
                log.record(nav_evts[ni]);
            }
            if (countEventsByMethod(&log, before_cnt, "Page.frameAttached") >= 1 &&
                countEventsByMethod(&log, before_cnt, "Page.frameNavigated") >= 1 &&
                countEventsByMethod(&log, before_cnt, "Page.frameStoppedLoading") >= 1 &&
                hasLifecycleEvent(&log, before_cnt, "init") &&
                hasLifecycleEvent(&log, before_cnt, "DOMContentLoaded") &&
                hasLifecycleEvent(&log, before_cnt, "load"))
            {
                break;
            }
            * = usleep(10_000);
        }

        ok = countEventsByMethod(&log, before_cnt, "Page.frameAttached") >= 1 &&
            countEventsByMethod(&log, before_cnt, "Page.frameNavigated") >= 1 &&
            countEventsByMethod(&log, before_cnt, "Page.frameStoppedLoading") >= 1 &&
            hasLifecycleEvent(&log, before_cnt, "init") &&
            hasLifecycleEvent(&log, before_cnt, "DOMContentLoaded") &&
            hasLifecycleEvent(&log, before_cnt, "load");
    }
    if (ok) {
        const ft = sendWithEvents(client, &log, "Page.getFrameTree", "{}") catch null;
        if (ft_res := ft) {
            defer client.alloc.free(ft_res);
            ok = std.mem.indexOf(u8, ft_res, "\"childFrames\"") != null;
        } else {
            ok = false;
        }
    }
    recordCase(res, "iframe-dynamic-cdp-demo", ok);
}

// ---------------------------------------------------------------------------
// 6. iframe-frame-tree-demo (test/e2e/demo/iframe-frame-tree-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn countOccurrences(haystack: []const u8, needle: []const u8): usize {
    if (needle.len == 0) return 0;
    let cnt: usize = 0;
    let pos: usize = 0;
    while (pos + needle.len <= haystack.len) {
        if (idx := std.mem.indexOfPos(u8, haystack, pos, needle)) {
            cnt += 1;
            pos = idx + needle.len;
        } else {
            break;
        }
    }
    return cnt;
}

fn runIframeFrameTreeDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let log = EventLog.init(client.alloc);
    defer log.deinit();

    let ok = client.setViewport(800, 600);
    if (ok) {
        const en = sendWithEvents(client, &log, "Page.enable", "{}") catch null;
        if (r := en) {
            client.alloc.free(r);
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = navigateWithEvents(client, &log, "http://127.0.0.1:8787/__fixtures/iframe-host.html");
    }
    if (ok) {
        const att_cnt = countEventsByMethod(&log, 0, "Page.frameAttached");
        const nav_cnt = countEventsByMethod(&log, 0, "Page.frameNavigated");
        ok = att_cnt >= 2 && nav_cnt >= 3;
        if (ok) {
            // Every attached frameId should have a matching frameNavigated event
            let i: usize = 0;
            while (i < log.items.items.len) : (i += 1) {
                const ev = log.items.items[i];
                if (std.mem.eql(u8, ev.method, "Page.frameAttached")) {
                    const fid = extractJsonString(ev.params, "frameId") orelse {
                        ok = false;
                        break;
                    };
                    let found_nav = false;
                    let j: usize = 0;
                    while (j < log.items.items.len) : (j += 1) {
                        const nev = log.items.items[j];
                        if (std.mem.eql(u8, nev.method, "Page.frameNavigated")) {
                            if (std.mem.indexOf(u8, nev.params, fid) != null) {
                                found_nav = true;
                                break;
                            }
                        }
                    }
                    if (!found_nav) {
                        ok = false;
                        break;
                    }
                }
            }
        }
    }
    if (ok) {
        const ft = sendWithEvents(client, &log, "Page.getFrameTree", "{}") catch null;
        if (ft_res := ft) {
            defer client.alloc.free(ft_res);
            ok = countOccurrences(ft_res, "\"parentId\":") == 2 &&
                std.mem.indexOf(u8, ft_res, "iframe-child.html") != null;
        } else {
            ok = false;
        }
    }
    if (ok) {
        const rt = sendWithEvents(client, &log, "Page.getResourceTree", "{}") catch null;
        if (rt_res := rt) {
            defer client.alloc.free(rt_res);
            ok = countOccurrences(rt_res, "\"resources\":[]") >= 3;
        } else {
            ok = false;
        }
    }
    if (ok) {
        const tgt = sendWithEvents(client, &log, "Target.getTargets", "{}") catch null;
        if (tgt_res := tgt) {
            defer client.alloc.free(tgt_res);
            ok = countOccurrences(tgt_res, "\"type\":\"iframe\"") == 2 &&
                countOccurrences(tgt_res, "\"openerFrameId\":") >= 2;
        } else {
            ok = false;
        }
    }
    recordCase(res, "iframe-frame-tree-demo", ok);
}

// ---------------------------------------------------------------------------
// 7. iframe-nested-frame-tree (test/e2e/demo/iframe-nested-frame-tree.e2e.test.ts)
// ---------------------------------------------------------------------------

fn verifyFrameStartupOrder(log: *const EventLog, frame_id: []const u8): bool {
    let stage: usize = 0;
    let i: usize = 0;
    while (i < log.items.items.len) : (i += 1) {
        const ev = log.items.items[i];
        if (std.mem.indexOf(u8, ev.params, frame_id) == null) continue;
        if (stage == 0 && std.mem.eql(u8, ev.method, "Page.frameAttached")) {
            stage = 1;
        } else if (stage == 1 && std.mem.eql(u8, ev.method, "Page.frameStartedLoading")) {
            stage = 2;
        } else if (stage == 2 && std.mem.eql(u8, ev.method, "Page.frameNavigated")) {
            stage = 3;
        } else if (stage == 3 && std.mem.eql(u8, ev.method, "Page.lifecycleEvent")) {
            if (nm := extractJsonString(ev.params, "name")) {
                if (std.mem.eql(u8, nm, "init")) {
                    stage = 4;
                    break;
                }
            }
        }
    }
    return stage == 4;
}

fn runIframeNestedFrameTree(client: *DirectCdpClient, res: *SuiteResult) {
    let log = EventLog.init(client.alloc);
    defer log.deinit();

    let ok = client.setViewport(800, 600);
    if (ok) {
        const en = sendWithEvents(client, &log, "Page.enable", "{}") catch null;
        if (r := en) {
            client.alloc.free(r);
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = navigateWithEvents(client, &log, "http://127.0.0.1:8787/__fixtures/iframe-nested-l1.html");
    }
    if (ok) {
        const att_cnt = countEventsByMethod(&log, 0, "Page.frameAttached");
        const stop_cnt = countEventsByMethod(&log, 0, "Page.frameStoppedLoading");
        ok = att_cnt >= 2 && stop_cnt >= 2;
    }
    if (ok) {
        const ft = sendWithEvents(client, &log, "Page.getFrameTree", "{}") catch null;
        if (ft_res := ft) {
            defer client.alloc.free(ft_res);
            ok = std.mem.indexOf(u8, ft_res, "iframe-nested-l1.html") != null &&
                std.mem.indexOf(u8, ft_res, "iframe-nested-l2.html") != null &&
                std.mem.indexOf(u8, ft_res, "iframe-nested-l3.html") != null &&
                countOccurrences(ft_res, "\"parentId\":") == 2;
            if (ok) {
                // Verify startup order for all attached child frames
                let i: usize = 0;
                while (i < log.items.items.len) : (i += 1) {
                    const ev = log.items.items[i];
                    if (std.mem.eql(u8, ev.method, "Page.frameAttached")) {
                        if (fid := extractJsonString(ev.params, "frameId")) {
                            if (!verifyFrameStartupOrder(&log, fid)) {
                                ok = false;
                                break;
                            }
                        }
                    }
                }
            }
        } else {
            ok = false;
        }
    }

    // Cycle fixture terminates at MAX_IFRAME_DEPTH (2 <= frames <= 10)
    if (ok) {
        let cycle_client = DirectCdpClient.init(std.heap.page_allocator) catch {
            recordCase(res, "iframe-nested-frame-tree", false);
            return;
        };
        defer cycle_client.deinit();
        ok = cycle_client.setViewport(800, 600) &&
            cycle_client.navigate("http://127.0.0.1:8787/__fixtures/iframe-cycle.html");
        if (ok) {
            const cft = cycle_client.send("Page.getFrameTree", "{}") catch null;
            if (cft_res := cft) {
                defer cycle_client.alloc.free(cft_res);
                const child_cnt = countOccurrences(cft_res, "\"parentId\":");
                const total_frames = 1 + child_cnt;
                ok = total_frames >= 2 && total_frames <= 10;
            } else {
                ok = false;
            }
        }
    }

    recordCase(res, "iframe-nested-frame-tree", ok);
}

// ---------------------------------------------------------------------------
// 8. img-load-events-demo (test/e2e/demo/img-load-events-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runImgLoadEventsDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.navigate("http://127.0.0.1:8787/__fixtures/img-load-events.html");
    }
    if (ok) {
        ok = waitForEvalTrue(
            client,
            "document.getElementById('frame')?.dataset.imageLoaded === 'true' &&\n" ++
            "  Array.isArray(window.__probe?.events) &&\n" ++
            "  window.__probe.events.includes('good-load') &&\n" ++
            "  window.__probe.events.includes('bad-error') &&\n" ++
            "  window.__probe.events.includes('good-decoded')",
            300,
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const ev = window.__probe?.events || [];\n" ++
            "  const loadDims = window.__probe?.loadDims || null;\n" ++
            "  const good = document.getElementById('good');\n" ++
            "  const bad = document.getElementById('bad');\n" ++
            "  return document.getElementById('frame')?.dataset.imageLoaded === 'true' &&\n" ++
            "    ev.includes('good-load') &&\n" ++
            "    Array.isArray(loadDims) && loadDims[0] === 7 && loadDims[1] === 4 &&\n" ++
            "    good.complete === true && good.naturalWidth === 7 && good.naturalHeight === 4 &&\n" ++
            "    typeof good.currentSrc === 'string' && good.currentSrc.endsWith('/__fixtures/tiny.png') &&\n" ++
            "    ev.includes('bad-error') && !ev.includes('bad-load-UNEXPECTED') &&\n" ++
            "    bad.complete === true && bad.naturalWidth === 0 && bad.naturalHeight === 0 &&\n" ++
            "    window.__probe?.emptyComplete === true &&\n" ++
            "    ev.includes('good-decoded');\n" ++
            "})()",
        );
    }
    recordCase(res, "img-load-events-demo", ok);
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
    runFormsPostSubmitDemo(&client, res);
    runHitTestDemo(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runIframeBitmapPaint(&client, res);
    runIframeContentDocumentDemo(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runIframeDynamicCdpDemo(&client, res);
    runIframeFrameTreeDemo(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runIframeNestedFrameTree(&client, res);
    runImgLoadEventsDemo(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 70 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
