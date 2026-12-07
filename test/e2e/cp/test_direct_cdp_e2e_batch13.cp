// test/e2e/cp/test_direct_cdp_e2e_batch13.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 13 (4-thread concurrent, 32MB stack)

import { DirectCdpClient } from "./direct_cdp.cp";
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

fn isGreenPixel(r: u8, g: u8, b: u8): bool {
    return r < 40 && g > 100 && b < 40;
}

fn isRedPixel(r: u8, g: u8, b: u8): bool {
    return r > 200 && g < 40 && b < 40;
}

fn bboxGreen(png: DecodedPng, y0: u32, y1: u32): (BBox)? {
    const y_end = if (y1 < png.height) y1 else png.height;
    let min_x: u32 = png.width;
    let min_y: u32 = png.height;
    let max_x: i64 = -1;
    let max_y: i64 = -1;
    let y: u32 = y0;
    while (y < y_end) : (y += 1) {
        let x: u32 = 0;
        while (x < png.width) : (x += 1) {
            const idx = (@as(usize, y) * @as(usize, png.width) + @as(usize, x)) * 4;
            if (isGreenPixel(png.rgba[idx], png.rgba[idx + 1], png.rgba[idx + 2])) {
                if (x < min_x) min_x = x;
                if (@as(i64, x) > max_x) max_x = @as(i64, x);
                if (y < min_y) min_y = y;
                if (@as(i64, y) > max_y) max_y = @as(i64, y);
            }
        }
    }
    if (max_x < 0) return null;
    return BBox{
        x: min_x,
        y: min_y - y0,
        w: @as(u32, @intCast(max_x)) - min_x + 1,
        h: @as(u32, @intCast(max_y)) - min_y + 1,
    };
}

fn bboxRed(png: DecodedPng, y0: u32, y1: u32): (BBox)? {
    const y_end = if (y1 < png.height) y1 else png.height;
    let min_x: u32 = png.width;
    let min_y: u32 = png.height;
    let max_x: i64 = -1;
    let max_y: i64 = -1;
    let y: u32 = y0;
    while (y < y_end) : (y += 1) {
        let x: u32 = 0;
        while (x < png.width) : (x += 1) {
            const idx = (@as(usize, y) * @as(usize, png.width) + @as(usize, x)) * 4;
            if (isRedPixel(png.rgba[idx], png.rgba[idx + 1], png.rgba[idx + 2])) {
                if (x < min_x) min_x = x;
                if (@as(i64, x) > max_x) max_x = @as(i64, x);
                if (y < min_y) min_y = y;
                if (@as(i64, y) > max_y) max_y = @as(i64, y);
            }
        }
    }
    if (max_x < 0) return null;
    return BBox{
        x: min_x,
        y: min_y - y0,
        w: @as(u32, @intCast(max_x)) - min_x + 1,
        h: @as(u32, @intCast(max_y)) - min_y + 1,
    };
}

// 1. replaced-display-table
fn runReplacedDisplayTable(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<!doctype html><title>t</title>" ++
        "<canvas id=\"c\" style=\"display:table\">fallback</canvas>" ++
        "<video id=\"v\" style=\"display:table\"><source src=\"x.mp4\"></video>" ++
        "<iframe id=\"f\" style=\"display:table\">fallback</iframe>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const sizes = [\"c\", \"v\", \"f\"].map(function(id){" ++
            "  const r = document.getElementById(id).getBoundingClientRect();" ++
            "  return id + \":\" + Math.round(r.width) + \"x\" + Math.round(r.height);" ++
            "}).join(\" \");" ++
            "return sizes === \"c:300x150 v:300x150 f:304x154\";" ++
            "})()",
        );
    }
    recordCase(res, "replaced-display-table", ok);
}

// 2. rehomed-fixed-paint-parent
fn runRehomedFixedPaintParent(client: *DirectCdpClient, res: *SuiteResult) {
    // Subtest 1: a fixed box inside a scrolled fixed box stays put
    let ok = client.setViewport(300, 300);
    if (ok) {
        ok = client.setContent(
            "<!doctype html>" ++
            "<div id=\"outer\" style=\"position: fixed; width: 100px; height: 100px; overflow: auto; background: #e00\">" ++
            "  <div id=\"inner\" style=\"position: fixed; width: 200px; height: 100px; background: rgb(0, 128, 0)\"></div>" ++
            "  <div style=\"height: 500px\"></div>" ++
            "</div>" ++
            "<div style=\"height: 5000px\"></div>" ++
            "<script>outer.scrollTop = 200;</script>",
        );
    }
    if (ok) {
        if (shot := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(shot);
            if (png := decodePng(client.alloc, shot)) {
                defer client.alloc.free(png.rgba);
                let green_ok = false;
                if (gb := bboxGreen(png, 0, 300)) {
                    green_ok = gb.x == 8 && gb.y == 8 && gb.w == 200 && gb.h == 100;
                }
                const red_ok = bboxRed(png, 0, 300) == null;
                ok = green_ok && red_ok;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const a = document.elementFromPoint(50, 50);" ++
            "const b = document.elementFromPoint(150, 100);" ++
            "return a !== null && a.id === \"inner\" && b !== null && b.id === \"inner\";" ++
            "})()",
        );
    }

    // Subtest 2: a fixed box follows the fixed ancestor it is statically placed in
    if (ok) {
        ok = client.setViewport(300, 300);
    }
    if (ok) {
        ok = client.setContent(
            "<!doctype html>" ++
            "<style>" ++
            "  .ancestor, .child { position: fixed; width: 100px; height: 100px; background: rgb(0, 128, 0) }" ++
            "  .ancestor { left: 0; top: 0; background: #e00 }" ++
            "</style>" ++
            "<div class=\"ancestor\"><div class=\"child\" id=\"child\"></div></div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const ancestor = document.querySelector(\".ancestor\");" ++
            "if (!ancestor) return false;" ++
            "ancestor.getBoundingClientRect();" ++
            "ancestor.style.left = \"100px\";" ++
            "return true;" ++
            "})()",
        );
    }
    if (ok) {
        if (shot := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(shot);
            if (png := decodePng(client.alloc, shot)) {
                defer client.alloc.free(png.rgba);
                let green_ok = false;
                if (gb := bboxGreen(png, 0, 300)) {
                    green_ok = gb.x == 100 && gb.y == 0 && gb.w == 100 && gb.h == 100;
                }
                const red_ok = bboxRed(png, 0, 300) == null;
                ok = green_ok && red_ok;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const el = document.elementFromPoint(150, 50);" ++
            "return el !== null && el.id === \"child\";" ++
            "})()",
        );
    }

    recordCase(res, "rehomed-fixed-paint-parent", ok);
}

// 3. root-element-metrics
fn runRootElementMetrics(client: *DirectCdpClient, res: *SuiteResult) {
    // Subtest 1: documentElement reports viewport + scrolling-area metrics
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<style>body { margin: 0 } #tall { width: 100px; height: 3000px; background: #eee }</style>" ++
            "<div id=\"tall\">tall</div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const de = document.documentElement;" ++
            "return de.clientWidth === window.innerWidth &&" ++
            "  de.clientHeight === window.innerHeight &&" ++
            "  de.scrollHeight === 3000 &&" ++
            "  de.scrollWidth === window.innerWidth &&" ++
            "  de === document.querySelector(\"html\");" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.setViewport(1000, 700);
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const de = document.documentElement;" ++
            "return de.clientWidth === 1000 && de.clientHeight === 700 && de.scrollHeight === 3000;" ++
            "})()",
        );
    }

    // Subtest 2: excludes hidden fixed content from document scroll metrics
    if (ok) {
        ok = client.setViewport(800, 600);
    }
    if (ok) {
        ok = client.setContent(
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  #content { height: 1328px }" ++
            "  #overlay { position: fixed; inset: 0; visibility: hidden; overflow: visible }" ++
            "  #long { height: 2996px }" ++
            "  #wide { position: fixed; left: 700px; width: 1600px; height: 1px; visibility: hidden }" ++
            "</style>" ++
            "<div id=\"content\"></div>" ++
            "<div id=\"overlay\"><div id=\"long\"></div></div>" ++
            "<div id=\"wide\"></div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "window.scrollTo(0, 99999);" ++
            "return document.body.scrollHeight === 1328 &&" ++
            "  document.documentElement.scrollHeight === 1328 &&" ++
            "  document.body.scrollWidth === 800 &&" ++
            "  document.documentElement.scrollWidth === 800 &&" ++
            "  window.scrollY === 728;" ++
            "})()",
        );
    }

    // Subtest 3: excludes a fixed body from document scroll metrics
    if (ok) {
        ok = client.setViewport(800, 600);
    }
    if (ok) {
        ok = client.setContent(
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  body { position: fixed; inset: 0 }" ++
            "  #long { height: 3000px }" ++
            "</style>" ++
            "<div id=\"long\"></div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "window.scrollTo(0, 9999);" ++
            "return document.documentElement.scrollHeight === 600 && window.scrollY === 0;" ++
            "})()",
        );
    }

    // Subtest 4: includes root-hoisted absolute content in document scroll metrics
    if (ok) {
        ok = client.setViewport(800, 600);
    }
    if (ok) {
        ok = client.setContent(
            "<style>body { margin: 0 }</style>" ++
            "<div style=\"position: absolute; top: 0px; left: 0; width: 100px; height: 3000px\"></div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "window.scrollTo(0, 2000);" ++
            "return document.documentElement.scrollHeight === 3000 && window.scrollY === 2000;" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.setContent(
            "<style>body { margin: 0 }</style>" ++
            "<div style=\"position: absolute; top: 2000px; left: 0; width: 100px; height: 500px\"></div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "window.scrollTo(0, 2000);" ++
            "return document.documentElement.scrollHeight === 2500 && window.scrollY === 1900;" ++
            "})()",
        );
    }

    // Subtest 5: includes direct non-fixed children in document scroll metrics
    if (ok) {
        ok = client.setViewport(800, 600);
    }
    if (ok) {
        ok = client.setContent("<style>html, body { margin: 0 }</style>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const direct = document.createElement(\"div\");" ++
            "direct.style.cssText = \"width: 1100px; height: 2500px\";" ++
            "document.documentElement.appendChild(direct);" ++
            "return document.documentElement.scrollWidth === 1100 &&" ++
            "  document.documentElement.scrollHeight === 2500;" ++
            "})()",
        );
    }

    // Subtest 6: document scrollWidth counts the body's x-origin
    if (ok) {
        ok = client.setViewport(800, 600);
    }
    if (ok) {
        ok = client.setContent(
            "<style>" ++
            "  html { margin: 0 }" ++
            "  body { margin: 8px }" ++
            "  #wide { width: 1000px; height: 10px }" ++
            "</style>" ++
            "<div id=\"wide\"></div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "return document.documentElement.scrollWidth === 1008 &&" ++
            "  document.body.scrollWidth === 1000;" ++
            "})()",
        );
    }

    // Subtest 7: scroll metrics survive a non-layout child under html
    if (ok) {
        ok = client.setViewport(800, 600);
    }
    if (ok) {
        ok = client.setContent(
            "<!doctype html><html><head></head><body style=\"margin: 0\">" ++
            "  <div style=\"height: 2000px\"></div>" ++
            "</body></html>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "document.documentElement.insertBefore(" ++
            "  document.createComment(\"direct non-layout child\")," ++
            "  document.body" ++
            ");" ++
            "window.scrollTo(0, 9999);" ++
            "return document.documentElement.scrollTop === window.scrollY &&" ++
            "  window.scrollY === 1400 &&" ++
            "  document.documentElement.scrollHeight === 2000;" ++
            "})()",
        );
    }

    recordCase(res, "root-element-metrics", ok);
}

// 4. scrollable-overflow-origin
fn runScrollableOverflowOrigin(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(1000, 700);
    if (ok) {
        ok = client.setContent(
            "<style>" ++
            "  body { margin: 0; }" ++
            "  #col { width: 400px; margin: 0 auto; }" ++
            "  #bleed { width: 1000px; margin-left: -300px; height: 40px; background: #cde; }" ++
            "  #tall { height: 1400px; }" ++
            "</style>" ++
            "<div id=\"col\"><div id=\"bleed\"></div><div id=\"tall\"></div></div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "window.scrollTo(99999, 0);" ++
            "const col = document.getElementById(\"col\");" ++
            "const bleed = document.getElementById(\"bleed\").getBoundingClientRect();" ++
            "return Math.round(bleed.x) === 0 &&" ++
            "  Math.round(bleed.right) === 1000 &&" ++
            "  col.scrollWidth === 700 &&" ++
            "  col.clientWidth === 400 &&" ++
            "  document.body.scrollWidth === 1000 &&" ++
            "  document.documentElement.scrollWidth === 1000 &&" ++
            "  window.scrollX === 0;" ++
            "})()",
        );
    }
    recordCase(res, "scrollable-overflow-origin", ok);
}

// 5. size-container-abspos
fn runSizeContainerAbspos(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(200, 200);
    if (ok) {
        ok = client.setContent(
            "<!doctype html>" ++
            "<style>body { margin: 0; background: #fff }</style>" ++
            "<div style=\"position: relative; width: 100px; height: 100px; background: #e00\">" ++
            "  <div style=\"container-type: inline-size; height: 0\">" ++
            "    <div style=\"position: absolute; inset: 0; background: rgb(0, 128, 0)\"></div>" ++
            "  </div>" ++
            "</div>",
        );
    }
    if (ok) {
        if (shot := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(shot);
            if (png := decodePng(client.alloc, shot)) {
                defer client.alloc.free(png.rgba);
                let green_ok = false;
                if (gb := bboxGreen(png, 0, 200)) {
                    green_ok = gb.x == 0 && gb.y == 0 && gb.w == 100 && gb.h == 100;
                }
                ok = green_ok;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    recordCase(res, "size-container-abspos", ok);
}

// 6. source-dimensions
fn runSourceDimensions(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<picture><source id=\"s\" width=\"320\" height=\"x\"></picture>" ++
        "<script>" ++
        "  (function () {" ++
        "    var s = document.getElementById(\"s\");" ++
        "    var read = [s.width, s.height, document.createElement(\"source\").width];" ++
        "    s.height = 7.9;" ++
        "    globalThis.__sourceReport = JSON.stringify({ read: read, written: s.getAttribute(\"height\") });" ++
        "  })();" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "if (!globalThis.__sourceReport) return false;" ++
            "const r = JSON.parse(globalThis.__sourceReport);" ++
            "return JSON.stringify(r.read) === \"[320,0,0]\" && r.written === \"7\";" ++
            "})()",
        );
    }
    recordCase(res, "source-dimensions", ok);
}

// 7. static-node-list-item
fn runStaticNodeListItem(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<!doctype html><html><body></body></html>");
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "document.body.innerHTML = \"<p id=a></p><p id=b></p>\";" ++
            "const list = document.querySelectorAll(\"p\");" ++
            "return list.item(0) === list[0] && list[0].id === \"a\" &&" ++
            "  list.item(1) === list[1] && list[1].id === \"b\" &&" ++
            "  list.item(2) === null &&" ++
            "  document.querySelectorAll(\"::before\").item(0) === null;" ++
            "})()",
        );
    }
    recordCase(res, "static-node-list-item", ok);
}

// 8. template-content-parse
fn runTemplateContentParse(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<!doctype html>" ++
        "<template id=\"markup\"><p class=\"x\">from markup</p></template>" ++
        "<div id=\"host\"><template shadowrootmode=\"open\"><span id=\"inner\">shadow</span></template></div>" ++
        "<div id=\"mount\"></div>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const markup = document.getElementById(\"markup\");" ++
            "const mount = document.getElementById(\"mount\");" ++
            "mount.innerHTML = '<template id=\"dyn\"><b>from innerHTML</b></template>';" ++
            "const dyn = document.getElementById(\"dyn\");" ++
            "const host = document.getElementById(\"host\");" ++
            "const mEl = markup.content.querySelector(\".x\");" ++
            "const dEl = dyn.content.querySelector(\"b\");" ++
            "const sEl = host.shadowRoot ? host.shadowRoot.getElementById(\"inner\") : null;" ++
            "return (mEl ? mEl.textContent : null) === \"from markup\" &&" ++
            "  markup.childNodes.length === 0 &&" ++
            "  document.querySelector(\".x\") === null &&" ++
            "  (dEl ? dEl.textContent : null) === \"from innerHTML\" &&" ++
            "  (sEl ? sEl.textContent : null) === \"shadow\";" ++
            "})()",
        );
    }
    recordCase(res, "template-content-parse", ok);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runReplacedDisplayTable(&client, res);
    runRehomedFixedPaintParent(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runRootElementMetrics(&client, res);
    runScrollableOverflowOrigin(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runSizeContainerAbspos(&client, res);
    runSourceDimensions(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runStaticNodeListItem(&client, res);
    runTemplateContentParse(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 13 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
