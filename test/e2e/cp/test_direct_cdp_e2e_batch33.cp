// test/e2e/cp/test_direct_cdp_e2e_batch33.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 33 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 uncovered pure DOM/JS/Layout/CDP suites:
//   1. svg-dash-stroke (test/e2e/svg-dash-stroke.e2e.test.ts)
//   2. svg-dynamic-text-upgrade (test/e2e/svg-dynamic-text-upgrade.e2e.test.ts)
//   3. svg-paint-fidelity (test/e2e/svg-paint-fidelity.e2e.test.ts)
//   4. internals-not-global (test/e2e/internals-not-global.e2e.test.ts)
//   5. boa-call-receiver (test/e2e/boa-call-receiver.e2e.test.ts)
//   6. boa-prototype-chain (test/e2e/boa-prototype-chain.e2e.test.ts)
//   7. boa-realm-intrinsics (test/e2e/boa-realm-intrinsics.e2e.test.ts)
//   8. floating-popup (test/e2e/floating-popup.e2e.test.ts)

import { DirectCdpClient } from "./direct_cdp.cp";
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

fn isRedPixel(r: u8, g: u8, b: u8): bool {
    return r > 150 && g < 100 && b < 100;
}

fn isGreenPixel(r: u8, g: u8, b: u8): bool {
    return g > 120 && r < 100 && b < 100;
}

fn isBluePixel(r: u8, g: u8, b: u8): bool {
    return b > 120 && r < 100 && g < 100;
}

fn isStrictRedPixel(r: u8, g: u8, b: u8): bool {
    return r > 150 && g < 80 && b < 80;
}

fn isStrictBluePixel(r: u8, g: u8, b: u8): bool {
    return r < 80 && g < 80 && b > 150;
}

fn findBBox(png: DecodedPng, y_start: u32, y_end: u32, pred: *const fn (u8, u8, u8): bool): (BBox)? {
    let min_x: u32 = png.width;
    let min_y: u32 = y_end;
    let max_x: u32 = 0;
    let max_y: u32 = 0;
    let found = false;

    const y_lim = if (y_end < png.height) y_end else png.height;
    let y: u32 = y_start;
    while (y < y_lim) : (y += 1) {
        let x: u32 = 0;
        while (x < png.width) : (x += 1) {
            const idx = (@as(usize, y) * @as(usize, png.width) + @as(usize, x)) * 4;
            if (pred(png.rgba[idx], png.rgba[idx + 1], png.rgba[idx + 2])) {
                if (!found) {
                    min_x = x;
                    min_y = y;
                    max_x = x;
                    max_y = y;
                    found = true;
                } else {
                    if (x < min_x) min_x = x;
                    if (y < min_y) min_y = y;
                    if (x > max_x) max_x = x;
                    if (y > max_y) max_y = y;
                }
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

fn dispatchMouseEvent(client: *DirectCdpClient, event_type: []const u8, x: i32, y: i32, button: []const u8, click_count: i32): bool {
    let buf: [256]u8 = undefined;
    const params = if (click_count > 0)
        std.fmt.bufPrint(&buf, "{{\"type\":\"{s}\",\"x\":{d},\"y\":{d},\"button\":\"{s}\",\"clickCount\":{d}}}", .{ event_type, x, y, button, click_count }) catch return false
    else
        std.fmt.bufPrint(&buf, "{{\"type\":\"{s}\",\"x\":{d},\"y\":{d}}}", .{ event_type, x, y }) catch return false;
    const res = client.send("Input.dispatchMouseEvent", params) catch return false;
    defer client.alloc.free(res);
    return std.mem.indexOf(u8, res, "\"error\"") == null;
}

fn mouseMove(client: *DirectCdpClient, x: i32, y: i32): bool {
    return dispatchMouseEvent(client, "mouseMoved", x, y, "none", 0);
}

fn mouseClick(client: *DirectCdpClient, x: i32, y: i32): bool {
    if (!dispatchMouseEvent(client, "mouseMoved", x, y, "none", 0)) return false;
    if (!dispatchMouseEvent(client, "mousePressed", x, y, "left", 1)) return false;
    return dispatchMouseEvent(client, "mouseReleased", x, y, "left", 1);
}

fn pollEvalTrue(client: *DirectCdpClient, expr: []const u8, max_ms: i64): bool {
    const start = nowMs();
    while (nowMs() - start < max_ms) {
        if (client.evalTrue(expr)) return true;
        * = usleep(50_000);
    }
    return false;
}

// 1. svg-dash-stroke (test/e2e/svg-dash-stroke.e2e.test.ts)
fn runSvgDashStroke(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(400, 100);
    if (ok) {
        ok = client.setContent(
            "<style>body { margin: 0; background: #fff }</style>" ++
            "<svg id=\"s\" viewBox=\"0 0 400 60\" style=\"width:400px\">" ++
            "  <line x1=\"0\" y1=\"15\" x2=\"400\" y2=\"15\" stroke=\"#000000\" stroke-width=\"6\" stroke-dasharray=\"20 20\"/>" ++
            "  <line x1=\"0\" y1=\"45\" x2=\"400\" y2=\"45\" stroke=\"#000000\" stroke-width=\"6\"/>" ++
            "</svg>",
        );
    }
    if (ok) {
        if (png_bytes := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(png_bytes);
            if (png := decodePng(client.alloc, png_bytes)) {
                defer client.alloc.free(png.rgba);
                let dashed_runs: u32 = 0;
                let dashed_ink: u32 = 0;
                let in_run = false;
                if (15 < png.height) {
                    let x: u32 = 0;
                    while (x < png.width) : (x += 1) {
                        const i = (@as(usize, 15) * @as(usize, png.width) + @as(usize, x)) * 4;
                        const dark = png.rgba[i] < 100 && png.rgba[i + 1] < 100 && png.rgba[i + 2] < 100;
                        if (dark) {
                            dashed_ink += 1;
                            if (!in_run) dashed_runs += 1;
                            in_run = true;
                        } else {
                            in_run = false;
                        }
                    }
                }
                let solid_runs: u32 = 0;
                let solid_ink: u32 = 0;
                in_run = false;
                if (45 < png.height) {
                    let x: u32 = 0;
                    while (x < png.width) : (x += 1) {
                        const i = (@as(usize, 45) * @as(usize, png.width) + @as(usize, x)) * 4;
                        const dark = png.rgba[i] < 100 && png.rgba[i + 1] < 100 && png.rgba[i + 2] < 100;
                        if (dark) {
                            solid_ink += 1;
                            if (!in_run) solid_runs += 1;
                            in_run = true;
                        } else {
                            in_run = false;
                        }
                    }
                }
                if (dashed_runs != 10 || dashed_ink <= 150 || dashed_ink >= 250 ||
                    solid_runs != 1 || solid_ink <= 390)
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
    recordCase(res, "svg-dash-stroke", ok);
}

// 2. svg-dynamic-text-upgrade (test/e2e/svg-dynamic-text-upgrade.e2e.test.ts)
fn runSvgDynamicTextUpgrade(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(600, 300);
    if (ok) {
        ok = client.setContent(
            "<style>body { margin: 0; background: #fff }</style>" ++
            "<script>" ++
            "  setTimeout(function () {" ++
            "    var NS = \"http://www.w3.org/2000/svg\";" ++
            "    var svg = document.createElementNS(NS, \"svg\");" ++
            "    svg.setAttribute(\"width\", \"400\");" ++
            "    svg.setAttribute(\"height\", \"100\");" ++
            "    var t = document.createElementNS(NS, \"text\");" ++
            "    t.setAttribute(\"x\", \"10\");" ++
            "    t.setAttribute(\"y\", \"60\");" ++
            "    t.setAttribute(\"font-size\", \"40\");" ++
            "    t.setAttribute(\"fill\", \"#f00\");" ++
            "    t.textContent = \"Svg Text\";" ++
            "    svg.appendChild(t);" ++
            "    document.body.appendChild(svg);" ++
            "    setTimeout(function () { document.title = \"INJECTED\"; }, 200);" ++
            "  }, 50);" ++
            "</script>",
        );
    }
    if (ok) {
        ok = pollEvalTrue(client, "document.title === 'INJECTED'", 20_000);
    }
    if (ok) {
        * = usleep(500_000);
        if (png_bytes := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(png_bytes);
            if (png := decodePng(client.alloc, png_bytes)) {
                defer client.alloc.free(png.rgba);
                if (red := findBBox(png, 0, 100, &isRedPixel)) {
                    if (red.w <= 60 || red.w >= 300 || red.h <= 15 || red.h >= 70) {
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
    }
    recordCase(res, "svg-dynamic-text-upgrade", ok);
}

// 3. svg-paint-fidelity (test/e2e/svg-paint-fidelity.e2e.test.ts)
fn runSvgPaintFidelity(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(420, 500);
    if (ok) {
        ok = client.setContent(
            "<style>body { margin: 0; background: #fff }</style>" ++
            "<div style=\"width:400px\"><svg id=\"css-sized\" viewBox=\"0 0 100 50\" style=\"width:400px\"><rect width=\"100\" height=\"50\" fill=\"#00aa00\"/></svg></div>" ++
            "<div style=\"width:400px\"><svg id=\"ratio-only\" viewBox=\"0 0 100 50\"><rect width=\"100\" height=\"50\" fill=\"#0000cc\"/></svg></div>" ++
            "<div style=\"width:400px\"><svg id=\"with-text\" viewBox=\"0 0 200 40\" style=\"width:400px\"><text x=\"0\" y=\"30\" font-size=\"30\" fill=\"#cc0000\">TEXT</text></svg></div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const boxes = ['css-sized', 'ratio-only', 'with-text'].map(function(id){" ++
            "  const r = document.getElementById(id).getBoundingClientRect();" ++
            "  return [id, Math.round(r.y), Math.round(r.width), Math.round(r.height)];" ++
            "});" ++
            "return JSON.stringify(boxes) === JSON.stringify([" ++
            "  ['css-sized', 0, 400, 200]," ++
            "  ['ratio-only', 205, 400, 200]," ++
            "  ['with-text', 410, 400, 80]" ++
            "]);" ++
            "})()",
        );
    }
    if (ok) {
        if (png_bytes := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(png_bytes);
            if (png := decodePng(client.alloc, png_bytes)) {
                defer client.alloc.free(png.rgba);
                if (g := findBBox(png, 0, 200, &isGreenPixel)) {
                    if (g.x != 0 || g.y != 0 || g.w != 400 || g.h != 200) ok = false;
                } else {
                    ok = false;
                }
                if (b := findBBox(png, 205, 405, &isBluePixel)) {
                    if (b.x != 0 || b.y != 0 || b.w != 400 || b.h != 200) ok = false;
                } else {
                    ok = false;
                }
                if (r := findBBox(png, 410, 490, &isRedPixel)) {
                    if (r.w <= 60 || r.h <= 20 || r.h >= 80) ok = false;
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
    recordCase(res, "svg-paint-fidelity", ok);
}

// 4. internals-not-global (test/e2e/internals-not-global.e2e.test.ts)
fn runInternalsNotGlobal(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<script>" ++
        "  const prefix = /^__(ks|KS|Ks|memprof)/;" ++
        "  const key = Symbol.for(\"kitesurf.internals\");" ++
        "  const descriptor = Object.getOwnPropertyDescriptor(globalThis, key);" ++
        "  document.body.dataset.out = JSON.stringify({" ++
        "    globals: Object.getOwnPropertyNames(globalThis).filter(function(n){ return prefix.test(n); }).sort()," ++
        "    windowKeys: Object.keys(window).filter(function(n){ return prefix.test(n); })," ++
        "    recordIsObject: typeof globalThis[key] === \"object\"," ++
        "    enumerable: descriptor && descriptor.enumerable," ++
        "    writable: descriptor && descriptor.writable," ++
        "    configurable: descriptor && descriptor.configurable," ++
        "    hookOnRecord: typeof globalThis[key].pumpDueTimers" ++
        "  });" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const out = JSON.parse(document.body.dataset.out || 'null');" ++
            "if (!out) return false;" ++
            "return JSON.stringify(out.globals) === JSON.stringify(['__ks_import', '__ks_resolve_import_map']) &&" ++
            "  JSON.stringify(out.windowKeys) === '[]' &&" ++
            "  out.recordIsObject === true &&" ++
            "  out.enumerable === false &&" ++
            "  out.writable === false &&" ++
            "  out.configurable === false &&" ++
            "  out.hookOnRecord === 'function';" ++
            "})()",
        );
    }
    recordCase(res, "internals-not-global", ok);
}

// 5. boa-call-receiver (test/e2e/boa-call-receiver.e2e.test.ts)
fn runBoaCallReceiver(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<!doctype html><script>" ++
        "window.handProbe = function (cb) {" ++
        "  return cb(function () {" ++
        "    \"use strict\";" ++
        "    if (this === undefined || this === null) return String(this);" ++
        "    if (this === window) return \"window\";" ++
        "    return typeof this + \":\" + (typeof this === \"object\" ? JSON.stringify(this) : String(this));" ++
        "  });" ++
        "};" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const hand = Reflect.get(window, 'handProbe');" ++
            "if (typeof hand !== 'function') return false;" ++
            "const got = hand(function(f){ return [" ++
            "  Reflect.apply(f, 'abc', [])," ++
            "  [0].map(f, 5)[0]," ++
            "  Reflect.apply(f, true, [])," ++
            "  Reflect.apply(f, null, [])," ++
            "  Reflect.apply(f, globalThis, [])," ++
            "  Reflect.apply(f, { k: 1 }, [])," ++
            "  f()," ++
            "  f.call('abc')" ++
            "]; });" ++
            "return JSON.stringify(got) === JSON.stringify([" ++
            "  'string:abc', 'number:5', 'boolean:true', 'null', 'window', 'object:{\"k\":1}', 'undefined', 'string:abc'" ++
            "]);" ++
            "})()",
        );
    }
    recordCase(res, "boa-call-receiver", ok);
}

// 6. boa-prototype-chain (test/e2e/boa-prototype-chain.e2e.test.ts)
fn runBoaPrototypeChain(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<!doctype html><title>t</title><body><script>" ++
        "window.__v8Object = { a: 1 };" ++
        "window.__v8Array = [1, 2];" ++
        "window.__v8Null = Object.create(null);" ++
        "var s = document.createElement(\"script\");" ++
        "s.textContent = " ++
        "  \"var lookupGetter = function (object, prop) {\" +" ++
        "  \"  while (object !== null) {\" +" ++
        "  \"    var desc = Object.getOwnPropertyDescriptor(object, prop);\" +" ++
        "  \"    if (desc) return desc.get || desc.value;\" +" ++
        "  \"    object = Object.getPrototypeOf(object);\" +" ++
        "  \"  }\" +" ++
        "  \"  return null;\" +" ++
        "  \"};\" +" ++
        "  \"var div = document.createElement('div');\" +" ++
        "  \"var parentNode = lookupGetter(Element.prototype, 'parentNode');\" +" ++
        "  \"document.body.appendChild(div);\" +" ++
        "  \"window.__result = {\" +" ++
        "  \"  elementProto: Object.getPrototypeOf(Element.prototype) === Node.prototype,\" +" ++
        "  \"  divProto: Object.getPrototypeOf(div) === HTMLDivElement.prototype,\" +" ++
        "  \"  isPrototypeOf: Node.prototype.isPrototypeOf(div),\" +" ++
        "  \"  parentNodeGetter: typeof parentNode === 'function' && parentNode.call(div) === document.body,\" +" ++
        "  \"  v8Object: Object.getPrototypeOf(window.__v8Object) === Object.prototype,\" +" ++
        "  \"  v8Array: Object.getPrototypeOf(window.__v8Array) === Array.prototype,\" +" ++
        "  \"  v8Null: Object.getPrototypeOf(window.__v8Null) === null\" +" ++
        "  \"};\";" ++
        "document.head.appendChild(s);" ++
        "</script></body>",
    );
    if (ok) {
        ok = pollEvalTrue(client, "!!globalThis.__result", 20_000);
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const r = globalThis.__result;" ++
            "return !!r && r.elementProto === true && r.divProto === true &&" ++
            "  r.isPrototypeOf === true && r.parentNodeGetter === true &&" ++
            "  r.v8Object === true && r.v8Array === true && r.v8Null === true;" ++
            "})()",
        );
    }
    recordCase(res, "boa-prototype-chain", ok);
}

// 7. boa-realm-intrinsics (test/e2e/boa-realm-intrinsics.e2e.test.ts)
fn runBoaRealmIntrinsics(client: *DirectCdpClient, res: *SuiteResult) {
    const markup =
        "<script>" ++
        "  window.__probe = function (o) {" ++
        "    var ctor = o != null && o.constructor;" ++
        "    return {" ++
        "      ctorName: ctor && ctor.name," ++
        "      isV8Object: ctor === Object," ++
        "      isV8Array: ctor === Array," ++
        "      paperIsPlainObject: !!(ctor && (ctor === Object || ctor.name === \"Object\"))" ++
        "    };" ++
        "  };" ++
        "  window.__ctorRoundTrips = function (o) {" ++
        "    var made = new o.constructor();" ++
        "    return typeof made === \"object\" && Object.keys(made).length === 0;" ++
        "  };" ++
        "  window.__namedCtor = function (o) {" ++
        "    return o.constructor.name;" ++
        "  };" ++
        "</script>";

    let ok = client.setContent(markup);
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const g = globalThis;" ++
            "const plainObject = g.__probe({ insert: false });" ++
            "const array = g.__probe([1, 2, 3]);" ++
            "const map = g.__probe(new Map());" ++
            "const date = g.__probe(new Date(0));" ++
            "const roundTrips = g.__ctorRoundTrips({ a: 1 });" ++
            "return plainObject.ctorName === 'Object' && plainObject.isV8Object === true &&" ++
            "  plainObject.isV8Array === false && plainObject.paperIsPlainObject === true &&" ++
            "  array.ctorName === 'Array' && array.isV8Object === false &&" ++
            "  array.isV8Array === true && array.paperIsPlainObject === false &&" ++
            "  map.ctorName === 'Map' && date.ctorName === 'Date' && roundTrips === true;" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.setContent(markup);
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const g = globalThis;" ++
            "function Widget() { this.kind = 'widget'; }" ++
            "const w = new Widget();" ++
            "class Bag extends Array {}" ++
            "const name = g.__namedCtor(w);" ++
            "const probe = g.__probe(w);" ++
            "const subclassName = g.__namedCtor(new Bag());" ++
            "return name === 'Widget' && probe.isV8Object === false &&" ++
            "  probe.ctorName === 'Widget' && subclassName === 'Bag';" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.setContent(markup);
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const node = document.createElement('div');" ++
            "node.ctor = Object;" ++
            "return node.ctor === Object;" ++
            "})()",
        );
    }
    recordCase(res, "boa-realm-intrinsics", ok);
}

fn checkPopupScreenshotBBox(client: *DirectCdpClient, html: []const u8, exp_x: u32, exp_y: u32, exp_w: u32, exp_h: u32): bool {
    if (!client.setViewport(400, 200)) return false;
    if (!client.setContent(html)) return false;
    const png_bytes = captureScreenshotPng(client, client.alloc) ?? return false;
    defer client.alloc.free(png_bytes);
    const png = decodePng(client.alloc, png_bytes) ?? return false;
    defer client.alloc.free(png.rgba);
    const box = findBBox(png, 0, 200, &isStrictRedPixel) ?? return false;
    return box.x == exp_x && box.y == exp_y && box.w == exp_w && box.h == exp_h;
}

// 8. floating-popup (test/e2e/floating-popup.e2e.test.ts)
fn runFloatingPopup(client: *DirectCdpClient, res: *SuiteResult) {
    // Test 1: pointer input reaches a popup moved by a transform
    let ok = client.setViewport(1000, 600);
    if (ok) {
        ok = client.setContent(
            "<body style=\"margin:0\">" ++
            "  <header style=\"height:57px\"></header>" ++
            "  <div id=\"portal\"><div id=\"positioner\" style=\"position:absolute;left:0;top:0\">" ++
            "    <div role=\"menu\" style=\"width:144px\">" ++
            "      <div id=\"profile\" role=\"menuitem\" style=\"height:33px\">Profile</div>" ++
            "      <div id=\"appearance\" role=\"menuitem\" style=\"height:33px\">Appearance</div>" ++
            "    </div>" ++
            "  </div></div>" ++
            "  <script>" ++
            "    window.log = [];" ++
            "    for (const t of [\"mouseenter\", \"click\"]) {" ++
            "      document.addEventListener(t, function(e) {" ++
            "        if (e.target.id && e.target.getAttribute(\"role\") === \"menuitem\") log.push(t + \":\" + e.target.id);" ++
            "      }, true);" ++
            "    }" ++
            "    requestAnimationFrame(function() {" ++
            "      document.getElementById(\"positioner\").style.transform = \"translate(840px, 48px)\";" ++
            "      window.positioned = true;" ++
            "    });" ++
            "  </script>",
        );
    }
    if (ok) {
        ok = pollEvalTrue(client, "Reflect.get(window, 'positioned') === true", 10_000);
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const p = document.elementFromPoint(912, 97);" ++
            "const l = document.elementFromPoint(72, 49);" ++
            "return (p && p.id === 'appearance') && (l && l.tagName === 'HEADER');" ++
            "})()",
        );
    }
    if (ok) {
        ok = mouseMove(client, 912, 64);
        * = usleep(100_000);
        if (ok) ok = mouseMove(client, 912, 97);
        * = usleep(100_000);
        if (ok) ok = mouseClick(client, 912, 97);
    }
    if (ok) {
        ok = client.evalTrue(
            "JSON.stringify(Reflect.get(window, 'log')) === JSON.stringify(['mouseenter:profile', 'mouseenter:appearance', 'click:appearance'])",
        );
    }

    // Test 2: a popup rendered after its fixed backdrop takes the hits
    if (ok) {
        ok = client.setViewport(1000, 600);
    }
    if (ok) {
        ok = client.setContent(
            "<html style=\"height:100%\"><body style=\"margin:0;height:100%;overflow:hidden\">" ++
            "<div style=\"height:100%\"><header style=\"height:57px\"></header></div>" ++
            "<div id=\"portal\">" ++
            "  <div id=\"backdrop\" role=\"presentation\" style=\"position:fixed;inset:0\"></div>" ++
            "  <div style=\"position:absolute;left:0;top:0;transform:translate(840px,48px)\">" ++
            "    <div role=\"menu\" style=\"width:144px\"><div id=\"appearance\" style=\"height:33px\">Appearance</div></div>" ++
            "  </div>" ++
            "</div>" ++
            "<script>" ++
            "  window.clicks = [];" ++
            "  addEventListener(\"click\", function(e){ clicks.push(e.target.id); });" ++
            "</script>",
        );
    }
    if (ok) {
        ok = mouseClick(client, 912, 64) && mouseClick(client, 300, 300);
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const it = document.elementFromPoint(912, 64);" ++
            "const out = document.elementFromPoint(300, 300);" ++
            "return (it && it.id === 'appearance') && (out && out.id === 'backdrop') &&" ++
            "  JSON.stringify(Reflect.get(window, 'clicks')) === JSON.stringify(['appearance', 'backdrop']);" ++
            "})()",
        );
    }

    // Test 3: every item of a submenu in a nested portal takes its click
    if (ok) {
        ok = client.setViewport(1280, 800);
    }
    if (ok) {
        ok = client.setContent(
            "<html style=\"height:100%\"><body style=\"margin:0;height:100%;overflow:hidden\">" ++
            "  <div style=\"isolation:isolate;height:100%\">" ++
            "    <input id=\"search\" style=\"position:relative;z-index:1;display:block;margin-top:211px;width:940px;height:38px\">" ++
            "  </div>" ++
            "  <div id=\"portal\">" ++
            "    <div id=\"backdrop\" style=\"position:fixed;inset:0\"></div>" ++
            "    <div style=\"position:absolute;left:0;top:0;transform:translate(1060px,53px)\">" ++
            "      <div role=\"menu\" style=\"width:204px;height:256px;pointer-events:none\"><div style=\"height:109px\"></div>" ++
            "        <div id=\"appearance\" style=\"height:33px;pointer-events:auto\">Appearance</div></div>" ++
            "    </div>" ++
            "    <div>" ++
            "      <div style=\"position:absolute;left:0;top:0;transform:translate(910px,162px)\">" ++
            "        <div role=\"menu\" style=\"width:144px\">" ++
            "          <div id=\"light\" style=\"height:33px\">Light mode</div>" ++
            "          <div id=\"dark\" style=\"height:33px\">Dark mode</div>" ++
            "          <div id=\"system\" style=\"height:33px\">System</div>" ++
            "        </div>" ++
            "      </div>" ++
            "    </div>" ++
            "  </div>" ++
            "  <script>" ++
            "    window.clicks = [];" ++
            "    addEventListener(\"click\", function(e){ clicks.push(e.target.id); });" ++
            "  </script>",
        );
    }
    if (ok) {
        ok = mouseClick(client, 982, 178) &&
            mouseClick(client, 982, 211) &&
            mouseClick(client, 982, 244) &&
            mouseClick(client, 1162, 178) &&
            mouseClick(client, 300, 228);
    }
    if (ok) {
        ok = client.evalTrue(
            "JSON.stringify(Reflect.get(window, 'clicks')) === JSON.stringify(['light', 'dark', 'system', 'appearance', 'backdrop'])",
        );
    }

    // Test 4: body overflow:hidden does not clip a popup below the body's box
    if (ok) {
        ok = checkPopupScreenshotBBox(
            client,
            "<body style=\"margin:0;overflow:hidden\"><header style=\"height:40px\"></header>" ++
            "<div><div style=\"position:absolute;left:20px;top:80px;width:150px;height:80px;background:#e00\"></div></div>",
            20, 80, 150, 80,
        );
    }

    // Test 5: a fixed box paints under a later positioned sibling
    if (ok) {
        ok = client.setViewport(400, 200);
        if (ok) {
            ok = client.setContent(
                "<body style=\"margin:0\"><div>" ++
                "  <div style=\"position:fixed;left:0;top:0;width:200px;height:100px;background:#e00\"></div>" ++
                "  <div style=\"position:absolute;left:100px;top:50px;width:200px;height:100px;background:#00e\"></div>" ++
                "</div>",
            );
        }
        if (ok) {
            if (png_bytes := captureScreenshotPng(client, client.alloc)) {
                defer client.alloc.free(png_bytes);
                if (png := decodePng(client.alloc, png_bytes)) {
                    defer client.alloc.free(png.rgba);
                    if (150 < png.width && 75 < png.height) {
                        const i_blue = (@as(usize, 75) * @as(usize, png.width) + 150) * 4;
                        const i_red = (@as(usize, 75) * @as(usize, png.width) + 50) * 4;
                        if (!isStrictBluePixel(png.rgba[i_blue], png.rgba[i_blue + 1], png.rgba[i_blue + 2]) ||
                            !isStrictRedPixel(png.rgba[i_red], png.rgba[i_red + 1], png.rgba[i_red + 2]))
                        {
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
        }
    }

    // Test 6: a fixed box still escapes a clipping ancestor
    if (ok) {
        ok = checkPopupScreenshotBBox(
            client,
            "<body style=\"margin:0\"><div id=\"wrap\" style=\"height:20px;overflow:hidden\"><div>" ++
            "<div style=\"position:fixed;left:0;top:50px;width:300px;height:40px;background:#e00\"></div></div></div>",
            0, 50, 300, 40,
        );
    }
    if (ok) {
        ok = checkPopupScreenshotBBox(
            client,
            "<body style=\"margin:0\"><div style=\"height:20px;overflow:hidden\">" ++
            "<div style=\"position:fixed;left:0;top:50px;width:300px;height:40px;background:#e00\"></div></div>",
            0, 50, 300, 40,
        );
    }
    if (ok) {
        ok = client.setViewport(400, 200) &&
            client.setContent(
                "<body style=\"margin:0\"><div id=\"wrap\" style=\"height:20px;\"><div>" ++
                "<div style=\"position:fixed;left:0;top:50px;width:300px;height:40px;background:#e00\"></div></div></div>",
            ) &&
            client.evalTrue("(function(){ const w = document.getElementById('wrap'); if (w) w.style.overflow = 'hidden'; return true; })()");
        if (ok) {
            * = usleep(100_000);
            if (png_bytes := captureScreenshotPng(client, client.alloc)) {
                defer client.alloc.free(png_bytes);
                if (png := decodePng(client.alloc, png_bytes)) {
                    defer client.alloc.free(png.rgba);
                    if (box := findBBox(png, 0, 200, &isStrictRedPixel)) {
                        if (box.x != 0 || box.y != 50 || box.w != 300 || box.h != 40) ok = false;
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
    }

    recordCase(res, "floating-popup", ok);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runSvgDashStroke(&client, res);
    runSvgDynamicTextUpgrade(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runSvgPaintFidelity(&client, res);
    runInternalsNotGlobal(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runBoaCallReceiver(&client, res);
    runBoaPrototypeChain(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runBoaRealmIntrinsics(&client, res);
    runFloatingPopup(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 33 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
