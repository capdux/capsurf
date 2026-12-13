// test/e2e/cp/test_direct_cdp_e2e_batch74.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 74 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 11 demo E2E suites:
//   1. network-ua-override-demo (test/e2e/demo/network-ua-override-demo.e2e.test.ts)
//   2. layout-cheap-demo (test/e2e/demo/layout-cheap-demo.e2e.test.ts)
//   3. font-face-unicode-range-demo (test/e2e/demo/font-face-unicode-range-demo.e2e.test.ts)
//   4. font-face-variable-demo (test/e2e/demo/font-face-variable-demo.e2e.test.ts)
//   5. font-heavy (test/e2e/demo/font-heavy.e2e.test.ts - 2 tests)
//   6. page-renderer-cjk (test/e2e/demo/page-renderer-cjk.e2e.test.ts)
//   7. page-renderer-emoji (test/e2e/demo/page-renderer-emoji.e2e.test.ts)
//   8. page-renderer-parity (test/e2e/demo/page-renderer-parity.e2e.test.ts)
//   9. page-renderer-pdf (test/e2e/demo/page-renderer-pdf.e2e.test.ts)
//  10. page-renderer-relaunch (test/e2e/demo/page-renderer-relaunch.e2e.test.ts)
//  11. page-renderer-screencast (test/e2e/demo/page-renderer-screencast.e2e.test.ts)

import { DirectCdpClient } from "./direct_cdp.cp";
import { CdpRequest, CdpEvent, MAX_CDP_EVENTS } from "../../../src/cdp/types.cp";
import { CdpDispatcher } from "../../../src/cdp/dispatch.cp";
import { performPendingNavigation } from "../../../src/cdp/page.cp";
import { PngCodec } from "../../../src/render/png.cp";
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

// ---------------------------------------------------------------------------
// Event capture & timer pumping helpers
// ---------------------------------------------------------------------------

fn collectEvents(
    client: *DirectCdpClient,
    src_evts: *[MAX_CDP_EVENTS]CdpEvent,
    src_cnt: usize,
    evt_methods: *[MAX_CAPTURED_EVENTS][]u8,
    evt_params: *[MAX_CAPTURED_EVENTS][]u8,
    evt_total: *usize,
) {
    let i: usize = 0;
    while (i < src_cnt) : (i += 1) {
        if (evt_total.* < MAX_CAPTURED_EVENTS) {
            evt_methods[evt_total.*] = client.alloc.dupe(u8, src_evts[i].method) catch "";
            evt_params[evt_total.*] = client.alloc.dupe(u8, src_evts[i].params_json) catch "";
            evt_total.* += 1;
        }
    }
}

fn drainScriptEvents(
    client: *DirectCdpClient,
    evt_methods: *[MAX_CAPTURED_EVENTS][]u8,
    evt_params: *[MAX_CAPTURED_EVENTS][]u8,
    evt_total: *usize,
) {
    let script_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    const sc_cnt = client.session.pollScriptEvents(&script_evts);
    collectEvents(client, &script_evts, sc_cnt, evt_methods, evt_params, evt_total);
}

fn freeEvents(
    alloc: std.mem.Allocator,
    evt_methods: *[MAX_CAPTURED_EVENTS][]u8,
    evt_params: *[MAX_CAPTURED_EVENTS][]u8,
    evt_total: usize,
) {
    let i: usize = 0;
    while (i < evt_total) : (i += 1) {
        if (evt_methods[i].len > 0) alloc.free(evt_methods[i]);
        if (evt_params[i].len > 0) alloc.free(evt_params[i]);
    }
}

fn pumpTimersAndNav(
    client: *DirectCdpClient,
    sleep_us: u32,
    evt_methods: *[MAX_CAPTURED_EVENTS][]u8,
    evt_params: *[MAX_CAPTURED_EVENTS][]u8,
    evt_total: *usize,
) {
    * = usleep(sleep_us);
    client.session.ctx.drainJobs();
    drainScriptEvents(client, evt_methods, evt_params, evt_total);
    let nav_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let nav_evt_cnt: usize = 0;
    * = performPendingNavigation(client.session, &nav_evts, &nav_evt_cnt);
    collectEvents(client, &nav_evts, nav_evt_cnt, evt_methods, evt_params, evt_total);
    drainScriptEvents(client, evt_methods, evt_params, evt_total);
}

fn pumpSimple(client: *DirectCdpClient, sleep_us: u32) {
    * = usleep(sleep_us);
    client.session.ctx.drainJobs();
    let nav_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let nav_evt_cnt: usize = 0;
    * = performPendingNavigation(client.session, &nav_evts, &nav_evt_cnt);
}

fn sendWithEvents(
    client: *DirectCdpClient,
    method: []const u8,
    params_json: []const u8,
    evt_methods: *[MAX_CAPTURED_EVENTS][]u8,
    evt_params: *[MAX_CAPTURED_EVENTS][]u8,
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
    if (!resp.isOk()) {
        return error.CdpCommandFailed;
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
    evt_methods: *[MAX_CAPTURED_EVENTS][]u8,
    evt_params: *[MAX_CAPTURED_EVENTS][]u8,
    evt_total: *usize,
): bool {
    let buf: [1024]u8 = [0; 1024];
    const params = std.fmt.bufPrint(&buf, "{{\"url\":\"{s}\"}}", .{url}) catch return false;
    const res = sendWithEvents(client, "Page.navigate", params, evt_methods, evt_params, evt_total) catch return false;
    client.alloc.free(res);
    return true;
}

// ---------------------------------------------------------------------------
// JSON & PNG helpers
// ---------------------------------------------------------------------------

struct DecodedPng {
    width: u32,
    height: u32,
    rgba: []u8,
}

struct Rgb {
    r: u8,
    g: u8,
    b: u8,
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
    const raw = inflate(idat.items) ?? return null;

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

fn extractJsonString(json: []const u8, key: []const u8): ([]const u8)? {
    let pat_buf: [128]u8 = undefined;
    const pat = std.fmt.bufPrint(&pat_buf, "\"{s}\":\"", .{key}) catch return null;
    const pos = std.mem.indexOf(u8, json, pat) ?? return null;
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

fn extractJsonInt(json: []const u8, key: []const u8): i64? {
    let pat_buf: [128]u8 = undefined;
    const pat = std.fmt.bufPrint(&pat_buf, "\"{s}\":", .{key}) catch return null;
    const pos = std.mem.indexOf(u8, json, pat) ?? return null;
    let i = pos + pat.len;
    while (i < json.len && (json[i] == ' ' || json[i] == '\t')) : (i += 1) {}
    if (i >= json.len) return null;
    let neg = false;
    if (json[i] == '-') {
        neg = true;
        i += 1;
    }
    const start = i;
    while (i < json.len && json[i] >= '0' && json[i] <= '9') : (i += 1) {}
    if (i == start) return null;
    const val = std.fmt.parseInt(i64, json[start..i], 10) catch return null;
    return if (neg) -val else val;
}

fn decodeBase64Alloc(alloc: std.mem.Allocator, b64: []const u8): ([]u8)? {
    const dec_len = std.base64.standard.Decoder.calcSizeForSlice(b64) catch return null;
    const out = alloc.alloc(u8, dec_len) catch return null;
    std.base64.standard.Decoder.decode(out, b64) catch {
        alloc.free(out);
        return null;
    };
    return out;
}

fn encodeBase64Alloc(alloc: std.mem.Allocator, raw: []const u8): ([]u8)? {
    const enc_len = std.base64.standard.Encoder.calcSize(raw.len);
    const out = alloc.alloc(u8, enc_len) catch return null;
    const res = std.base64.standard.Encoder.encode(out, raw);
    if (res.len == out.len) return out;
    const shrunk = alloc.dupe(u8, res) catch {
        alloc.free(out);
        return null;
    };
    alloc.free(out);
    return shrunk;
}

fn captureScreenshotPng(client: *DirectCdpClient, alloc: std.mem.Allocator): ([]u8)? {
    const res = client.send("Page.captureScreenshot", "{\"format\":\"png\"}") catch return null;
    defer client.alloc.free(res);
    const b64 = extractJsonString(res, "data") ?? return null;
    return decodeBase64Alloc(alloc, b64);
}

fn captureClippedScreenshotPng(
    client: *DirectCdpClient,
    alloc: std.mem.Allocator,
    x: u32,
    y: u32,
    w: u32,
    h: u32,
): ([]u8)? {
    let buf: [256]u8 = undefined;
    const params = std.fmt.bufPrint(
        &buf,
        "{{\"format\":\"png\",\"clip\":{{\"x\":{d},\"y\":{d},\"width\":{d},\"height\":{d},\"scale\":1}}}}",
        .{ x, y, w, h },
    ) catch return null;
    const res = client.send("Page.captureScreenshot", params) catch return null;
    defer client.alloc.free(res);
    const b64 = extractJsonString(res, "data") ?? return null;
    return decodeBase64Alloc(alloc, b64);
}

fn samplePng(png: DecodedPng, x: u32, y: u32): Rgb? {
    if (x >= png.width || y >= png.height) return null;
    const idx: usize = (@as(usize, y) * @as(usize, png.width) + @as(usize, x)) * 4;
    return Rgb{
        r: png.rgba[idx],
        g: png.rgba[idx + 1],
        b: png.rgba[idx + 2],
    };
}

fn nearRgb(got: Rgb, wr: u8, wg: u8, wb: u8, tol: i32): bool {
    const dr: i32 = @intCast(@abs(@as(i32, got.r) - @as(i32, wr)));
    const dg: i32 = @intCast(@abs(@as(i32, got.g) - @as(i32, wg)));
    const db: i32 = @intCast(@abs(@as(i32, got.b) - @as(i32, wb)));
    return dr <= tol && dg <= tol && db <= tol;
}

fn sampleNear(png: DecodedPng, x: u32, y: u32, wr: u8, wg: u8, wb: u8, tol: i32): bool {
    if (px := samplePng(png, x, y)) {
        return nearRgb(px, wr, wg, wb, tol);
    }
    return false;
}

fn sendCmdOk(client: *DirectCdpClient, method: []const u8, params: []const u8): bool {
    const send_fn = DirectCdpClient.send;
    const res = send_fn(client, method, params) catch return false;
    client.alloc.free(res);
    return true;
}

// ---------------------------------------------------------------------------
// 1. network-ua-override-demo (test/e2e/demo/network-ua-override-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runNetworkUaOverrideDemo(client: *DirectCdpClient, res: *SuiteResult) {
    const ECHO = "http://127.0.0.1:8787/__fixtures/echo-headers.html";
    const UA = "KitesurfOverride/9.9 (e2e test)";
    const ALIAS_UA = "KitesurfEmulationAlias/1.1";

    let ok = client.setViewport(1280, 720);
    if (ok) {
        ok = sendCmdOk(client, "Network.setUserAgentOverride", "{\"userAgent\":\"KitesurfOverride/9.9 (e2e test)\"}");
    }
    if (ok) {
        ok = client.navigate(ECHO);
    }
    if (ok) {
        let round: usize = 0;
        let ready = false;
        while (round < 200) : (round += 1) {
            pumpSimple(client, 20_000);
            if (client.evalTrue("!!globalThis.__ks_doc_headers && !!globalThis.__ks_fetch_headers")) {
                ready = true;
                break;
            }
        }
        ok = ready;
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const ua = '" ++ UA ++ "';\n" ++
            "  return globalThis.__ks_doc_headers['user-agent'] === ua &&\n" ++
            "    globalThis.__ks_fetch_headers['user-agent'] === ua &&\n" ++
            "    navigator.userAgent === ua;\n" ++
            "})()",
        );
    }

    if (ok) {
        ok = sendCmdOk(client, "Emulation.setUserAgentOverride", "{\"userAgent\":\"KitesurfEmulationAlias/1.1\"}");
    }
    if (ok) {
        ok = client.navigate(ECHO);
    }
    if (ok) {
        pumpSimple(client, 30_000);
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const ua = '" ++ ALIAS_UA ++ "';\n" ++
            "  return globalThis.__ks_doc_headers && globalThis.__ks_doc_headers['user-agent'] === ua &&\n" ++
            "    navigator.userAgent === ua;\n" ++
            "})()",
        );
    }

    if (ok) {
        ok = sendCmdOk(client, "Network.setUserAgentOverride", "{\"userAgent\":\"\"}");
    }
    if (ok) {
        ok = client.navigate(ECHO);
    }
    if (ok) {
        pumpSimple(client, 30_000);
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const docUa = globalThis.__ks_doc_headers && globalThis.__ks_doc_headers['user-agent'];\n" ++
            "  return typeof docUa === 'string' && docUa.includes('Mozilla/5.0') &&\n" ++
            "    navigator.userAgent.includes('CapSurf/1.0.0');\n" ++
            "})()",
        );
    }

    recordCase(res, "network-ua-override-demo", ok);
}

// ---------------------------------------------------------------------------
// 2. layout-cheap-demo (test/e2e/demo/layout-cheap-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runLayoutCheapDemo(client: *DirectCdpClient, res: *SuiteResult) {
    const html =
        "<!doctype html>\n" ++
        "<html><head><title>cheap layout</title></head><body>\n" ++
        "<h1 id=\"h\">Top heading</h1>\n" ++
        "<p id=\"p\">Paragraph one with <span id=\"s\">inline span</span> inside.</p>\n" ++
        "<div id=\"d\">Box element</div>\n" ++
        "</body></html>\n";

    let ok = client.setViewport(1280, 720);
    if (ok) {
        const off_res = client.send("Kitesurf.setLayoutMode", "{\"mode\":\"off\"}") catch "";
        if (off_res.len > 0) {
            ok = std.mem.indexOf(u8, off_res, "\"mode\":\"off\"") != null;
            client.alloc.free(off_res);
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = client.setContent(html);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const h = document.getElementById('h')?.getBoundingClientRect();\n" ++
            "  const p = document.getElementById('p')?.getBoundingClientRect();\n" ++
            "  const s = document.getElementById('s')?.getBoundingClientRect();\n" ++
            "  const d = document.getElementById('d')?.getBoundingClientRect();\n" ++
            "  return !!h && h.height > 0 && !!p && p.height > 0 && !!d && d.height > 0 &&\n" ++
            "    p.y > h.y && d.y > p.y && !!s && Math.abs(s.y - p.y) < 32;\n" ++
            "})()",
        );
    }
    if (ok) {
        ok = sendCmdOk(client, "Kitesurf.setLayoutMode", "{\"mode\":\"full\"}");
    }
    if (ok) {
        ok = client.setContent(html);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const h = document.getElementById('h').getBoundingClientRect();\n" ++
            "  const p = document.getElementById('p').getBoundingClientRect();\n" ++
            "  return h.height > 0 && p.height > 0;\n" ++
            "})()",
        );
    }
    if (ok) {
        const mode_res = client.send("Kitesurf.getLayoutMode", "{}") catch "";
        if (mode_res.len > 0) {
            ok = std.mem.indexOf(u8, mode_res, "\"mode\":\"full\"") != null;
            client.alloc.free(mode_res);
        } else {
            ok = false;
        }
    }
    recordCase(res, "layout-cheap-demo", ok);
}

// ---------------------------------------------------------------------------
// 3. font-face-unicode-range-demo (test/e2e/demo/font-face-unicode-range-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runFontFaceUnicodeRangeDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(1280, 720);
    if (ok) {
        ok = client.navigate("http://127.0.0.1:8787/__fixtures/font-face-unicode-range.html");
    }
    let found_range_font = false;
    if (ok) {
        pumpSimple(client, 25_000);
        const deadline = nowMs() + 15_000;
        while (nowMs() < deadline) {
            const dump = client.send("Kitesurf.getFontFaces", "{}") catch "";
            if (dump.len > 0) {
                const has_fam = std.mem.indexOf(u8, dump, "RangeFont") != null;
                const has_cnt = std.mem.indexOf(u8, dump, "\\\"faceCount\\\":2") != null ||
                    std.mem.indexOf(u8, dump, "\"faceCount\":2") != null;
                client.alloc.free(dump);
                if (has_fam && has_cnt) {
                    found_range_font = true;
                    break;
                }
            }
            pumpSimple(client, 25_000);
        }
        ok = found_range_font;
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const w = (id) => document.getElementById(id).getBoundingClientRect().width;\n" ++
            "  const target = w('target');\n" ++
            "  const control = w('control');\n" ++
            "  const cyr = w('cyr');\n" ++
            "  return target > 0 && control > 0 && cyr > 0 && Math.abs(target - control) >= 30;\n" ++
            "})()",
        );
    }
    recordCase(res, "font-face-unicode-range-demo", ok);
}

// ---------------------------------------------------------------------------
// 4. font-face-variable-demo (test/e2e/demo/font-face-variable-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runFontFaceVariableDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(1280, 720);
    if (ok) {
        ok = client.navigate("http://127.0.0.1:8787/__fixtures/font-face-variable.html");
    }
    if (ok) {
        let round: usize = 0;
        let ready = false;
        while (round < 200) : (round += 1) {
            pumpSimple(client, 20_000);
            if (client.evalTrue("document.fonts.ready.then(() => true)")) {
                ready = true;
                break;
            }
        }
        ok = ready;
    }
    if (ok) {
        const dump = client.send("Kitesurf.getFontFaces", "{}") catch "";
        if (dump.len > 0) {
            const has_var = std.mem.indexOf(u8, dump, "VarProbe") != null;
            const has_cnt = std.mem.indexOf(u8, dump, "\\\"faceCount\\\":1") != null ||
                std.mem.indexOf(u8, dump, "\"faceCount\":1") != null;
            const has_wght = std.mem.indexOf(u8, dump, "\\\"hasWghtAxis\\\":true") != null ||
                std.mem.indexOf(u8, dump, "\"hasWghtAxis\":true") != null;
            const has_w400 = std.mem.indexOf(u8, dump, "\\\"weight\\\":400") != null ||
                std.mem.indexOf(u8, dump, "\"weight\":400") != null;
            client.alloc.free(dump);
            ok = has_var && has_cnt && has_wght && has_w400;
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const w = (id) => document.getElementById(id).getBoundingClientRect().width;\n" ++
            "  const w100 = w('w100');\n" ++
            "  const w400 = w('w400');\n" ++
            "  const w900 = w('w900');\n" ++
            "  return w100 > 0 && w400 > 0 && w900 > 0 &&\n" ++
            "    (w400 - w100 >= 2) && (w900 - w400 >= 2);\n" ++
            "})()",
        );
    }
    recordCase(res, "font-face-variable-demo", ok);
}

// ---------------------------------------------------------------------------
// 5. font-heavy (test/e2e/demo/font-heavy.e2e.test.ts - 2 tests)
// ---------------------------------------------------------------------------

fn runFontHeavyEagerness(client: *DirectCdpClient, res: *SuiteResult) {
    let evt_methods: [MAX_CAPTURED_EVENTS][]u8 = [""; MAX_CAPTURED_EVENTS];
    let evt_params: [MAX_CAPTURED_EVENTS][]u8 = [""; MAX_CAPTURED_EVENTS];
    let evt_total: usize = 0;
    defer freeEvents(client.alloc, &evt_methods, &evt_params, evt_total);

    let ok = client.setViewport(1280, 720);
    if (ok) {
        const r = sendWithEvents(client, "Network.enable", "{}", &evt_methods, &evt_params, &evt_total) catch {
            recordCase(res, "font-heavy-eagerness", false);
            return;
        };
        client.alloc.free(r);
    }
    if (ok) {
        ok = navigateWithEvents(
            client,
            "http://127.0.0.1:8787/__fixtures/font-heavy.html?declared=12&used=3",
            &evt_methods,
            &evt_params,
            &evt_total,
        );
    }
    if (ok) {
        let round: usize = 0;
        while (round < 25) : (round += 1) {
            pumpTimersAndNav(client, 30_000, &evt_methods, &evt_params, &evt_total);
        }
        if (png_bytes := captureScreenshotPng(client, client.alloc)) {
            client.alloc.free(png_bytes);
        } else {
            ok = false;
        }
    }
    if (ok) {
        const mem = client.send("Kitesurf.getMemoryStats", "{}") catch "";
        if (mem.len > 0) {
            client.alloc.free(mem);
        } else {
            ok = false;
        }
    }
    if (ok) {
        let seen_urls: [16][]const u8 = [""; 16];
        let seen_count: usize = 0;
        let i: usize = 0;
        while (i < evt_total) : (i += 1) {
            if (std.mem.eql(u8, evt_methods[i], "Network.requestWillBeSent")) {
                if (url := extractJsonString(evt_params[i], "url")) {
                    if (std.mem.indexOf(u8, url, "noto-var-latin-subset.woff2") != null) {
                        let dup = false;
                        let j: usize = 0;
                        while (j < seen_count) : (j += 1) {
                            if (std.mem.eql(u8, seen_urls[j], url)) {
                                dup = true;
                                break;
                            }
                        }
                        if (!dup && seen_count < 16) {
                            seen_urls[seen_count] = url;
                            seen_count += 1;
                        }
                    }
                }
            }
        }
        ok = seen_count > 0 && seen_count <= 3;
    }
    recordCase(res, "font-heavy-eagerness", ok);
}

fn runFontHeavyLazyHook(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(1280, 720);
    if (ok) {
        ok = client.navigate("http://127.0.0.1:8787/__fixtures/font-heavy.html?declared=1&used=1");
    }
    if (ok) {
        pumpSimple(client, 50_000);
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  const g = Reflect.get(globalThis, Symbol.for('kitesurf.internals'));\n" ++
            "  if (typeof g !== 'object' || g === null) return false;\n" ++
            "  const hooksPresent = typeof Reflect.get(g, 'fontsReady') === 'function' &&\n" ++
            "    typeof Reflect.get(g, 'fontsInflightCount') === 'function';\n" ++
            "  let inflight = 2;\n" ++
            "  let resolveGate;\n" ++
            "  const gate = new Promise((r) => { resolveGate = r; });\n" ++
            "  Reflect.set(g, 'fontsInflightCount', () => inflight);\n" ++
            "  Reflect.set(g, 'fontsReady', () => gate);\n" ++
            "  const fonts = document.fonts;\n" ++
            "  const statusWhileLoading = fonts.status;\n" ++
            "  let resolved = false;\n" ++
            "  const readyPromise = fonts.ready.then(() => { resolved = true; });\n" ++
            "  await Promise.resolve();\n" ++
            "  const settledEarly = resolved;\n" ++
            "  inflight = 0;\n" ++
            "  resolveGate();\n" ++
            "  await readyPromise;\n" ++
            "  const statusAfter = fonts.status;\n" ++
            "  return hooksPresent === true &&\n" ++
            "    statusWhileLoading === 'loading' &&\n" ++
            "    settledEarly === false &&\n" ++
            "    statusAfter === 'loaded';\n" ++
            "})()",
        );
    }
    recordCase(res, "font-heavy-lazy-hook", ok);
}

// ---------------------------------------------------------------------------
// 6. page-renderer-cjk (test/e2e/demo/page-renderer-cjk.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runPageRendererCjk(client: *DirectCdpClient, res: *SuiteResult) {
    const html =
        "<!doctype html>\n" ++
        "<html><body style=\"margin:0;background:#fff\">\n" ++
        "<div style=\"font-size:64px;line-height:80px;color:#000\" id=\"row\">\n" ++
        "数学の賞フィールズ賞は数学者に授与される\n" ++
        "</div>\n" ++
        "</body></html>";

    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(html);
    }
    if (ok) {
        if (png_bytes := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(png_bytes);
            if (dec_buf := decodePng(client.alloc, png_bytes)) {
                defer client.alloc.free(dec_buf.rgba);
                const info = client.send("Kitesurf.getRendererInfo", "{}") catch "";
                if (info.len > 0) {
                    const fr = extractJsonInt(info, "framesRendered") ?? 0;
                    client.alloc.free(info);
                    if (fr < 1) ok = false;
                } else {
                    ok = false;
                }

                let ink: usize = 0;
                const rows: u32 = if (dec_buf.height < 180) dec_buf.height else 180;
                let y: u32 = 0;
                while (y < rows) : (y += 1) {
                    let x: u32 = 0;
                    while (x < dec_buf.width) : (x += 1) {
                        if (px := samplePng(dec_buf, x, y)) {
                            if (px.r < 100 && px.g < 100 && px.b < 100) ink += 1;
                        }
                    }
                }
                if (ink <= 2000) ok = false;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    recordCase(res, "page-renderer-cjk", ok);
}

// ---------------------------------------------------------------------------
// 7. page-renderer-emoji (test/e2e/demo/page-renderer-emoji.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runPageRendererEmoji(client: *DirectCdpClient, res: *SuiteResult) {
    const html =
        "<!doctype html>\n" ++
        "<html><body style=\"margin:0;background:#fff\">\n" ++
        "<div style=\"font-size:64px;line-height:80px;font-family:sans-serif\" id=\"row\">\n" ++
        "😀🔥🍕❤️\n" ++
        "</div>\n" ++
        "</body></html>";

    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(html);
    }
    if (ok) {
        pumpSimple(client, 100_000);
        if (png_bytes := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(png_bytes);
            if (dec_buf := decodePng(client.alloc, png_bytes)) {
                defer client.alloc.free(dec_buf.rgba);
                const info = client.send("Kitesurf.getRendererInfo", "{}") catch "";
                if (info.len > 0) {
                    const fr = extractJsonInt(info, "framesRendered") ?? 0;
                    client.alloc.free(info);
                    if (fr < 1) ok = false;
                } else {
                    ok = false;
                }

                let colorful: usize = 0;
                const rows: u32 = if (dec_buf.height < 90) dec_buf.height else 90;
                let y: u32 = 0;
                while (y < rows) : (y += 1) {
                    let x: u32 = 0;
                    while (x < dec_buf.width) : (x += 1) {
                        if (px := samplePng(dec_buf, x, y)) {
                            const max_c = @max(px.r, @max(px.g, px.b));
                            const min_c = @min(px.r, @min(px.g, px.b));
                            if (max_c - min_c > 60) colorful += 1;
                        }
                    }
                }
                if (colorful <= 500) ok = false;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    recordCase(res, "page-renderer-emoji", ok);
}

// ---------------------------------------------------------------------------
// 8. page-renderer-parity (test/e2e/demo/page-renderer-parity.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runPageRendererParity(client: *DirectCdpClient, res: *SuiteResult) {
    const SIDE: usize = 48;
    let rgba = client.alloc.alloc(u8, SIDE * SIDE * 4) catch {
        recordCase(res, "page-renderer-parity", false);
        return;
    };
    defer client.alloc.free(rgba);

    let py: usize = 0;
    while (py < SIDE) : (py += 1) {
        let px: usize = 0;
        while (px < SIDE) : (px += 1) {
            const idx = (py * SIDE + px) * 4;
            rgba[idx] = @truncate((px * 7) % 256);
            rgba[idx + 1] = @truncate((py * 11) % 256);
            rgba[idx + 2] = @truncate(((px + py) * 5) % 256);
            rgba[idx + 3] = 255;
        }
    }

    const encoded_png = PngCodec.encodeRgbaWithLevel(rgba, SIDE, SIDE, 6);
    if (encoded_png.len == 0) {
        recordCase(res, "page-renderer-parity", false);
        return;
    }
    const img_b64_opt = encodeBase64Alloc(client.alloc, encoded_png);
    if (img_b64_opt == null) {
        recordCase(res, "page-renderer-parity", false);
        return;
    }
    const img_b64 = img_b64_opt.?;
    defer client.alloc.free(img_b64);

    const html = std.fmt.allocPrint(
        client.alloc,
        "<!doctype html>\n" ++
        "<html><head><meta charset=\"utf-8\"><title>parity</title>\n" ++
        "<style>\n" ++
        "  body {{ margin: 0; padding: 20px; font-family: sans-serif; background: #f6f7f8; color: #1c2733; }}\n" ++
        "  h1 {{ color: #b03030; font-size: 26px; margin: 0 0 10px 0; }}\n" ++
        "  .grad {{ width: 240px; height: 60px; background: linear-gradient(90deg, #2244cc, #22cc66); border-radius: 8px; }}\n" ++
        "  .boxes {{ display: flex; gap: 10px; margin-top: 14px; }}\n" ++
        "  .box {{ width: 90px; height: 56px; background: #e8b23a; border: 3px solid #444; box-shadow: 4px 4px 6px rgba(0,0,0,0.35); }}\n" ++
        "  .box.b {{ background: #3a8fe8; border-radius: 12px; }}\n" ++
        "  img {{ display: block; margin-top: 14px; image-rendering: auto; }}\n" ++
        "</style></head>\n" ++
        "<body>\n" ++
        "  <h1>pageRenderer parity fixture</h1>\n" ++
        "  <p>Glyph runs, gradients, borders, shadows, and an out-of-band image.</p>\n" ++
        "  <div class=\"grad\"></div>\n" ++
        "  <div class=\"boxes\"><div class=\"box\"></div><div class=\"box b\"></div></div>\n" ++
        "  <img id=\"pat\" width=\"48\" height=\"48\" src=\"data:image/png;base64,{s}\">\n" ++
        "</body></html>",
        .{img_b64},
    ) catch {
        recordCase(res, "page-renderer-parity", false);
        return;
    };
    defer client.alloc.free(html);

    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(html);
    }
    if (ok) {
        pumpSimple(client, 100_000);
        if (full_png := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(full_png);

            const info = client.send("Kitesurf.getRendererInfo", "{}") catch "";
            if (info.len > 0) {
                const has_en = std.mem.indexOf(u8, info, "\"enabled\":true") != null;
                const fr = extractJsonInt(info, "framesRendered") ?? 0;
                client.alloc.free(info);
                if (!has_en || fr < 1) ok = false;
            } else {
                ok = false;
            }

            if (ok) {
                if (clip_png := captureClippedScreenshotPng(client, client.alloc, 10, 10, 200, 120)) {
                    defer client.alloc.free(clip_png);
                    if (clip_dec := decodePng(client.alloc, clip_png)) {
                        defer client.alloc.free(clip_dec.rgba);
                        if (clip_dec.width != 200 || clip_dec.height != 120) ok = false;
                    } else {
                        ok = false;
                    }
                } else {
                    ok = false;
                }
            }

            if (ok) {
                if (dec_buf := decodePng(client.alloc, full_png)) {
                    defer client.alloc.free(dec_buf.rgba);
                    if (dec_buf.width != 800 || dec_buf.height != 600) ok = false;

                    let heading_ink: usize = 0;
                    let y: u32 = 25;
                    while (y < 50) : (y += 1) {
                        let x: u32 = 20;
                        while (x < 400) : (x += 1) {
                            if (!sampleNear(dec_buf, x, y, 246, 247, 248, 24)) heading_ink += 1;
                        }
                    }
                    if (heading_ink <= 200) ok = false;

                    if (!sampleNear(dec_buf, 780, 580, 246, 247, 248, 12)) ok = false;

                    let grad_sx: u32 = 30;
                    let grad_sy: u32 = 145;
                    if (grad_res := client.eval("(() => { const r = document.querySelector('.grad').getBoundingClientRect(); return { left: Math.round(r.left), top: Math.round(r.top), height: Math.round(r.height) }; })()") catch null) {
                        defer client.alloc.free(grad_res);
                        if (gl_v := extractJsonInt(grad_res, "left")) {
                            if (gt_v := extractJsonInt(grad_res, "top")) {
                                if (gh_v := extractJsonInt(grad_res, "height")) {
                                    grad_sx = @as(u32, @intCast(@max(0, gl_v + 12)));
                                    grad_sy = @as(u32, @intCast(@max(0, gt_v + @divTrunc(gh_v, 2))));
                                }
                            }
                        }
                    }

                    if (gl := samplePng(dec_buf, grad_sx, grad_sy)) {
                        if (!(gl.b > 120 && gl.b > gl.g)) ok = false;
                    } else {
                        ok = false;
                    }

                    let patterned: usize = 0;
                    let iy: u32 = 170;
                    while (iy < 340) : (iy += 1) {
                        let ix: u32 = 15;
                        while (ix < 80) : (ix += 1) {
                            if (px := samplePng(dec_buf, ix, iy)) {
                                const max_c = @max(px.r, @max(px.g, px.b));
                                const min_c = @min(px.r, @min(px.g, px.b));
                                if (max_c - min_c > 40) patterned += 1;
                            }
                        }
                    }
                    if (patterned <= 300) ok = false;
                } else {
                    ok = false;
                }
            }
        } else {
            ok = false;
        }
    }
    recordCase(res, "page-renderer-parity", ok);
}

// ---------------------------------------------------------------------------
// 9. page-renderer-pdf (test/e2e/demo/page-renderer-pdf.e2e.test.ts)
// ---------------------------------------------------------------------------

fn parsePdfPageCount(pdf: []const u8): usize {
    const marker = "/Count ";
    let pos: usize = 0;
    while (pos < pdf.len) {
        const hit = std.mem.indexOfPos(u8, pdf, pos, marker) ?? return 0;
        let i = hit + marker.len;
        const start = i;
        while (i < pdf.len && pdf[i] >= '0' && pdf[i] <= '9') : (i += 1) {}
        if (i > start) {
            return std.fmt.parseInt(usize, pdf[start..i], 10) catch 0;
        }
        pos = hit + marker.len;
    }
    return 0;
}

fn runPageRendererPdf(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(1280, 720);
    if (ok) {
        ok = client.navigate("https://ks.invalid/__fixtures/image-heavy.html?n=8&side=512");
    }
    if (ok) {
        pumpSimple(client, 150_000);
        const pdf_res = client.send("Page.printToPDF", "{\"printBackground\":true}") catch "";
        if (pdf_res.len > 0) {
            defer client.alloc.free(pdf_res);
            if (std.mem.indexOf(u8, pdf_res, "\"error\"") != null) {
                ok = false;
            } else if (b64 := extractJsonString(pdf_res, "data")) {
                if (pdf_bytes := decodeBase64Alloc(client.alloc, b64)) {
                    defer client.alloc.free(pdf_bytes);
                    if (pdf_bytes.len <= 10_000) ok = false;
                    if (pdf_bytes.len < 5 || !std.mem.eql(u8, pdf_bytes[0..5], "%PDF-")) ok = false;
                    if (parsePdfPageCount(pdf_bytes) < 2) ok = false;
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
    if (ok) {
        const mem = client.send("Kitesurf.getMemoryStats", "{}") catch "";
        if (mem.len > 0) {
            const delta = extractJsonInt(mem, "wasmDeltaBytes") ?? 0;
            client.alloc.free(mem);
            if (delta >= 10_000_000) ok = false;
        } else {
            ok = false;
        }
    }
    recordCase(res, "page-renderer-pdf", ok);
}

// ---------------------------------------------------------------------------
// 10. page-renderer-relaunch (test/e2e/demo/page-renderer-relaunch.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runPageRendererRelaunch(client: *DirectCdpClient, res: *SuiteResult) {
    const SIDE: usize = 96;
    let rgba = client.alloc.alloc(u8, SIDE * SIDE * 4) catch {
        recordCase(res, "page-renderer-relaunch", false);
        return;
    };
    defer client.alloc.free(rgba);

    let i: usize = 0;
    while (i < SIDE * SIDE) : (i += 1) {
        rgba[i * 4] = @truncate((i * 31) & 255);
        rgba[i * 4 + 1] = @truncate((i * 7) & 255);
        rgba[i * 4 + 2] = 200;
        rgba[i * 4 + 3] = 255;
    }

    const encoded_png = PngCodec.encodeRgbaWithLevel(rgba, SIDE, SIDE, 6);
    if (encoded_png.len == 0) {
        recordCase(res, "page-renderer-relaunch", false);
        return;
    }
    const img_b64_opt = encodeBase64Alloc(client.alloc, encoded_png);
    if (img_b64_opt == null) {
        recordCase(res, "page-renderer-relaunch", false);
        return;
    }
    const img_b64 = img_b64_opt.?;
    defer client.alloc.free(img_b64);

    const html = std.fmt.allocPrint(
        client.alloc,
        "<!doctype html>\n" ++
        "<html><body style=\"margin:0;background:#fff\">\n" ++
        "<h1 style=\"font-family:sans-serif\">relaunch fixture</h1>\n" ++
        "<img id=\"pat\" width=\"96\" height=\"96\" src=\"data:image/png;base64,{s}\">\n" ++
        "</body></html>",
        .{img_b64},
    ) catch {
        recordCase(res, "page-renderer-relaunch", false);
        return;
    };
    defer client.alloc.free(html);

    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(html);
    }
    if (ok) {
        pumpSimple(client, 100_000);
        const shot1_opt = captureScreenshotPng(client, client.alloc);
        if (shot1_opt == null) {
            recordCase(res, "page-renderer-relaunch", false);
            return;
        }
        const shot1 = shot1_opt.?;
        defer client.alloc.free(shot1);

        let before_frames: i64 = 0;
        const info1 = client.send("Kitesurf.getRendererInfo", "{}") catch "";
        if (info1.len > 0) {
            before_frames = extractJsonInt(info1, "framesRendered") ?? 0;
            client.alloc.free(info1);
            if (before_frames < 1) ok = false;
        } else {
            ok = false;
        }

        if (ok) {
            const disp = client.send("Kitesurf.disposeRenderer", "{}") catch "";
            if (disp.len > 0) {
                if (std.mem.indexOf(u8, disp, "\"disposed\":true") == null) ok = false;
                client.alloc.free(disp);
            } else {
                ok = false;
            }
        }

        if (ok) {
            const shot2_opt = captureScreenshotPng(client, client.alloc);
            if (shot2_opt == null) {
                recordCase(res, "page-renderer-relaunch", false);
                return;
            }
            const shot2 = shot2_opt.?;
            defer client.alloc.free(shot2);

            const info2 = client.send("Kitesurf.getRendererInfo", "{}") catch "";
            if (info2.len > 0) {
                const after_frames = extractJsonInt(info2, "framesRendered") ?? 0;
                client.alloc.free(info2);
                if (after_frames <= before_frames) ok = false;
            } else {
                ok = false;
            }

            if (ok) {
                const dec1_opt = decodePng(client.alloc, shot1);
                if (dec1_opt == null) {
                    recordCase(res, "page-renderer-relaunch", false);
                    return;
                }
                const dec1 = dec1_opt.?;
                defer client.alloc.free(dec1.rgba);
                const dec2_opt = decodePng(client.alloc, shot2);
                if (dec2_opt == null) {
                    recordCase(res, "page-renderer-relaunch", false);
                    return;
                }
                const dec2 = dec2_opt.?;
                defer client.alloc.free(dec2.rgba);

                if (dec1.width != dec2.width || dec1.height != dec2.height) {
                    ok = false;
                } else {
                    const total_px: usize = @as(usize, dec1.width) * @as(usize, dec1.height);
                    let differing: usize = 0;
                    let p: usize = 0;
                    while (p < total_px * 4) : (p += 4) {
                        const diff = @abs(@as(i32, dec1.rgba[p]) - @as(i32, dec2.rgba[p]));
                        if (diff > 8) differing += 1;
                    }
                    if (differing * 100 >= total_px) ok = false;
                }
            }
        }
    }
    recordCase(res, "page-renderer-relaunch", ok);
}

// ---------------------------------------------------------------------------
// 11. page-renderer-screencast (test/e2e/demo/page-renderer-screencast.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runPageRendererScreencast(client: *DirectCdpClient, res: *SuiteResult) {
    let html_buf: std.ArrayList(u8) = .empty;
    defer html_buf.deinit(client.alloc);

    const head =
        "<!doctype html>\n" ++
        "<html><head><style>\n" ++
        "  body { margin: 0; padding: 10px; font-family: sans-serif; background: linear-gradient(#fff, #eef); }\n" ++
        "  .grid { display: flex; flex-wrap: wrap; gap: 4px; }\n" ++
        "  .b { width: 60px; height: 30px; font-size: 9px; color: #fff; border-radius: 4px;\n" ++
        "       box-shadow: 1px 1px 2px rgba(0,0,0,0.3); }\n" ++
        "  #ticker { font-size: 20px; color: #113; }\n" ++
        "</style></head>\n" ++
        "<body>\n" ++
        "  <h2 id=\"ticker\">tick 0</h2>\n" ++
        "  <div class=\"grid\">";

    html_buf.appendSlice(client.alloc, head) catch {
        recordCase(res, "page-renderer-screencast", false);
        return;
    };

    let bi: usize = 0;
    let box_buf: [128]u8 = undefined;
    while (bi < 300) : (bi += 1) {
        const hue = (bi * 13) % 360;
        const box_str = std.fmt.bufPrint(
            &box_buf,
            "<div class=\"b\" style=\"background:hsl({d},70%,60%)\">box {d}</div>",
            .{ hue, bi },
        ) catch "";
        html_buf.appendSlice(client.alloc, box_str) catch {
            recordCase(res, "page-renderer-screencast", false);
            return;
        };
    }
    html_buf.appendSlice(client.alloc, "</div>\n</body></html>") catch {
        recordCase(res, "page-renderer-screencast", false);
        return;
    };

    let ok = client.setViewport(1280, 720);
    if (ok) {
        ok = client.setContent(html_buf.items);
    }
    if (ok) {
        ok = sendCmdOk(
            client,
            "Page.startScreencast",
            "{\"format\":\"jpeg\",\"quality\":80,\"everyNthFrame\":1}",
        );
    }

    let frame_count: usize = 0;
    if (ok) {
        const st = client.session.screencast_handler.getState();
        if (f0 := client.session.captureScreencastFrame(st.max_width, st.max_height) catch null) {
            if (f0.len <= 1000) ok = false;
            client.alloc.free(f0);
            frame_count += 1;
            const seq0 = client.session.screencast_handler.nextFrameSeq();
            let ack_buf: [64]u8 = undefined;
            const ack_p = std.fmt.bufPrint(&ack_buf, "{{\"sessionId\":{d}}}", .{seq0}) catch "{\"sessionId\":1}";
            if (!sendCmdOk(client, "Page.screencastFrameAck", ack_p)) ok = false;
        } else {
            ok = false;
        }
    }

    if (ok) {
        let step: usize = 1;
        while (step <= 5) : (step += 1) {
            let js_buf: [128]u8 = undefined;
            const js = std.fmt.bufPrint(
                &js_buf,
                "(() => {{ const el = document.getElementById('ticker'); if (el) el.textContent = 'tick {d}'; return true; }})()",
                .{step},
            ) catch {
                ok = false;
                break;
            };
            if (!client.evalTrue(js)) {
                ok = false;
                break;
            }
            const st = client.session.screencast_handler.getState();
            if (fn_bytes := client.session.captureScreencastFrame(st.max_width, st.max_height) catch null) {
                if (fn_bytes.len <= 1000) ok = false;
                client.alloc.free(fn_bytes);
                frame_count += 1;
                const seqn = client.session.screencast_handler.nextFrameSeq();
                let ack_buf: [64]u8 = undefined;
                const ack_p = std.fmt.bufPrint(&ack_buf, "{{\"sessionId\":{d}}}", .{seqn}) catch "{\"sessionId\":1}";
                if (!sendCmdOk(client, "Page.screencastFrameAck", ack_p)) ok = false;
            } else {
                ok = false;
                break;
            }
        }
    }

    * = sendCmdOk(client, "Page.stopScreencast", "{}");

    if (ok) {
        const info = client.send("Kitesurf.getRendererInfo", "{}") catch "";
        if (info.len > 0) {
            const has_en = std.mem.indexOf(u8, info, "\"enabled\":true") != null;
            const fr = extractJsonInt(info, "framesRendered") ?? 0;
            client.alloc.free(info);
            if (!has_en || fr < @as(i64, @intCast(frame_count)) || frame_count < 6) ok = false;
        } else {
            ok = false;
        }
    }
    recordCase(res, "page-renderer-screencast", ok);
}

// ---------------------------------------------------------------------------
// 4-thread concurrent runner
// ---------------------------------------------------------------------------

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 3;
        return;
    };
    defer client.deinit();
    runNetworkUaOverrideDemo(&client, res);
    runLayoutCheapDemo(&client, res);
    runFontFaceUnicodeRangeDemo(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 3;
        return;
    };
    defer client.deinit();
    runFontFaceVariableDemo(&client, res);
    runFontHeavyEagerness(&client, res);
    runFontHeavyLazyHook(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 3;
        return;
    };
    defer client.deinit();
    runPageRendererCjk(&client, res);
    runPageRendererEmoji(&client, res);
    runPageRendererParity(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 3;
        return;
    };
    defer client.deinit();
    runPageRendererPdf(&client, res);
    runPageRendererRelaunch(&client, res);
    runPageRendererScreencast(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 74 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 12) {
        std.process.exit(1);
    }
}
