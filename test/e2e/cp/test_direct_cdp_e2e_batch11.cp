// test/e2e/cp/test_direct_cdp_e2e_batch11.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 11 (4-thread concurrent, 32MB stack)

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

struct Bbox {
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

fn extractJsonInt(json: []const u8, key: []const u8): (i64)? {
    let pat_buf: [128]u8 = undefined;
    const pat = std.fmt.bufPrint(&pat_buf, "\"{s}\":", .{key}) catch return null;
    const pos = std.mem.indexOf(u8, json, pat) orelse return null;
    let i = pos + pat.len;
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

fn isRed(r: u8, g: u8, b: u8): bool {
    return r > 150 && g < 80 && b < 80;
}

fn isRedText(r: u8, g: u8, b: u8): bool {
    return r > 150 && g < 100 && b < 100;
}

fn isBlue(r: u8, g: u8, b: u8): bool {
    return r < 80 && g < 80 && b > 150;
}

fn isGreen(r: u8, g: u8, b: u8): bool {
    return r < 80 && g > 100 && b < 80;
}

fn isBlack(r: u8, g: u8, b: u8): bool {
    return r < 60 && g < 60 && b < 60;
}

fn pngBbox(png: DecodedPng, y0: u32, y1: u32, pred: fn (u8, u8, u8): bool): (Bbox)? {
    const max_y = if (y1 < png.height) y1 else png.height;
    let min_x: u32 = png.width;
    let min_y: u32 = max_y;
    let max_x: u32 = 0;
    let max_y_hit: u32 = 0;
    let found = false;

    let y: u32 = y0;
    while (y < max_y) : (y += 1) {
        let x: u32 = 0;
        while (x < png.width) : (x += 1) {
            const i = (@as(usize, y) * @as(usize, png.width) + @as(usize, x)) * 4;
            if (pred(png.rgba[i], png.rgba[i + 1], png.rgba[i + 2])) {
                if (!found) {
                    found = true;
                    min_x = x;
                    max_x = x;
                    min_y = y;
                    max_y_hit = y;
                } else {
                    if (x < min_x) min_x = x;
                    if (x > max_x) max_x = x;
                    if (y < min_y) min_y = y;
                    if (y > max_y_hit) max_y_hit = y;
                }
            }
        }
    }

    if (!found) return null;
    return Bbox{
        x: min_x,
        y: min_y - y0,
        w: max_x - min_x + 1,
        h: max_y_hit - min_y + 1,
    };
}

fn paintClipBox(client: *DirectCdpClient, alloc: std.mem.Allocator, clip_css: []const u8, box_css: []const u8): (Bbox)? {
    let html_buf: [2048]u8 = undefined;
    const html = std.fmt.bufPrint(
        &html_buf,
        "<!doctype html><meta charset=\"utf-8\"><style>html, body, .clip {{ margin: 0; height: 100% }} body {{ background: #fff }} .clip {{ {s} }} .box {{ background: #e00; {s} }}</style><div class=\"clip\"><div class=\"box\"></div></div>",
        .{ clip_css, box_css },
    ) catch return null;
    if (!client.setContent(html)) return null;
    const png_bytes = captureScreenshotPng(client, alloc) orelse return null;
    defer alloc.free(png_bytes);
    const png = decodePng(alloc, png_bytes) orelse return null;
    defer alloc.free(png.rgba);
    return pngBbox(png, 0, 200, isRed);
}

fn evalAndCheckBindingEvent(client: *DirectCdpClient, expr_json: []const u8, needle: []const u8): bool {
    let out_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let evt_cnt: usize = 0;
    const req = CdpRequest{
        id: client.next_id,
        method: "Runtime.evaluate",
        params_raw: expr_json,
    };
    client.next_id += 1;
    const resp = CdpDispatcher.dispatch(client.session, req, client.out_buf, &out_evts, &evt_cnt);
    if (!resp.isOk()) return false;

    let i: usize = 0;
    while (i < evt_cnt) : (i += 1) {
        if (std.mem.eql(u8, out_evts[i].method, "Runtime.bindingCalled")) {
            if (std.mem.indexOf(u8, out_evts[i].params_json, needle) != null) {
                return true;
            }
        }
    }
    return false;
}

// 1. abspos-escapes-overflow-clip
fn runAbsposEscapesOverflowClip(client: *DirectCdpClient, res: *SuiteResult) {
    const alloc = client.alloc;
    const abs_css = "position: absolute; left: 0; top: 0; width: 300px; height: 40px";
    const pinned_css = "position: absolute; inset: 0";
    let ok = client.setViewport(400, 200);

    if (ok) {
        if (escaped := paintClipBox(client, alloc, "width: 120px; overflow: hidden", abs_css)) {
            ok = escaped.x == 0 && escaped.w == 300;
        } else {
            ok = false;
        }
    }
    if (ok) {
        if (pinned := paintClipBox(client, alloc, "width: 120px; overflow: hidden", pinned_css)) {
            ok = pinned.x == 0 && pinned.y == 0 && pinned.w == 400 && pinned.h == 200;
        } else {
            ok = false;
        }
    }
    if (ok) {
        if (clipped := paintClipBox(client, alloc, "width: 120px; overflow: hidden; position: relative", abs_css)) {
            ok = clipped.w == 120;
        } else {
            ok = false;
        }
    }
    if (ok) {
        if (in_flow := paintClipBox(client, alloc, "width: 120px; overflow: hidden", "width: 300px; height: 40px")) {
            ok = in_flow.w == 120;
        } else {
            ok = false;
        }
    }
    if (ok) {
        if (fixed := paintClipBox(client, alloc, "width: 120px; overflow: hidden", "position: fixed; left: 0; top: 0; width: 300px; height: 40px")) {
            ok = fixed.w == 300;
        } else {
            ok = false;
        }
    }
    if (ok) {
        if (no_clip := paintClipBox(client, alloc, "width: 120px", abs_css)) {
            ok = no_clip.w == 300;
        } else {
            ok = false;
        }
    }

    recordCase(res, "abspos-escapes-overflow-clip", ok);
}

// 2. anonymous-block-style-flush
fn runAnonymousBlockStyleFlush(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<style>@keyframes nudge { to { transform: translateY(10px) } } #anim { animation: nudge 7s infinite alternate }</style>" ++
        "<div id=anim>animated</div>",
    );
    if (ok) {
        ok = client.evalTrue("document.getElementById('anim').getBoundingClientRect().width >= 0");
    }
    if (ok) {
        ok = client.evalTrue("document.getElementById('anim').getBoundingClientRect().width >= 0");
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(src){" ++
            "  document.body.innerHTML = '<img id=img width=64 height=64 src=\"' + src + '\"><div>block</div>';" ++
            "  const rect = document.getElementById('img').getBoundingClientRect();" ++
            "  return rect.width === 64 && rect.height === 64;" ++
            "})('data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAgAAAAICAIAAABLbSncAAAAEklEQVR4nGP4z8CAFWEXHbQSACj/P8Fu7N9hAAAAAElFTkSuQmCC')",
        );
    }
    recordCase(res, "anonymous-block-style-flush", ok);
}

// 3. blank-page-document
fn runBlankPageDocument(client: *DirectCdpClient, res: *SuiteResult) {
    // Subtest 1: fresh page has a document without navigating
    let ok = client.evalTrue(
        "(function(){" ++
        "  const r = {" ++
        "    win: typeof window," ++
        "    doc: typeof document," ++
        "    body: typeof document.body," ++
        "    title: typeof document.title" ++
        "  };" ++
        "  return r.win === 'object' && r.doc === 'object' && r.body === 'object' && r.title === 'string';" ++
        "})()",
    );

    // Subtest 2: addBinding before any navigate installs on the blank page
    if (ok) {
        const bres = client.send("Runtime.addBinding", "{\"name\":\"ksBlankBinding\"}") catch "";
        if (bres.len > 0) {
            client.alloc.free(bres);
            ok = client.evalTrue("typeof globalThis.ksBlankBinding === 'function' && typeof window.ksBlankBinding === 'function'");
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = evalAndCheckBindingEvent(
            client,
            "{\"expression\":\"window.ksBlankBinding('from-blank'); null\",\"returnByValue\":true}",
            "from-blank",
        );
    }

    // Subtest 3: puppeteer exposeFunction round-trips with no navigation
    if (ok) {
        const bres2 = client.send("Runtime.addBinding", "{\"name\":\"__ks_expose_cb\"}") catch "";
        if (bres2.len > 0) {
            client.alloc.free(bres2);
            ok = client.evalTrue(
                "(function(){" ++
                "  window.__ks_cbs = {};" ++
                "  window.__ks_seq = 0;" ++
                "  window.__ks_res = null;" ++
                "  window.ksBlankCompute = function(){" ++
                "    const id = ++window.__ks_seq;" ++
                "    const args = Array.prototype.slice.call(arguments);" ++
                "    return new Promise(function(resolve){" ++
                "      window.__ks_cbs[id] = resolve;" ++
                "      window.__ks_expose_cb(JSON.stringify({ id: id, args: args }));" ++
                "    });" ++
                "  };" ++
                "  return typeof window.ksBlankCompute === 'function';" ++
                "})()",
            );
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = evalAndCheckBindingEvent(
            client,
            "{\"expression\":\"window.ksBlankCompute(6, 7).then(function(v){ window.__ks_res = v; }); null\",\"returnByValue\":true}",
            "__ks_expose_cb",
        );
    }
    if (ok) {
        ok = client.evalTrue("window.__ks_cbs[1] && window.__ks_cbs[1](6 * 7); true");
    }
    if (ok) {
        ok = client.evalTrue("window.__ks_res === 42");
    }

    recordCase(res, "blank-page-document", ok);
}

// 4. flex-svg-intrinsic
fn runFlexSvgIntrinsic(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<style>" ++
        "  * { box-sizing: border-box; margin: 0; padding: 0; }" ++
        "  .outer { width: 160px; height: 220px; display: flex; justify-content: center; }" ++
        "  figure { flex: 1 1 50%; max-width: 200px; height: 200px; position: relative; }" ++
        "  .legend { display: flex; flex: 1 1 0%; justify-content: center; height: 200px; }" ++
        "  .chart { flex: 1 1 0%; min-width: 0; position: relative; }" ++
        "  svg { width: 100%; height: 104px; display: block; }" ++
        "</style>" ++
        "<div class=\"outer\">" ++
        "  <figure><div class=\"legend\"><div class=\"chart\"><svg viewBox=\"0 0 165 104\"></svg></div></div></figure>" ++
        "  <figure><div class=\"legend\"><div class=\"chart\"><svg viewBox=\"0 0 155 104\"></svg></div></div></figure>" ++
        "</div>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "  const figs = [...document.querySelectorAll('figure')].map(function(el){" ++
            "    const r = el.getBoundingClientRect();" ++
            "    return { x: r.x, width: r.width };" ++
            "  });" ++
            "  return figs.length === 2 && figs[0].x === 0 && figs[0].width === 80 && figs[1].x === 80 && figs[1].width === 80;" ++
            "})()",
        );
    }

    if (ok) {
        ok = client.setContent(
            "<style>" ++
            "  * { box-sizing: border-box; margin: 0; padding: 0; }" ++
            "  .outer { width: 160px; height: 220px; display: flex; justify-content: center; }" ++
            "  figure { flex: 1 1 50%; max-width: 200px; height: 200px; position: relative; }" ++
            "  .legend { display: flex; flex-direction: column; flex-wrap: wrap; gap: 8px 16px; flex: 1 1 0%; justify-content: space-between; height: 200px; }" ++
            "  .item { display: flex; flex-direction: column; flex: 0 1 auto; }" ++
            "  .label { display: flex; }" ++
            "  .marker { width: 10.5px; height: 10.5px; }" ++
            "  .chart { flex: 1 1 0%; position: relative; overflow: hidden; }" ++
            "  .abs { position: absolute; }" ++
            "  .auto { width: 100%; height: 100%; min-width: 0; aspect-ratio: 165 / 102; overflow: hidden; }" ++
            "  .auto > div { width: 165px; height: 102px; overflow: hidden; }" ++
            "  svg { display: block; }" ++
            "</style>" ++
            "<div class=\"outer\">" ++
            "  <figure><div class=\"legend\"><div class=\"item\"><div class=\"label\"><span class=\"marker\"></span>Requests</div><div class=\"value\">100</div></div><div class=\"chart\"><div class=\"abs\"><div class=\"auto\"><div><svg viewBox=\"0 0 165 102\"></svg></div></div></div></div><div class=\"item\"><div class=\"label\"><span class=\"marker\"></span>Responses</div><div class=\"value\">100</div></div></div></figure>" ++
            "  <figure><div class=\"legend\"><div class=\"item\"><div class=\"label\"><span class=\"marker\"></span>Requests</div><div class=\"value\">100</div></div><div class=\"chart\"><div class=\"abs\"><div class=\"auto\"><div><svg viewBox=\"0 0 155 102\"></svg></div></div></div></div><div class=\"item\"><div class=\"label\"><span class=\"marker\"></span>Responses</div><div class=\"value\">100</div></div></div></figure>" ++
            "</div>",
        );
        if (ok) {
            ok = client.evalTrue(
                "(function(){" ++
                "  const figs = [...document.querySelectorAll('figure')].map(function(el){ return el.getBoundingClientRect().width; });" ++
                "  return figs.length === 2 && figs.every(function(w){ return w > 60 && w < 100; });" ++
                "})()",
            );
        }
    }

    if (ok) {
        ok = client.setContent(
            "<style>" ++
            "  * { box-sizing: border-box; margin: 0; padding: 0; }" ++
            "  .section { width: 160px; height: 229px; display: flex; gap: 16px; }" ++
            "  hr { width: 1px; height: 100%; }" ++
            "  .row { width: 100%; display: flex; justify-content: center; }" ++
            "  figure { flex: 1 1 50%; max-width: 200px; height: 200px; position: relative; }" ++
            "  .legend { display: flex; flex-direction: column; flex-wrap: wrap; gap: 8px 16px; flex: 1 1 0%; justify-content: space-between; min-height: 100%; }" ++
            "  .item { display: flex; flex-direction: column; flex: 0 1 auto; }" ++
            "  .label { display: flex; align-items: center; font-size: 14px; }" ++
            "  .marker { display: block; width: 10.5px; height: 10.5px; min-height: 10.5px; margin-right: 6px; }" ++
            "  .value { font-size: 20px; }" ++
            "  .chart { flex: 1 1 0%; position: relative; overflow: hidden; }" ++
            "  .abs { position: absolute; }" ++
            "  .auto { width: 100%; height: 100%; min-width: 0; aspect-ratio: 165 / 102; overflow: hidden; }" ++
            "  .auto > div { width: 165px; height: 102px; overflow: hidden; }" ++
            "  svg { max-width: 100%; }" ++
            "</style>" ++
            "<div class=\"section\"><hr><div class=\"row\">" ++
            "  <figure><div class=\"legend\"><div class=\"item\"><div class=\"label\"><span class=\"marker\"></span>Requests</div><div class=\"value\">100</div></div><div class=\"chart\"><div class=\"abs\"><div class=\"auto\"><div><svg viewBox=\"0 0 165 102\"></svg></div></div></div></div><div class=\"item\"><div class=\"label\"><span class=\"marker\"></span>Responses</div><div class=\"value\">100</div></div></div></figure>" ++
            "  <figure><div class=\"legend\"><div class=\"item\"><div class=\"label\"><span class=\"marker\"></span>Requests</div><div class=\"value\">100</div></div><div class=\"chart\"><div class=\"abs\"><div class=\"auto\"><div><svg viewBox=\"0 0 155 102\"></svg></div></div></div></div><div class=\"item\"><div class=\"label\"><span class=\"marker\"></span>Responses</div><div class=\"value\">100</div></div></div></figure>" ++
            "</div></div>",
        );
        if (ok) {
            ok = client.evalTrue(
                "(function(){" ++
                "  const figs = [...document.querySelectorAll('figure')].map(function(el){ return el.getBoundingClientRect().width; });" ++
                "  return figs.length === 2 && figs.every(function(w){ return w > 60 && w < 100; });" ++
                "})()",
            );
        }
    }

    recordCase(res, "flex-svg-intrinsic", ok);
}

// 5. flex-wrap-stretch-fit
fn navigateDataHtml11(client: *DirectCdpClient, alloc: std.mem.Allocator, html: []const u8): bool {
    const prefix = "data:text/html;charset=utf-8,";
    const cap = prefix.len + html.len * 3 + 4;
    let buf = alloc.alloc(u8, cap) catch return false;
    defer alloc.free(buf);
    @memcpy(buf[0..prefix.len], prefix);
    let pos: usize = prefix.len;
    const hex = "0123456789ABCDEF";
    let i: usize = 0;
    while (i < html.len) : (i += 1) {
        const c = html[i];
        const unencoded = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '!' || c == '~' || c == '*' || c == '\'' || c == '(' || c == ')';
        if (unencoded) {
            buf[pos] = c;
            pos += 1;
        } else {
            buf[pos] = '%';
            buf[pos + 1] = hex[@as(usize, (c >> 4) & 0x0f)];
            buf[pos + 2] = hex[@as(usize, c & 0x0f)];
            pos += 3;
        }
    }
    return client.navigate(buf[0..pos]);
}

fn runFlexWrapStretchFit(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(1280, 720) && navigateDataHtml11(
        client,
        client.alloc,
        "<style>" ++
        "  html, body { margin: 0; }" ++
        "  body { width: 300px; }" ++
        "  .row { display: inline-flex; flex-wrap: wrap; padding: 0 20px; }" ++
        "  .row > i { display: block; width: 100px; height: 20px; }" ++
        "</style>" ++
        "<span class=\"row\"><i></i><i></i><i></i><i></i></span>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "  const rect = document.querySelector('.row').getBoundingClientRect();" ++
            "  return rect.width === 300 && rect.height === 40;" ++
            "})()",
        );
    }

    if (ok) {
        ok = navigateDataHtml11(
            client,
            client.alloc,
            "<style>" ++
            "  html, body { margin: 0; }" ++
            "  body { width: 300px; }" ++
            "  .row {" ++
            "    display: inline-flex;" ++
            "    flex-wrap: wrap;" ++
            "    box-sizing: border-box;" ++
            "    padding: 0 20px;" ++
            "    border: 10px solid;" ++
            "  }" ++
            "  .row > i { display: block; width: 100px; height: 20px; }" ++
            "</style>" ++
            "<span class=\"row\"><i></i><i></i><i></i><i></i></span>",
        );
        if (ok) {
            ok = client.evalTrue(
                "(function(){" ++
                "  const rect = document.querySelector('.row').getBoundingClientRect();" ++
                "  return rect.width === 300 && rect.height === 60;" ++
                "})()",
            );
        }
    }

    recordCase(res, "flex-wrap-stretch-fit", ok);
}

// 6. gradient-tile-count
fn runGradientTileCount(client: *DirectCdpClient, res: *SuiteResult) {
    const alloc = client.alloc;
    const html_dots =
        "<!doctype html><meta charset=\"utf-8\"><style>" ++
        "  body { margin: 0; background: #fff }" ++
        "  .dots { height: 3000px; width: 400px; background: radial-gradient(#000 2px, transparent 2px) 0 0 / 8px 8px }" ++
        "</style><div class=\"dots\"></div>";

    let ok = client.setViewport(400, 200) && client.setContent(html_dots);
    if (ok) {
        if (top_bytes := captureScreenshotPng(client, alloc)) {
            defer alloc.free(top_bytes);
            if (top_png := decodePng(alloc, top_bytes)) {
                defer alloc.free(top_png.rgba);
                if (dots := pngBbox(top_png, 0, 200, isBlack)) {
                    ok = dots.w > 390 && dots.h > 190;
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
        ok = client.evalTrue("window.scrollTo(0, 2000); true");
    }
    if (ok) {
        if (sc_bytes := captureScreenshotPng(client, alloc)) {
            defer alloc.free(sc_bytes);
            if (sc_png := decodePng(alloc, sc_bytes)) {
                defer alloc.free(sc_png.rgba);
                if (later := pngBbox(sc_png, 0, 200, isBlack)) {
                    ok = later.h > 190;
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
        const html_vp =
            "<!doctype html><style>" ++
            "  html, body { margin: 0; height: 100% }" ++
            "  body { background: #fff radial-gradient(#000 2px, transparent 2px) 0 0 / 8px 8px }" ++
            "</style>";
        ok = client.setViewport(1440, 900) && client.setContent(html_vp);
        if (ok) {
            if (vp_bytes := captureScreenshotPng(client, alloc)) {
                defer alloc.free(vp_bytes);
                if (vp_png := decodePng(alloc, vp_bytes)) {
                    defer alloc.free(vp_png.rgba);
                    if (dots := pngBbox(vp_png, 0, 900, isBlack)) {
                        ok = dots.w > 1430 && dots.h > 890;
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
            const info = client.send("Kitesurf.getRendererInfo", "{}") catch "";
            if (info.len > 0) {
                defer alloc.free(info);
                const frames = extractJsonInt(info, "framesRendered") orelse 0;
                if (wasm_bytes := extractJsonInt(info, "rendererWasmBytes")) {
                    ok = frames >= 1 && wasm_bytes < 96 * 1024 * 1024;
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
    }

    recordCase(res, "gradient-tile-count", ok);
}

// 7. hoisted-inline-rebreak
fn runHoistedInlineRebreak(client: *DirectCdpClient, res: *SuiteResult) {
    const alloc = client.alloc;
    const html =
        "<!doctype html><meta charset=\"utf-8\"><style>" ++
        "  body { margin: 0; background: #fff; font: 20px/1.4 monospace }" ++
        "  #far { height: 40px; color: #888 }" ++
        "  #host { position: relative; width: 400px }" ++
        "  #para { margin: 0; color: #e00 }" ++
        "  #para::before { content: '*'; position: absolute; top: 0; left: 0; color: #00e }" ++
        "</style>" ++
        "<div id=\"far\">far</div>" ++
        "<div id=\"host\"><p id=\"para\">red red red red red</p></div>" ++
        "<script>" ++
        "  window.repaintFar = function () {" ++
        "    document.getElementById('far').style.color = '#777';" ++
        "  };" ++
        "</script>";

    let ok = client.setViewport(500, 200) && client.setContent(html);
    let bx: u32 = 0;
    let by: u32 = 0;
    let bw: u32 = 0;
    let bh: u32 = 0;

    if (ok) {
        if (png_bytes := captureScreenshotPng(client, alloc)) {
            defer alloc.free(png_bytes);
            if (png := decodePng(alloc, png_bytes)) {
                defer alloc.free(png.rgba);
                if (before := pngBbox(png, 0, 200, isRedText)) {
                    bx = before.x;
                    by = before.y;
                    bw = before.w;
                    bh = before.h;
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
        ok = client.evalTrue("window.repaintFar(); true");
    }

    if (ok) {
        if (png_bytes := captureScreenshotPng(client, alloc)) {
            defer alloc.free(png_bytes);
            if (png := decodePng(alloc, png_bytes)) {
                defer alloc.free(png.rgba);
                if (after := pngBbox(png, 0, 200, isRedText)) {
                    ok = after.x == bx && after.y == by && after.w == bw && after.h == bh;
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

    recordCase(res, "hoisted-inline-rebreak", ok);
}

// 8. hoisted-overflow-clip
fn runHoistedOverflowClip(client: *DirectCdpClient, res: *SuiteResult) {
    const alloc = client.alloc;
    const html =
        "<!doctype html><meta charset=\"utf-8\"><style>" ++
        "  body { margin: 0; background: #fff }" ++
        "  .z { position: absolute; z-index: 1 }" ++
        "  .band { height: 120px; position: relative }" ++
        "</style>" ++
        "<div class=\"band\">" ++
        "  <div style=\"position: absolute; left: 20px; top: 20px; width: 60px; height: 60px; overflow: hidden\">" ++
        "    <div style=\"position: relative\">" ++
        "      <div class=\"z\" style=\"left: 20px; top: 20px; width: 100px; height: 100px; background: #e00\"></div>" ++
        "    </div>" ++
        "  </div>" ++
        "</div>" ++
        "<div class=\"band\">" ++
        "  <div id=\"scroller\" style=\"position: absolute; left: 20px; top: 0; width: 120px; height: 80px; overflow: auto\">" ++
        "    <div style=\"height: 300px; position: relative\">" ++
        "      <div class=\"z\" style=\"left: 10px; top: 50px; width: 50px; height: 200px; background: #00e\"></div>" ++
        "    </div>" ++
        "  </div>" ++
        "</div>" ++
        "<div class=\"band\">" ++
        "  <div style=\"width: 20px; height: 20px; overflow: hidden\">" ++
        "    <div class=\"z\" style=\"left: 40px; top: 0; width: 40px; height: 40px; background: #080\"></div>" ++
        "  </div>" ++
        "</div>" ++
        "<div style=\"height: 0; overflow: hidden\">" ++
        "  <div style=\"position: relative\">" ++
        "    <div class=\"z\" style=\"left: 0; top: 0; width: 300px; height: 300px; background: #e00\"></div>" ++
        "  </div>" ++
        "</div>" ++
        "<script>document.getElementById(\"scroller\").scrollTop = 40</script>";

    let ok = client.setViewport(400, 480) && client.setContent(html);
    if (ok) {
        if (png_bytes := captureScreenshotPng(client, alloc)) {
            defer alloc.free(png_bytes);
            if (png := decodePng(alloc, png_bytes)) {
                defer alloc.free(png.rgba);
                let red1_ok = false;
                if (b1 := pngBbox(png, 0, 120, isRed)) {
                    red1_ok = b1.x == 40 && b1.y == 40 && b1.w == 40 && b1.h == 40;
                }
                let blue_ok = false;
                if (b2 := pngBbox(png, 120, 240, isBlue)) {
                    blue_ok = b2.x == 30 && b2.y == 10 && b2.w == 50 && b2.h == 70;
                }
                let green_ok = false;
                if (b3 := pngBbox(png, 240, 360, isGreen)) {
                    green_ok = b3.x == 40 && b3.y == 0 && b3.w == 40 && b3.h == 40;
                }
                const red2_null = pngBbox(png, 120, 480, isRed) == null;
                ok = red1_ok && blue_ok && green_ok && red2_null;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    recordCase(res, "hoisted-overflow-clip", ok);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runAbsposEscapesOverflowClip(&client, res);
    runAnonymousBlockStyleFlush(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runBlankPageDocument(&client, res);
    runFlexSvgIntrinsic(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runFlexWrapStretchFit(&client, res);
    runGradientTileCount(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runHoistedInlineRebreak(&client, res);
    runHoistedOverflowClip(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 11 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
