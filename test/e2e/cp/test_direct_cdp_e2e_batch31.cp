// test/e2e/cp/test_direct_cdp_e2e_batch31.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 31 (4-thread concurrent, 32MB stack)
// Suites:
// 1. container-queries.e2e.test.ts
// 2. intrinsic-sizing.e2e.test.ts
// 3. inserted-script-globals.e2e.test.ts
// 4. require-global-shadow.e2e.test.ts
// 5. subtlecrypto-generatekey-errors.e2e.test.ts
// 6. response-body-unknown-id.e2e.test.ts
// 7. clip-regions.e2e.test.ts
// 8. corner-shape-paint.e2e.test.ts

import { DirectCdpClient } from "./direct_cdp.cp";
import { CdpRequest, CdpEvent, MAX_CDP_EVENTS } from "../../../src/cdp/types.cp";
import { CdpDispatcher } from "../../../src/cdp/dispatch.cp";
import { inflate } from "cap:pack";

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

struct DecodedPng {
    width: u32,
    height: u32,
    rgba: []u8,
}

struct BBox {
    x: u32,
    y: u32,
    w: u32,
    h: u32,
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

fn extractJsonString(json: []const u8, key: []const u8): ([]const u8)? {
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

fn captureScreenshotPng(client: *DirectCdpClient, alloc: std.mem.Allocator): ([]u8)? {
    const res = client.send("Page.captureScreenshot", "{\"format\":\"png\"}") catch return null;
    defer client.alloc.free(res);
    const b64 = extractJsonString(res, "data") orelse return null;
    const dec_len = std.base64.standard.Decoder.calcSizeForSlice(b64) catch return null;
    const out = alloc.alloc(u8, dec_len) catch return null;
    std.base64.standard.Decoder.decode(out, b64) catch {
        alloc.free(out);
        return null;
    };
    return out;
}

fn waitEvalTrue(client: *DirectCdpClient, expr: []const u8, max_polls: usize): bool {
    let i: usize = 0;
    while (i < max_polls) : (i += 1) {
        if (client.evalTrue(expr)) return true;
        * = usleep(20_000);
    }
    return false;
}

fn isRedPixel(r: u8, g: u8, b: u8): bool {
    return r > 150 && g < 80 && b < 80;
}

fn redBBoxInBand(png: DecodedPng, y_start: u32, y_end: u32): (BBox)? {
    let min_x: u32 = png.width;
    let min_y: u32 = png.height;
    let max_x: u32 = 0;
    let max_y: u32 = 0;
    let found = false;

    const ye = if (y_end < png.height) y_end else png.height;
    let y: u32 = y_start;
    while (y < ye) : (y += 1) {
        let x: u32 = 0;
        while (x < png.width) : (x += 1) {
            const idx = (@as(usize, y) * @as(usize, png.width) + @as(usize, x)) * 4;
            if (isRedPixel(png.rgba[idx], png.rgba[idx + 1], png.rgba[idx + 2])) {
                found = true;
                if (x < min_x) min_x = x;
                if (y < min_y) min_y = y;
                if (x > max_x) max_x = x;
                if (y > max_y) max_y = y;
            }
        }
    }
    if (!found) return null;
    return BBox{
        x: min_x,
        y: min_y - y_start,
        w: max_x - min_x + 1,
        h: max_y - min_y + 1,
    };
}

fn probePixelNear(png: DecodedPng, x: u32, y: u32, er: i32, eg: i32, eb: i32): bool {
    if (x >= png.width || y >= png.height) return false;
    const idx = (@as(usize, y) * @as(usize, png.width) + @as(usize, x)) * 4;
    if (idx + 2 >= png.rgba.len) return false;
    const r: i32 = @as(i32, png.rgba[idx]);
    const g: i32 = @as(i32, png.rgba[idx + 1]);
    const b: i32 = @as(i32, png.rgba[idx + 2]);
    const dr: i32 = @intCast(@abs(r - er));
    const dg: i32 = @intCast(@abs(g - eg));
    const db: i32 = @intCast(@abs(b - eb));
    return (dr + dg + db) < 40;
}

// 1. container-queries.e2e.test.ts
fn runContainerQueries(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<style>" ++
        "  .container { container: probe / inline-size; width: 800px; }" ++
        "  @container probe (width > 730px) {" ++
        "    .target { padding-left: 12rem; color: red; }" ++
        "  }" ++
        "</style>" ++
        "<div class=\"container\"><div class=\"target\">probe</div></div>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const container = document.querySelector('.container');" ++
            "const target = document.querySelector('.target');" ++
            "if (!container || !target) return false;" ++
            "const cs = getComputedStyle(container);" ++
            "const ts = getComputedStyle(target);" ++
            "return cs.containerType === 'inline-size' && " ++
            "  cs.containerName === 'probe' && " ++
            "  ts.paddingLeft === '192px' && " ++
            "  ts.color === 'rgb(255, 0, 0)';" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.setContent(
            "<style>" ++
            "  .outer { container-type: inline-size; width: 800px; }" ++
            "  .inner { container-type: inline-size; width: 50%; }" ++
            "  @container (width > 700px) { .inner { width: 25%; } }" ++
            "  @container (width < 300px) { .leaf { padding-left: 7px; color: rgb(0, 128, 0); } }" ++
            "</style>" ++
            "<div class=\"outer\"><div class=\"inner\"><div class=\"leaf\">leaf</div></div></div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const inner = document.querySelector('.inner');" ++
            "const leaf = document.querySelector('.leaf');" ++
            "if (!inner || !leaf) return false;" ++
            "const ls = getComputedStyle(leaf);" ++
            "return inner.getBoundingClientRect().width === 200 && " ++
            "  ls.paddingLeft === '7px' && " ++
            "  ls.color === 'rgb(0, 128, 0)';" ++
            "})()",
        );
    }
    recordCase(res, "container-queries", ok);
}

// 2. intrinsic-sizing.e2e.test.ts
fn runIntrinsicSizing(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<style>" ++
        "  * { box-sizing: border-box; margin: 0; padding: 0; }" ++
        "  .row { display: flex; width: min-content; }" ++
        "  .fill { width: 100%; }" ++
        "  .fixed { width: 120px; height: 10px; }" ++
        "</style>" ++
        "<div class=\"row\"><div><div class=\"fill\"><div class=\"fixed\"></div></div></div></div>",
    );
    if (ok) {
        ok = client.evalTrue("document.querySelector('.row').getBoundingClientRect().width === 120");
    }

    if (ok) {
        ok = client.setContent(
            "<style>" ++
            "  * { box-sizing: border-box; margin: 0; padding: 0; }" ++
            "  .shrink { display: inline-block; }" ++
            "  .wide { min-width: 200px; }" ++
            "</style>" ++
            "<div class=\"shrink\"><div class=\"wide\">x</div></div>",
        );
    }
    if (ok) {
        ok = client.evalTrue("document.querySelector('.shrink').getBoundingClientRect().width === 200");
    }

    if (ok) {
        ok = client.setContent(
            "<style>" ++
            "  * { box-sizing: border-box; margin: 0; padding: 0; }" ++
            "  body { width: 800px; }" ++
            "  .abs { position: absolute; top: 0; left: 0; }" ++
            "  .narrow { max-width: 200px; }" ++
            "</style>" ++
            "<div class=\"abs\"><div class=\"narrow\">antidisestablishmentarianism floccinaucinihilipilification</div></div>",
        );
    }
    if (ok) {
        ok = client.evalTrue("document.querySelector('.abs').getBoundingClientRect().width === 200");
    }

    if (ok) {
        ok = client.setContent(
            "<style>" ++
            "  html, body { margin: 0; }" ++
            "  body { width: 300px; }" ++
            "  div { margin-bottom: 4px; }" ++
            "  span { display: inline-flex; flex-wrap: wrap; padding: 0 20px; }" ++
            "  i { display: block; width: 100px; height: 20px; }" ++
            "  #min { width: min-content; }" ++
            "  #max { width: max-content; }" ++
            "  #fill { width: stretch; }" ++
            "</style>" ++
            "<div><span id=\"min\"><i></i><i></i><i></i><i></i></span></div>" ++
            "<div><span id=\"max\"><i></i><i></i><i></i><i></i></span></div>" ++
            "<div><span id=\"fill\"><i></i><i></i><i></i><i></i></span></div>" ++
            "<div><span id=\"auto\"><i></i><i></i><i></i><i></i></span></div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const sz = (id) => { const r = document.getElementById(id).getBoundingClientRect(); return [r.width, r.height]; };" ++
            "return JSON.stringify({ min: sz('min'), max: sz('max'), fill: sz('fill'), auto: sz('auto') }) === " ++
            "  '{\"min\":[140,80],\"max\":[440,20],\"fill\":[300,40],\"auto\":[300,40]}';" ++
            "})()",
        );
    }
    recordCase(res, "intrinsic-sizing", ok);
}

// 3. inserted-script-globals.e2e.test.ts
fn runInsertedScriptGlobals(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<!doctype html><title>t</title><script>" ++
        "window.ns = { widgets: {} };" ++
        "var s = document.createElement('script');" ++
        "s.textContent = 'var ns = ns || {}; ns.widgets.flow = 1; var counter = 1; function helper() { return 7; } function bump() { counter += 1; }';" ++
        "document.head.appendChild(s);" ++
        "setTimeout(function () {" ++
        "  bump();" ++
        "  document.title = JSON.stringify({ flow: window.ns.widgets.flow, helper: typeof window.helper === 'function' ? window.helper() : null, counter: window.counter });" ++
        "}, 50);" ++
        "</script>",
    );
    if (ok) {
        ok = waitEvalTrue(client, "document.title.startsWith('{')", 100);
    }
    if (ok) {
        ok = client.evalTrue("document.title === '{\"flow\":1,\"helper\":7,\"counter\":2}'");
    }

    if (ok) {
        ok = client.setContent(
            "<!doctype html><title>t</title><script>" ++
            "var s = document.createElement('script');" ++
            "s.textContent = 'var origin = \"x\"; var outerWidth = 7; window.__readBack = [origin, outerWidth];';" ++
            "document.head.appendChild(s);" ++
            "setTimeout(function () {" ++
            "  document.title = JSON.stringify({ origin: window.origin, outerWidth: window.outerWidth, readBack: window.__readBack });" ++
            "}, 50);" ++
            "</script>",
        );
    }
    if (ok) {
        ok = waitEvalTrue(client, "document.title.startsWith('{')", 100);
    }
    if (ok) {
        ok = client.evalTrue("document.title === '{\"origin\":\"x\",\"outerWidth\":7,\"readBack\":[\"x\",7]}'");
    }

    if (ok) {
        ok = client.setContent(
            "<!doctype html><title>t</title><script>" ++
            "const BODY = '\"use strict\"; var tag = 1; (window.__strict = window.__strict || []).push([(function () { return this; })() === undefined, (function () { try { undeclaredStrict = 1; return false; } catch (e) { return e instanceof ReferenceError; } })()]);';" ++
            "var inline = document.createElement('script');" ++
            "inline.textContent = BODY;" ++
            "document.head.appendChild(inline);" ++
            "var exp = document.createElement('script');" ++
            "exp.textContent = '\"use strict\"; var exports = { ok: 1 }; window.__exportsSeen = exports.ok;';" ++
            "document.head.appendChild(exp);" ++
            "var ext = document.createElement('script');" ++
            "ext.src = 'data:text/javascript,' + encodeURIComponent(BODY);" ++
            "ext.onload = ext.onerror = function (e) {" ++
            "  document.title = JSON.stringify({ event: e.type, strict: window.__strict, leaked: 'undeclaredStrict' in window, exportsSeen: window.__exportsSeen });" ++
            "};" ++
            "document.head.appendChild(ext);" ++
            "</script>",
        );
    }
    if (ok) {
        ok = waitEvalTrue(client, "document.title.startsWith('{')", 100);
    }
    if (ok) {
        ok = client.evalTrue(
            "document.title === '{\"event\":\"load\",\"strict\":[[true,true],[true,true]],\"leaked\":false,\"exportsSeen\":1}'",
        );
    }

    if (ok) {
        ok = client.setContent(
            "<!doctype html><title>t</title><script>" ++
            "var s = document.createElement('script');" ++
            "s.textContent = 'var a = 1;\\n\\n)';" ++
            "document.head.appendChild(s);" ++
            "document.title = 'done';" ++
            "</script>",
        );
    }
    if (ok) {
        ok = waitEvalTrue(client, "document.title === 'done'", 50);
    }
    recordCase(res, "inserted-script-globals", ok);
}

// 4. require-global-shadow.e2e.test.ts
fn runRequireGlobalShadow(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<script>var require = { baseUrl: '/js' };</script>" ++
        "<script>globalThis.__requireConfig = JSON.stringify({ baseUrl: require.baseUrl });</script>" ++
        "<script>window.require = function (id) { return 'loaded:' + id; };</script>" ++
        "<script>globalThis.__requireReport = JSON.stringify({ type: typeof require, value: require('x') });</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "globalThis.__requireConfig === '{\"baseUrl\":\"/js\"}' && " ++
            "globalThis.__requireReport === '{\"type\":\"function\",\"value\":\"loaded:x\"}'",
        );
    }
    recordCase(res, "require-global-shadow", ok);
}

// 5. subtlecrypto-generatekey-errors.e2e.test.ts
fn runSubtlecryptoGeneratekeyErrors(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<script>" ++
        "const errName = (p) => p.then(() => 'no-throw', (e) => e.name);" ++
        "Promise.all([" ++
        "  errName(crypto.subtle.generateKey({}, true, ['sign']))," ++
        "  errName(crypto.subtle.generateKey('AES-CMAC', true, ['sign']))," ++
        "  errName(crypto.subtle.generateKey({ name: 'HMAC', hash: 'MD5' }, true, ['sign']))," ++
        "  errName(crypto.subtle.generateKey({ name: 'RSA-PSS', hash: 'SHA', modulusLength: 2048, publicExponent: new Uint8Array([1, 0, 1]) }, true, ['sign']))," ++
        "  crypto.subtle.generateKey({ name: 'AES-GCM', length: 256 }, true, ['encrypt', 'decrypt']).then((k) => k.constructor.name + ':' + k.algorithm.name)" ++
        "]).then((r) => { document.title = JSON.stringify(r); });" ++
        "</script>",
    );
    if (ok) {
        ok = waitEvalTrue(client, "document.title.length > 0", 100);
    }
    if (ok) {
        ok = client.evalTrue(
            "document.title === '[\"TypeError\",\"NotSupportedError\",\"NotSupportedError\",\"NotSupportedError\",\"CryptoKey:AES-GCM\"]'",
        );
    }
    recordCase(res, "subtlecrypto-generatekey-errors", ok);
}

// 6. response-body-unknown-id.e2e.test.ts
fn runResponseBodyUnknownId(client: *DirectCdpClient, res: *SuiteResult) {
    let out_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let evt_cnt: usize = 0;

    // Case 1: Network.getResponseBody fails for an id the engine never issued
    const req1 = CdpRequest{
        id: 1,
        method: "Network.getResponseBody",
        params_raw: "{\"requestId\":\"never-issued\"}",
    };
    const resp1 = CdpDispatcher.dispatch(client.session, req1, client.out_buf, &out_evts, &evt_cnt);
    let ok = (!resp1.isOk()) &&
        (resp1.error_code == -32000) &&
        std.mem.eql(u8, resp1.error_message, "No resource with given identifier found");

    // Case 2: Network.getResponseBody still answers a request the engine issued
    if (ok) {
        const net_en = client.send("Network.enable", "{}") catch null;
        if (s := net_en) {
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }

    let doc_req_id_buf: [128]u8 = undefined;
    let doc_req_id_len: usize = 0;
    if (ok) {
        let params_buf: [512]u8 = undefined;
        const params = std.fmt.bufPrint(
            &params_buf,
            "{{\"frameId\":\"{s}\",\"html\":\"<p>kept</p>\"}}",
            .{client.session.frame_id},
        ) catch "";
        if (params.len == 0) {
            ok = false;
        } else {
            evt_cnt = 0;
            const req2 = CdpRequest{
                id: 2,
                method: "Page.setDocumentContent",
                params_raw: params,
            };
            const resp2 = CdpDispatcher.dispatch(client.session, req2, client.out_buf, &out_evts, &evt_cnt);
            if (!resp2.isOk()) {
                ok = false;
            } else {
                let ei: usize = 0;
                while (ei < evt_cnt) : (ei += 1) {
                    if (std.mem.eql(u8, out_evts[ei].method, "Network.responseReceived") &&
                        std.mem.indexOf(u8, out_evts[ei].params_json, "\"type\":\"Document\"") != null)
                    {
                        if (rid := extractJsonString(out_evts[ei].params_json, "requestId")) {
                            if (rid.len <= doc_req_id_buf.len) {
                                std.mem.copyForwards(u8, doc_req_id_buf[0..rid.len], rid);
                                doc_req_id_len = rid.len;
                                break;
                            }
                        }
                    }
                }
            }
        }
    }

    if (ok && doc_req_id_len > 0) {
        let pbuf: [256]u8 = undefined;
        const p = std.fmt.bufPrint(
            &pbuf,
            "{{\"requestId\":\"{s}\"}}",
            .{doc_req_id_buf[0..doc_req_id_len]},
        ) catch "";
        const body_res = client.send("Network.getResponseBody", p) catch null;
        if (body := body_res) {
            ok = std.mem.indexOf(u8, body, "<p>kept</p>") != null;
            client.alloc.free(body);
        } else {
            ok = false;
        }
    } else {
        ok = false;
    }

    recordCase(res, "response-body-unknown-id", ok);
}

// 7. clip-regions.e2e.test.ts
fn runClipRegions(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(400, 480);
    if (ok) {
        ok = client.setContent(
            "<!doctype html>" ++
            "<meta charset=\"utf-8\">" ++
            "<style>" ++
            "  body { margin: 0; background: #fff; font: 16px/1 monospace }" ++
            "  .band { position: relative; height: 60px }" ++
            "  .c { position: absolute; left: 8px; top: 10px; width: 200px; height: 30px; background: #e00 }" ++
            "  #inset50 { clip-path: inset(50%) }" ++
            "  #legacy-zero { clip: rect(0, 0, 0, 0) }" ++
            "  #inset0 { clip-path: inset(0) }" ++
            "  #rect-topleft { clip: rect(0, 60px, 20px, 0) }" ++
            "  #both { clip: rect(0, 60px, 20px, 0); clip-path: inset(0 0 0 20px) }" ++
            "  #one-pixel { clip: rect(14px, 101px, 15px, 100px) }" ++
            "  #outline-only { clip-path: inset(50%); outline: 2px solid #e00 }" ++
            "</style>" ++
            "<div class=\"band\"><div class=\"c\" id=\"inset50\"></div></div>" ++
            "<div class=\"band\"><div class=\"c\" id=\"legacy-zero\"></div></div>" ++
            "<div class=\"band\"><div class=\"c\" id=\"inset0\"></div></div>" ++
            "<div class=\"band\"><div class=\"c\" id=\"rect-topleft\"></div></div>" ++
            "<div class=\"band\"><div class=\"c\" id=\"both\"></div></div>" ++
            "<div class=\"band\"><div class=\"c\" id=\"one-pixel\"></div></div>" ++
            "<div class=\"band\"><div class=\"c\" id=\"outline-only\"></div></div>",
        );
    }

    if (ok) {
        const png_bytes = captureScreenshotPng(client, client.alloc) orelse {
            recordCase(res, "clip-regions", false);
            return;
        };
        defer client.alloc.free(png_bytes);

        const png = decodePng(client.alloc, png_bytes) orelse {
            recordCase(res, "clip-regions", false);
            return;
        };
        defer client.alloc.free(png.rgba);

        if (redBBoxInBand(png, 0, 60) != null) ok = false;
        if (redBBoxInBand(png, 60, 120) != null) ok = false;

        if (b2 := redBBoxInBand(png, 120, 180)) {
            if (b2.x != 8 || b2.w != 200 || b2.h != 30) ok = false;
        } else {
            ok = false;
        }

        if (b3 := redBBoxInBand(png, 180, 240)) {
            if (b3.x != 8 || b3.y != 10 || b3.w != 60 || b3.h != 20) ok = false;
        } else {
            ok = false;
        }

        if (b4 := redBBoxInBand(png, 240, 300)) {
            if (b4.x != 28 || b4.y != 10 || b4.w != 40 || b4.h != 20) ok = false;
        } else {
            ok = false;
        }

        if (b5 := redBBoxInBand(png, 300, 360)) {
            if (b5.x != 108 || b5.y != 24 || b5.w != 1 || b5.h != 1) ok = false;
        } else {
            ok = false;
        }

        if (b6 := redBBoxInBand(png, 360, 420)) {
            if (b6.x != 6 || b6.y != 8 || b6.w != 204 || b6.h != 34) ok = false;
        } else {
            ok = false;
        }
    }

    recordCase(res, "clip-regions", ok);
}

// 8. corner-shape-paint.e2e.test.ts
fn runCornerShapePaint(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 200);

    // Case 1: corner-shape cuts the background
    if (ok) {
        ok = client.setContent(
            "<style>body { margin: 0; background: #fff }</style>" ++
            "<div style=\"position:absolute;left:20px;top:20px;width:100px;height:100px;background:rgb(0,128,0);border-radius:50px\"></div>" ++
            "<div style=\"position:absolute;left:160px;top:20px;width:100px;height:100px;background:rgb(0,128,0);border-radius:50px;corner-shape:bevel\"></div>" ++
            "<div style=\"position:absolute;left:300px;top:20px;width:100px;height:100px;background:rgb(0,128,0);border-radius:50px;corner-shape:scoop\"></div>" ++
            "<div style=\"position:absolute;left:440px;top:20px;width:100px;height:100px;background:rgb(0,128,0);border-radius:50px;corner-shape:squircle\"></div>" ++
            "<div style=\"position:absolute;left:580px;top:20px;width:100px;height:100px;background:rgb(0,128,0);border-radius:30px;corner-shape:notch\"></div>",
        );
    }
    if (ok) {
        if (png_bytes := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(png_bytes);
            if (png := decodePng(client.alloc, png_bytes)) {
                defer client.alloc.free(png.rgba);
                ok = probePixelNear(png, 40, 40, 0, 128, 0) &&
                    probePixelNear(png, 30, 30, 255, 255, 255) &&
                    probePixelNear(png, 180, 40, 255, 255, 255) &&
                    probePixelNear(png, 200, 60, 0, 128, 0) &&
                    probePixelNear(png, 320, 40, 255, 255, 255) &&
                    probePixelNear(png, 340, 60, 0, 128, 0) &&
                    probePixelNear(png, 450, 30, 0, 128, 0) &&
                    probePixelNear(png, 605, 45, 255, 255, 255) &&
                    probePixelNear(png, 620, 60, 0, 128, 0);
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    // Case 2: corner-shape bends a solid border along the shape
    if (ok) {
        ok = client.setContent(
            "<style>body { margin: 0; background: #fff }</style>" ++
            "<div style=\"position:absolute;left:20px;top:20px;width:80px;height:80px;background:rgb(0,128,0);border:10px solid rgb(0,0,255);border-radius:50px;corner-shape:bevel\"></div>" ++
            "<div style=\"position:absolute;left:160px;top:20px;width:80px;height:80px;background:rgb(0,128,0);border:10px solid rgb(0,0,255);border-top-color:rgb(255,0,0);border-radius:50px;corner-shape:scoop\"></div>",
        );
    }
    if (ok) {
        if (png_bytes := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(png_bytes);
            if (png := decodePng(client.alloc, png_bytes)) {
                defer client.alloc.free(png.rgba);
                ok = probePixelNear(png, 50, 50, 0, 0, 255) &&
                    probePixelNear(png, 60, 60, 0, 128, 0) &&
                    probePixelNear(png, 210, 34, 255, 0, 0) &&
                    probePixelNear(png, 245, 70, 0, 0, 255);
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    // Case 3: a thick border side keeps its colour to its own side of a shaped box
    if (ok) {
        ok = client.setContent(
            "<style>body { margin: 0; background: #fff }</style>" ++
            "<div style=\"position:absolute;left:20px;top:20px;width:192px;height:24px;background:#fff;border-style:solid;border-width:4px 4px 12px 4px;border-color:rgb(255,0,0) rgb(0,200,0) rgb(0,0,255) rgb(255,165,0);border-radius:16px;corner-shape:bevel\"></div>" ++
            "<div style=\"position:absolute;left:300px;top:20px;width:100px;height:60px;background:#fff;border-style:solid;border-width:6px 40px 6px 6px;border-color:rgb(255,0,0) rgb(0,200,0) rgb(0,0,255) rgb(255,165,0);border-radius:30px;corner-shape:scoop\"></div>",
        );
    }
    if (ok) {
        if (png_bytes := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(png_bytes);
            if (png := decodePng(client.alloc, png_bytes)) {
                defer client.alloc.free(png.rgba);
                ok = probePixelNear(png, 120, 22, 255, 0, 0) &&
                    probePixelNear(png, 120, 54, 0, 0, 255) &&
                    probePixelNear(png, 325, 41, 255, 0, 0) &&
                    probePixelNear(png, 426, 56, 0, 200, 0);
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    // Case 4: outset shadows keep each corner's radius and shape
    if (ok) {
        ok = client.setContent(
            "<style>body { margin: 0; background: #fff }</style>" ++
            "<div style=\"position:absolute;left:40px;top:40px;width:100px;height:100px;background:rgb(0,128,0);border-radius:50px;corner-shape:bevel;box-shadow:0 0 0 10px #000\"></div>" ++
            "<div style=\"position:absolute;left:200px;top:40px;width:100px;height:100px;background:rgb(0,128,0);border-radius:50px 0 0 0;box-shadow:0 0 0 10px #000\"></div>" ++
            "<div style=\"position:absolute;left:360px;top:40px;width:100px;height:100px;background:rgb(0,128,0);border-radius:20px;box-shadow:0 0 0 10px #000\"></div>",
        );
    }
    if (ok) {
        if (png_bytes := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(png_bytes);
            if (png := decodePng(client.alloc, png_bytes)) {
                defer client.alloc.free(png.rgba);
                ok = probePixelNear(png, 48, 48, 255, 255, 255) &&
                    probePixelNear(png, 56, 66, 0, 0, 0) &&
                    probePixelNear(png, 308, 32, 0, 0, 0) &&
                    probePixelNear(png, 200, 35, 255, 255, 255) &&
                    probePixelNear(png, 357, 37, 255, 255, 255);
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    recordCase(res, "corner-shape-paint", ok);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runContainerQueries(&client, res);
    runIntrinsicSizing(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runInsertedScriptGlobals(&client, res);
    runRequireGlobalShadow(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runSubtlecryptoGeneratekeyErrors(&client, res);
    runResponseBodyUnknownId(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runClipRegions(&client, res);
    runCornerShapePaint(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 31 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
