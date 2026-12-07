// test/e2e/cp/test_direct_cdp_e2e_batch73.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 73 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 9 demo E2E suites:
//   1. page-script-demo (test/e2e/demo/page-script-demo.e2e.test.ts)
//   2. script-execution-probe (test/e2e/demo/script-execution-probe.e2e.test.ts)
//   3. svg-document-render (test/e2e/demo/svg-document-render.e2e.test.ts)
//   4. svg-overflow-clip (test/e2e/demo/svg-overflow-clip.e2e.test.ts)
//   5. svg-sprite-sidebar (test/e2e/demo/svg-sprite-sidebar.e2e.test.ts)
//   6. tla-import-iife-fix-probe (test/e2e/demo/tla-import-iife-fix-probe.e2e.test.ts)
//   7. wasm-bake-demo (test/e2e/demo/wasm-bake-demo.e2e.test.ts)
//   8. ws-boot-demo (test/e2e/demo/ws-boot-demo.e2e.test.ts)
//   9. xhr-boot-demo (test/e2e/demo/xhr-boot-demo.e2e.test.ts)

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

fn resetEvents(
    alloc: std.mem.Allocator,
    evt_methods: *[MAX_CAPTURED_EVENTS][]u8,
    evt_params: *[MAX_CAPTURED_EVENTS][]u8,
    evt_total: *usize,
) {
    freeEvents(alloc, evt_methods, evt_params, evt_total.*);
    let i: usize = 0;
    while (i < evt_total.*) : (i += 1) {
        evt_methods[i] = "";
        evt_params[i] = "";
    }
    evt_total.* = 0;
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
// PNG decode & pixel inspection helpers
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

struct BBox {
    x0: u32,
    y0: u32,
    x1: u32,
    y1: u32,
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

fn captureScreenshotPng(client: *DirectCdpClient, alloc: std.mem.Allocator): ([]u8)? {
    const res = client.send("Page.captureScreenshot", "{\"format\":\"png\"}") catch return null;
    defer client.alloc.free(res);
    const b64 = extractJsonString(res, "data") ?? return null;
    const dec_len = std.base64.standard.Decoder.calcSizeForSlice(b64) catch return null;
    const out = alloc.alloc(u8, dec_len) catch return null;
    std.base64.standard.Decoder.decode(out, b64) catch {
        alloc.free(out);
        return null;
    };
    return out;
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

fn findBBox(png: DecodedPng, wr: u8, wg: u8, wb: u8, tol: i32): BBox? {
    let x0: u32 = png.width;
    let y0: u32 = png.height;
    let x1: u32 = 0;
    let y1: u32 = 0;
    let found = false;

    let y: u32 = 0;
    while (y < png.height) : (y += 1) {
        let x: u32 = 0;
        while (x < png.width) : (x += 1) {
            if (sampleNear(png, x, y, wr, wg, wb, tol)) {
                if (!found) {
                    x0 = x;
                    y0 = y;
                    x1 = x;
                    y1 = y;
                    found = true;
                } else {
                    if (x < x0) x0 = x;
                    if (y < y0) y0 = y;
                    if (x > x1) x1 = x;
                    if (y > y1) y1 = y;
                }
            }
        }
    }

    if (!found) return null;
    return BBox{ x0: x0, y0: y0, x1: x1, y1: y1 };
}

fn waitForTitlePrefix(client: *DirectCdpClient, prefix: []const u8, max_polls: usize): bool {
    let expr_buf: [256]u8 = [0; 256];
    const expr = std.fmt.bufPrint(
        &expr_buf,
        "document.title.indexOf('{s}') === 0",
        .{prefix},
    ) catch return false;
    let i: usize = 0;
    while (i < max_polls) : (i += 1) {
        pumpSimple(client, 20_000);
        if (client.evalTrue(expr)) return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// 1. page-script-demo (test/e2e/demo/page-script-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runPageScriptDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let evt_methods: [MAX_CAPTURED_EVENTS][]u8 = [""; MAX_CAPTURED_EVENTS];
    let evt_params: [MAX_CAPTURED_EVENTS][]u8 = [""; MAX_CAPTURED_EVENTS];
    let evt_total: usize = 0;
    defer freeEvents(client.alloc, &evt_methods, &evt_params, evt_total);

    let ok = client.setViewport(1280, 720);
    if (ok) {
        const r = sendWithEvents(client, "Runtime.enable", "{}", &evt_methods, &evt_params, &evt_total) catch {
            recordCase(res, "page-script-demo", false);
            return;
        };
        client.alloc.free(r);
    }
    if (ok) {
        ok = navigateWithEvents(client, "http://127.0.0.1:8787/__fixtures/inline-script.html", &evt_methods, &evt_params, &evt_total);
    }
    if (ok) {
        let round: usize = 0;
        while (round < 25) : (round += 1) {
            let console_cnt: usize = 0;
            let i: usize = 0;
            while (i < evt_total) : (i += 1) {
                if (std.mem.eql(u8, evt_methods[i], "Runtime.consoleAPICalled")) {
                    console_cnt += 1;
                }
            }
            if (console_cnt >= 3) break;
            pumpTimersAndNav(client, 20_000, &evt_methods, &evt_params, &evt_total);
        }
        pumpTimersAndNav(client, 50_000, &evt_methods, &evt_params, &evt_total);

        // Verify console messages: types ["log", "info", "warn"] and expected texts
        let msg_idx: usize = 0;
        let c0_ok = false;
        let c1_ok = false;
        let c2_ok = false;
        let i: usize = 0;
        while (i < evt_total) : (i += 1) {
            if (!std.mem.eql(u8, evt_methods[i], "Runtime.consoleAPICalled")) continue;
            const p = evt_params[i];
            if (msg_idx == 0) {
                c0_ok = std.mem.indexOf(u8, p, "\"type\":\"log\"") != null &&
                    std.mem.indexOf(u8, p, "hello from inline script 1") != null;
            } else if (msg_idx == 1) {
                c1_ok = std.mem.indexOf(u8, p, "\"type\":\"info\"") != null &&
                    std.mem.indexOf(u8, p, "marker is now") != null &&
                    std.mem.indexOf(u8, p, "2") != null;
            } else if (msg_idx == 2) {
                c2_ok = std.mem.indexOf(u8, p, "\"type\":\"warning\"") != null &&
                    std.mem.indexOf(u8, p, "helper(3) =") != null &&
                    std.mem.indexOf(u8, p, "30") != null;
            }
            msg_idx += 1;
        }
        ok = (msg_idx == 3) && c0_ok && c1_ok && c2_ok;
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const marker = globalThis.__ks_marker;\n" ++
            "  const el = document.querySelector('#hdr');\n" ++
            "  const h1 = el ? el.textContent : null;\n" ++
            "  return marker === 2 && h1 === 'kitesurf';\n" ++
            "})()",
        );
    }
    recordCase(res, "page-script-demo", ok);
}

// ---------------------------------------------------------------------------
// 2. script-execution-probe (test/e2e/demo/script-execution-probe.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runScriptExecutionProbe(client: *DirectCdpClient, res: *SuiteResult) {
    let evt_methods: [MAX_CAPTURED_EVENTS][]u8 = [""; MAX_CAPTURED_EVENTS];
    let evt_params: [MAX_CAPTURED_EVENTS][]u8 = [""; MAX_CAPTURED_EVENTS];
    let evt_total: usize = 0;
    defer freeEvents(client.alloc, &evt_methods, &evt_params, evt_total);

    let ok = client.setViewport(1280, 720);
    if (ok) {
        const r = sendWithEvents(client, "Runtime.enable", "{}", &evt_methods, &evt_params, &evt_total) catch {
            recordCase(res, "script-execution-probe", false);
            return;
        };
        client.alloc.free(r);
    }
    if (ok) {
        ok = navigateWithEvents(client, "http://127.0.0.1:8787/__fixtures/lifecycle.html", &evt_methods, &evt_params, &evt_total);
    }
    if (ok) {
        let round: usize = 0;
        while (round < 25) : (round += 1) {
            pumpTimersAndNav(client, 15_000, &evt_methods, &evt_params, &evt_total);
            if (client.evalTrue("document.readyState === 'complete'")) break;
        }
        const dom_en = client.send("DOM.enable", "{}") catch null;
        if (de := dom_en) {
            client.alloc.free(de);
        } else {
            ok = false;
        }
    }
    if (ok) {
        const doc_res = client.send("DOM.getDocument", "{\"depth\":-1}") catch null;
        if (dr := doc_res) {
            defer client.alloc.free(dr);
            ok = std.mem.indexOf(u8, dr, "\"root\"") != null &&
                std.mem.indexOf(u8, dr, "\"nodeName\":\"HTML\"") != null;
        } else {
            ok = false;
        }
    }
    recordCase(res, "script-execution-probe", ok);
}

// ---------------------------------------------------------------------------
// 3. svg-document-render (test/e2e/demo/svg-document-render.e2e.test.ts)
// ---------------------------------------------------------------------------

fn shootSvgCase(client: *DirectCdpClient, which: []const u8): DecodedPng? {
    let url_buf: [256]u8 = [0; 256];
    const url = std.fmt.bufPrint(&url_buf, "http://127.0.0.1:8787/__fixtures/svg-document.svg?case={s}", .{which}) catch return null;
    if (!client.navigate(url)) return null;
    let i: usize = 0;
    while (i < 8) : (i += 1) {
        pumpSimple(client, 50_000);
    }
    const png_bytes = captureScreenshotPng(client, client.alloc) ?? return null;
    defer client.alloc.free(png_bytes);
    return decodePng(client.alloc, png_bytes);
}

fn runSvgDocumentRender(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);

    // Case 1: sized
    if (ok) {
        if (png := shootSvgCase(client, "sized")) {
            defer client.alloc.free(png.rgba);
            if (blue := findBBox(png, 0, 81, 195, 6)) {
                ok = blue.x0 == 0 && blue.y0 == 0 && blue.x1 == 99 && blue.y1 == 119 &&
                    sampleNear(png, 150, 60, 238, 238, 238, 6);
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    // Case 2: prologue
    if (ok) {
        if (png := shootSvgCase(client, "prologue")) {
            defer client.alloc.free(png.rgba);
            if (green := findBBox(png, 0, 128, 0, 6)) {
                ok = green.x0 == 0 && green.y0 == 0 && green.x1 == 99 && green.y1 == 99;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    // Case 3: viewbox
    if (ok) {
        if (png := shootSvgCase(client, "viewbox")) {
            defer client.alloc.free(png.rgba);
            if (purple := findBBox(png, 128, 0, 128, 6)) {
                const vw: f64 = @floatFromInt(png.width);
                const vh: f64 = @floatFromInt(png.height);
                const sx: f64 = vw / 100.0;
                const sy: f64 = vh / 50.0;
                const scale: f64 = if (sx < sy) sx else sy;
                const drawn_h: i32 = @intFromFloat(@round(50.0 * scale));
                const bar: i32 = @intFromFloat(@round((vh - @as(f64, @floatFromInt(drawn_h))) / 2.0));
                const dy0: i32 = @intCast(@abs(@as(i32, @intCast(purple.y0)) - bar));
                const dy1: i32 = @intCast(@abs(@as(i32, @intCast(purple.y1)) - (bar + drawn_h - 1)));
                ok = purple.x0 == 0 && purple.x1 == png.width - 1 && dy0 <= 1 && dy1 <= 1;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    // Case 4: metadata
    if (ok) {
        if (png := shootSvgCase(client, "metadata")) {
            defer client.alloc.free(png.rgba);
            if (green := findBBox(png, 0, 128, 0, 6)) {
                ok = green.x0 == 0 && green.y0 == 0 && green.x1 == 119 && green.y1 == 59;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    // Case 5: styled
    if (ok) {
        if (png := shootSvgCase(client, "styled")) {
            defer client.alloc.free(png.rgba);
            ok = sampleNear(png, 60, 30, 255, 136, 0, 6);
        } else {
            ok = false;
        }
    }

    recordCase(res, "svg-document-render", ok);
}

// ---------------------------------------------------------------------------
// 4. svg-overflow-clip (test/e2e/demo/svg-overflow-clip.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runSvgOverflowClip(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(1280, 720);
    if (ok) {
        ok = client.navigate("http://127.0.0.1:8787/__fixtures/svg-overflow-clip.html");
    }
    if (ok) {
        let i: usize = 0;
        while (i < 12) : (i += 1) {
            pumpSimple(client, 50_000);
        }
        if (png_bytes := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(png_bytes);
            if (png := decodePng(client.alloc, png_bytes)) {
                defer client.alloc.free(png.rgba);
                ok = sampleNear(png, 120, 120, 255, 0, 0, 4) &&
                    sampleNear(png, 150, 120, 255, 255, 255, 4) &&
                    sampleNear(png, 120, 150, 255, 255, 255, 4) &&
                    sampleNear(png, 420, 120, 0, 0, 255, 4) &&
                    sampleNear(png, 500, 120, 0, 0, 255, 4);
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    recordCase(res, "svg-overflow-clip", ok);
}

// ---------------------------------------------------------------------------
// 5. svg-sprite-sidebar (test/e2e/demo/svg-sprite-sidebar.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runSvgSpriteSidebar(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(1280, 720);
    if (ok) {
        ok = client.navigate("http://127.0.0.1:8787/__fixtures/svg-sprite-sidebar.html");
    }
    if (ok) {
        let i: usize = 0;
        while (i < 4) : (i += 1) {
            pumpSimple(client, 20_000);
        }
        if (png_bytes := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(png_bytes);
            if (png := decodePng(client.alloc, png_bytes)) {
                defer client.alloc.free(png.rgba);
                ok = sampleNear(png, 22, 21, 0, 81, 195, 4) &&
                    sampleNear(png, 22, 14, 0, 81, 195, 4) &&
                    sampleNear(png, 22, 36, 255, 255, 255, 4) &&
                    sampleNear(png, 22, 8, 255, 255, 255, 4) &&
                    sampleNear(png, 40, 21, 255, 255, 255, 4);
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    recordCase(res, "svg-sprite-sidebar", ok);
}

// ---------------------------------------------------------------------------
// 6. tla-import-iife-fix-probe (test/e2e/demo/tla-import-iife-fix-probe.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runTlaCase(
    client: *DirectCdpClient,
    url: []const u8,
    prefix: []const u8,
    tag: []const u8,
    evt_methods: *[MAX_CAPTURED_EVENTS][]u8,
    evt_params: *[MAX_CAPTURED_EVENTS][]u8,
    evt_total: *usize,
): bool {
    resetEvents(client.alloc, evt_methods, evt_params, evt_total);
    if (!navigateWithEvents(client, url, evt_methods, evt_params, evt_total)) return false;

    let wait_buf: [256]u8 = [0; 256];
    const wait_expr = std.fmt.bufPrint(
        &wait_buf,
        "(document.getElementById('status')?.textContent ?? '').indexOf('{s}-done:') === 0",
        .{tag},
    ) catch return false;

    let ready = false;
    let round: usize = 0;
    while (round < 100) : (round += 1) {
        pumpTimersAndNav(client, 20_000, evt_methods, evt_params, evt_total);
        if (client.evalTrue(wait_expr)) {
            ready = true;
            break;
        }
    }
    if (!ready) return false;

    let check_buf: [512]u8 = [0; 512];
    const check_expr = std.fmt.bufPrint(
        &check_buf,
        "(() => {{\n" ++
        "  const p = '{s}';\n" ++
        "  const tag = '{s}';\n" ++
        "  const statusText = document.getElementById('status')?.textContent ?? '';\n" ++
        "  const re = new RegExp('^' + tag + '-done:hello-from-helper:' + tag + ':\\\\d+$');\n" ++
        "  return window[p + '_helper_loaded'] === true &&\n" ++
        "    window[p + '_greeting'] === ('hello-from-helper:' + tag) &&\n" ++
        "    window[p + '_completed'] === true &&\n" ++
        "    window[p + '_fetched_bytes'] > 0 &&\n" ++
        "    re.test(statusText);\n" ++
        "}})()",
        .{ prefix, tag },
    ) catch return false;
    if (!client.evalTrue(check_expr)) return false;

    // Verify no TLA unsettled error or wrapped module error in events
    let i: usize = 0;
    while (i < evt_total.*) : (i += 1) {
        const p = evt_params[i];
        if (std.mem.eql(u8, evt_methods[i], "Runtime.exceptionThrown")) {
            if (std.mem.indexOf(u8, p, "Top-level await in module is unsettled") != null) return false;
        }
        if (std.mem.eql(u8, evt_methods[i], "Runtime.consoleAPICalled")) {
            if (std.mem.indexOf(u8, p, "\"type\":\"error\"") != null &&
                std.mem.indexOf(u8, p, "[kitesurf] user module") != null)
            {
                return false;
            }
        }
    }
    return true;
}

fn runTlaImportIifeFixProbe(client: *DirectCdpClient, res: *SuiteResult) {
    let evt_methods: [MAX_CAPTURED_EVENTS][]u8 = [""; MAX_CAPTURED_EVENTS];
    let evt_params: [MAX_CAPTURED_EVENTS][]u8 = [""; MAX_CAPTURED_EVENTS];
    let evt_total: usize = 0;
    defer freeEvents(client.alloc, &evt_methods, &evt_params, evt_total);

    let ok = client.setViewport(1280, 720);
    if (ok) {
        const r = sendWithEvents(client, "Runtime.enable", "{}", &evt_methods, &evt_params, &evt_total) catch {
            recordCase(res, "tla-import-iife-fix-probe", false);
            return;
        };
        client.alloc.free(r);
    }
    if (ok) {
        ok = runTlaCase(
            client,
            "http://127.0.0.1:8787/__fixtures/tla-import-bug.html",
            "__bug",
            "bug",
            &evt_methods,
            &evt_params,
            &evt_total,
        );
    }
    if (ok) {
        ok = runTlaCase(
            client,
            "http://127.0.0.1:8787/__fixtures/tla-import-fix.html",
            "__fix",
            "fix",
            &evt_methods,
            &evt_params,
            &evt_total,
        );
    }
    recordCase(res, "tla-import-iife-fix-probe", ok);
}

// ---------------------------------------------------------------------------
// 7. wasm-bake-demo (test/e2e/demo/wasm-bake-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runWasmBakeDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let evt_methods: [MAX_CAPTURED_EVENTS][]u8 = [""; MAX_CAPTURED_EVENTS];
    let evt_params: [MAX_CAPTURED_EVENTS][]u8 = [""; MAX_CAPTURED_EVENTS];
    let evt_total: usize = 0;
    defer freeEvents(client.alloc, &evt_methods, &evt_params, evt_total);

    let ok = client.setViewport(1280, 720);
    if (ok) {
        const r = sendWithEvents(client, "Runtime.enable", "{}", &evt_methods, &evt_params, &evt_total) catch {
            recordCase(res, "wasm-bake-demo", false);
            return;
        };
        client.alloc.free(r);
    }
    if (ok) {
        ok = navigateWithEvents(client, "http://127.0.0.1:8787/__fixtures/wasm-boot.html", &evt_methods, &evt_params, &evt_total);
    }
    if (ok) {
        let ready = false;
        let round: usize = 0;
        while (round < 200) : (round += 1) {
            pumpTimersAndNav(client, 20_000, &evt_methods, &evt_params, &evt_total);
            if (client.evalTrue("document.title.indexOf('WASMBOOT:') === 0")) {
                ready = true;
                break;
            }
        }
        ok = ready;
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  if (document.title.indexOf('WASMBOOT:') !== 0) return false;\n" ++
            "  const actual = JSON.parse(document.title.slice('WASMBOOT:'.length));\n" ++
            "  return actual.probe === 'true' &&\n" ++
            "    actual.streaming === '5' &&\n" ++
            "    actual.streamingModule === 'true' &&\n" ++
            "    actual.bytes === '42' &&\n" ++
            "    actual.compile === 'true' &&\n" ++
            "    actual.syncModule === '2';\n" ++
            "})()",
        );
    }
    if (ok) {
        let i: usize = 0;
        while (i < evt_total) : (i += 1) {
            if (std.mem.eql(u8, evt_methods[i], "Runtime.consoleAPICalled")) {
                if (std.mem.indexOf(u8, evt_params[i], "\"type\":\"error\"") != null &&
                    std.mem.indexOf(u8, evt_params[i], "Wasm code generation disallowed") != null)
                {
                    ok = false;
                    break;
                }
            }
        }
    }
    recordCase(res, "wasm-bake-demo", ok);
}

// ---------------------------------------------------------------------------
// 8. ws-boot-demo (test/e2e/demo/ws-boot-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runWsBootDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(1280, 720);
    if (ok) {
        ok = client.navigate("http://127.0.0.1:8787/__fixtures/ws-boot.html");
    }
    if (ok) {
        ok = waitForTitlePrefix(client, "WSBOOT:", 250);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  if (document.title.indexOf('WSBOOT:') !== 0) return false;\n" ++
            "  const out = JSON.parse(document.title.slice('WSBOOT:'.length));\n" ++
            "  return out.timeout === undefined &&\n" ++
            "    out.ctorState === 0 &&\n" ++
            "    out.constants === '0,1,2,3' &&\n" ++
            "    out.openState === 1 &&\n" ++
            "    Array.isArray(out.events) && out.events.join(',') === 'open,text,bin,close' &&\n" ++
            "    out.text === 'echo:hello' &&\n" ++
            "    out.bin === '1,2,3,250' &&\n" ++
            "    out.code === 4001 &&\n" ++
            "    out.reason === 'bye' &&\n" ++
            "    out.closedState === 3;\n" ++
            "})()",
        );
    }
    recordCase(res, "ws-boot-demo", ok);
}

// ---------------------------------------------------------------------------
// 9. xhr-boot-demo (test/e2e/demo/xhr-boot-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runXhrBootDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(1280, 720);
    if (ok) {
        ok = client.navigate("http://127.0.0.1:8787/__fixtures/xhr-boot.html");
    }
    if (ok) {
        ok = waitForTitlePrefix(client, "XHRBOOT:", 250);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  if (document.title.indexOf('XHRBOOT:') !== 0) return false;\n" ++
            "  const out = JSON.parse(document.title.slice('XHRBOOT:'.length));\n" ++
            "  return out.text === 'kitesurf-xhr-ok' &&\n" ++
            "    out.status === 200 &&\n" ++
            "    out.ctype === true &&\n" ++
            "    out.responseUrlOk === true &&\n" ++
            "    out.allHeadersOk === true &&\n" ++
            "    Array.isArray(out.events) && out.events.join(',') === 'loadstart,sent,rsc2,rsc3,rsc4,load,loadend' &&\n" ++
            "    out.abStatus === 200 &&\n" ++
            "    out.abLen === 41 &&\n" ++
            "    out.rtGuard === 'InvalidStateError' &&\n" ++
            "    out.notFoundViaLoad === true &&\n" ++
            "    out.notFoundStatus === 404;\n" ++
            "})()",
        );
    }
    recordCase(res, "xhr-boot-demo", ok);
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
    runPageScriptDemo(&client, res);
    runScriptExecutionProbe(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runSvgDocumentRender(&client, res);
    runSvgOverflowClip(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runSvgSpriteSidebar(&client, res);
    runTlaImportIifeFixProbe(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 3;
        return;
    };
    defer client.deinit();
    runWasmBakeDemo(&client, res);
    runWsBootDemo(&client, res);
    runXhrBootDemo(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 73 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 9) {
        std.process.exit(1);
    }
}
