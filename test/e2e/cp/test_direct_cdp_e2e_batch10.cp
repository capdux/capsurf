// test/e2e/cp/test_direct_cdp_e2e_batch10.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 10 (4-thread concurrent, 32MB stack)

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

fn isRedPixel(r: u8, g: u8, b: u8): bool {
    return r > 150 && g < 80 && b < 80;
}

fn isPinkPixel(r: u8, g: u8, b: u8): bool {
    return r > 200 && g > 120 && g < 220 && b > 120 && b < 220;
}

fn isBrightRed(r: u8, g: u8, b: u8): bool {
    return r > 200 && g < 80 && b < 80;
}

fn isBrightGreen(r: u8, g: u8, b: u8): bool {
    return g > 200 && r < 80 && b < 80;
}

fn isBrightBlue(r: u8, g: u8, b: u8): bool {
    return b > 200 && r < 80 && g < 80;
}

fn isMagenta(r: u8, g: u8, b: u8): bool {
    return r > 200 && b > 200 && g < 80;
}

fn bboxHasPixel(png: DecodedPng, y_start: u32, y_end: u32, pred: fn (u8, u8, u8): bool): bool {
    const max_y = if (y_end < png.height) y_end else png.height;
    let y: u32 = y_start;
    while (y < max_y) : (y += 1) {
        let x: u32 = 0;
        while (x < png.width) : (x += 1) {
            const idx = (@as(usize, y) * @as(usize, png.width) + @as(usize, x)) * 4;
            if (pred(png.rgba[idx], png.rgba[idx + 1], png.rgba[idx + 2])) {
                return true;
            }
        }
    }
    return false;
}

fn countPixels(png: DecodedPng, pred: fn (u8, u8, u8): bool): u32 {
    let n: u32 = 0;
    let i: usize = 0;
    while (i + 3 < png.rgba.len) : (i += 4) {
        if (pred(png.rgba[i], png.rgba[i + 1], png.rgba[i + 2])) {
            n += 1;
        }
    }
    return n;
}

// 1. idl-interface-shape
fn runIdlInterfaceShape(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<p id=\"status\">init</p>" ++
        "<script>" ++
        "  var names = [\"ValidityState\", \"TimeRanges\", \"MediaError\"," ++
        "    \"CanvasRenderingContext2D\", \"Storage\", \"Navigation\", \"HTMLElement\"];" ++
        "  var report = {};" ++
        "  for (var i = 0; i < names.length; i++) {" ++
        "    var n = names[i];" ++
        "    var C = globalThis[n];" ++
        "    if (typeof C !== \"function\") { report[n] = { missing: true }; continue; }" ++
        "    var p = C.prototype;" ++
        "    var d = null;" ++
        "    while (p && !d) {" ++
        "      d = Object.getOwnPropertyDescriptor(p, Symbol.toStringTag);" ++
        "      if (!d) p = Object.getPrototypeOf(p);" ++
        "    }" ++
        "    report[n] = {" ++
        "      name: C.name," ++
        "      ctorTag: Object.prototype.toString.call(C)," ++
        "      protoTag: Object.prototype.toString.call(C.prototype)," ++
        "      tagIsData: !!d && (\"value\" in d)," ++
        "      tagEnumerable: !!d && !!d.enumerable," ++
        "    };" ++
        "  }" ++
        "  globalThis.__idlReport = JSON.stringify(report);" ++
        "  document.getElementById(\"status\").textContent = \"done\";" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "if (typeof HTMLDocument !== 'function' || !(document instanceof HTMLDocument)) return false;" ++
            "if (!globalThis.__idlReport) return false;" ++
            "const report = JSON.parse(globalThis.__idlReport);" ++
            "const names = ['ValidityState', 'TimeRanges', 'MediaError', 'CanvasRenderingContext2D', 'Storage', 'Navigation', 'HTMLElement'];" ++
            "for (const name of names) {" ++
            "  const e = report[name];" ++
            "  if (!e || e.name !== name || e.ctorTag !== '[object Function]' || e.protoTag !== '[object ' + name + ']' || e.tagIsData !== true || e.tagEnumerable !== false) return false;" ++
            "}" ++
            "return true;" ++
            "})()",
        );
    }
    recordCase(res, "idl-interface-shape", ok);
}

// 2. incremental-shadow-insert
fn runIncrementalShadowInsert(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<!doctype html>" ++
        "<meta charset=\"utf-8\">" ++
        "<div id=\"host\"></div>" ++
        "<script>" ++
        "  const host = document.getElementById(\"host\");" ++
        "  const sr = host.attachShadow({ mode: \"open\" });" ++
        "  const style = document.createElement(\"style\");" ++
        "  style.textContent = \".card{height:40px;margin:4px}\";" ++
        "  sr.appendChild(style);" ++
        "  const nested = document.createElement(\"div\");" ++
        "  sr.appendChild(nested);" ++
        "  const mk = (i) => { const d = document.createElement(\"div\"); d.className = \"card\"; d.textContent = \"card \" + i; return d; };" ++
        "  window.insertShadow = (n) => { for (let i = 0; i < n; i++) sr.appendChild(mk(i)); };" ++
        "  window.insertNested = (n) => { for (let i = 0; i < n; i++) nested.appendChild(mk(i)); };" ++
        "  window.cardHeights = (root) => {" ++
        "    const el = root === \"nested\" ? nested : sr;" ++
        "    return [...el.querySelectorAll(\".card\")].map((c) => Math.round(c.getBoundingClientRect().height));" ++
        "  };" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "document.getElementById('host').getBoundingClientRect();" ++
            "window.insertShadow(5);" ++
            "const shadow = window.cardHeights('shadow');" ++
            "if (JSON.stringify(shadow) !== '[40,40,40,40,40]') return false;" ++
            "window.insertNested(5);" ++
            "const nested = window.cardHeights('nested');" ++
            "return JSON.stringify(nested) === '[40,40,40,40,40]';" ++
            "})()",
        );
    }
    recordCase(res, "incremental-shadow-insert", ok);
}

// 3. inline-opacity
fn runInlineOpacity(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(400, 200);
    if (ok) {
        ok = client.setContent(
            "<style>" ++
            "  body { margin: 0; background: #fff; font: 40px/50px sans-serif; color: #e00 }" ++
            "  p { margin: 0; height: 50px }" ++
            "</style>" ++
            "<p><span style=\"opacity: 0\">HIDDEN</span></p>" ++
            "<p><b style=\"opacity: 0\"><i>nested <u>deco</u></i></b></p>" ++
            "<p><span style=\"opacity: 0; background: #e00; padding: 0 10px\">bg</span></p>" ++
            "<p><span style=\"opacity: 0.4\">faint</span></p>",
        );
    }
    if (ok) {
        const png_bytes = captureScreenshotPng(client, client.alloc) orelse {
            recordCase(res, "inline-opacity", false);
            return;
        };
        defer client.alloc.free(png_bytes);
        const png = decodePng(client.alloc, png_bytes) orelse {
            recordCase(res, "inline-opacity", false);
            return;
        };
        defer client.alloc.free(png.rgba);

        const top_red = bboxHasPixel(png, 0, 150, isRedPixel);
        const top_pink = bboxHasPixel(png, 0, 150, isPinkPixel);
        const bot_red = bboxHasPixel(png, 150, 200, isRedPixel);
        const bot_pink = bboxHasPixel(png, 150, 200, isPinkPixel);
        ok = !top_red && !top_pink && !bot_red && bot_pink;
    }
    recordCase(res, "inline-opacity", ok);
}

// 4. inline-style-attribute-resync
fn runInlineStyleAttributeResync(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<div id=\"t\">x</div>" ++
        "<script>" ++
        "  const el = document.getElementById(\"t\");" ++
        "  const cs = (p) => getComputedStyle(el)[p];" ++
        "  const out = {};" ++
        "  el.style[\"transition-delay\"] = \"1ms\";" ++
        "  el.style = \"\";" ++
        "  out.cssTextAfterStringSetter = el.style.cssText;" ++
        "  out.attrAfterStringSetter = el.getAttribute(\"style\");" ++
        "  el.style.rotate = \"1deg\";" ++
        "  out.attrAfterWrite = el.getAttribute(\"style\");" ++
        "  out.rotateAfterWrite = cs(\"rotate\");" ++
        "  el.style.rotate = \"hypot(1grad)\";" ++
        "  out.rotateAfterSecondWrite = cs(\"rotate\");" ++
        "  el.setAttribute(\"style\", \"color: rgb(1, 2, 3); margin-left: 7px\");" ++
        "  out.colorAfterSetAttribute = el.style.color;" ++
        "  out.marginAfterSetAttribute = el.style.marginLeft;" ++
        "  out.rotateAfterSetAttribute = el.style.rotate;" ++
        "  el.style.marginLeft = \"9px\";" ++
        "  out.attrAfterSetAttributeWrite = el.getAttribute(\"style\");" ++
        "  el.style.zIndex = \"11\";" ++
        "  el.removeAttribute(\"style\");" ++
        "  out.lengthAfterRemove = el.style.length;" ++
        "  el.style.setProperty(\"z-index\", \"1e1\");" ++
        "  out.zIndexAfterInvalidWrite = cs(\"z-index\");" ++
        "  out.attrAfterInvalidWrite = el.getAttribute(\"style\");" ++
        "  window.__out = out;" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const r = window.__out;" ++
            "if (!r) return false;" ++
            "return r.cssTextAfterStringSetter === '' && " ++
            "  r.attrAfterStringSetter === '' && " ++
            "  r.attrAfterWrite === 'rotate: 1deg;' && " ++
            "  r.rotateAfterWrite === '1deg' && " ++
            "  r.rotateAfterSecondWrite === '0.9deg' && " ++
            "  r.colorAfterSetAttribute === 'rgb(1, 2, 3)' && " ++
            "  r.marginAfterSetAttribute === '7px' && " ++
            "  r.rotateAfterSetAttribute === '' && " ++
            "  !r.attrAfterSetAttributeWrite.includes('rotate') && " ++
            "  r.attrAfterSetAttributeWrite.includes('margin-left: 9px') && " ++
            "  r.attrAfterSetAttributeWrite.includes('color: rgb(1, 2, 3)') && " ++
            "  r.lengthAfterRemove === 0 && " ++
            "  r.zIndexAfterInvalidWrite === 'auto' && " ++
            "  !(r.attrAfterInvalidWrite ?? '').includes('z-index');" ++
            "})()",
        );
    }
    recordCase(res, "inline-style-attribute-resync", ok);
}

// 5. inline-style-flush
fn runInlineStyleFlush(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.navigate("data:text/html,<!doctype html><div id='t'>x</div>");
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const t = document.getElementById('t');" ++
            "if (!t) return false;" ++
            "const out = {};" ++
            "t.style.color = 'rgb(none none none)';" ++
            "out.specifiedNone = t.style.getPropertyValue('color');" ++
            "out.computedNone = getComputedStyle(t).color;" ++
            "t.style.setProperty('margin', '10px');" ++
            "t.style.setProperty('margin-left', '5px');" ++
            "t.style.setProperty('margin', '20px');" ++
            "out.marginLeft = getComputedStyle(t).marginLeft;" ++
            "t.style.removeProperty('margin-top');" ++
            "out.removedTop = getComputedStyle(t).marginTop;" ++
            "out.survivingRight = getComputedStyle(t).marginRight;" ++
            "out.noneAfterRemoval = getComputedStyle(t).color;" ++
            "t.style.color = 'rgb(102, 51, 153)';" ++
            "t.style.backgroundColor = '';" ++
            "t.style.backgroundColor = 'rgb(from currentColor r g b)';" ++
            "out.currentcolorBg = getComputedStyle(t).backgroundColor;" ++
            "return out.specifiedNone === 'rgb(0, 0, 0)' && " ++
            "  out.computedNone === 'color(srgb none none none)' && " ++
            "  out.marginLeft === '20px' && " ++
            "  out.removedTop === '0px' && " ++
            "  out.survivingRight === '20px' && " ++
            "  out.noneAfterRemoval === 'color(srgb none none none)' && " ++
            "  out.currentcolorBg === 'color(srgb 0.4 0.2 0.6)';" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.navigate("data:text/html,<!doctype html><div id='t'>x</div>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const t = document.getElementById('t');" ++
            "if (!t) return false;" ++
            "const out = {};" ++
            "t.style.background = 'none';" ++
            "out.afterBackground = t.style.length;" ++
            "for (const p of ['background-image','background-position','background-size','background-repeat','background-attachment','background-origin','background-clip','background-color']) " ++
            "  t.style.setProperty(p, '');" ++
            "out.afterLonghandClears = t.style.length;" ++
            "out.backgroundRead = t.style.getPropertyValue('background');" ++
            "out.attrAfterClears = t.getAttribute('style') ?? '';" ++
            "t.style.gap = '10px 20%';" ++
            "out.afterGap = t.style.length;" ++
            "t.style.setProperty('grid-row-gap', '');" ++
            "out.afterRowAlias = t.style.length;" ++
            "out.columnGapSurvives = t.style.getPropertyValue('column-gap');" ++
            "t.style.setProperty('grid-column-gap', '');" ++
            "out.afterColumnAlias = t.style.length;" ++
            "t.style.margin = '1px 2px';" ++
            "out.afterMargin = t.style.length;" ++
            "t.style.removeProperty('margin');" ++
            "out.afterMarginRemove = t.style.length;" ++
            "out.marginTop = t.style.marginTop;" ++
            "return out.afterBackground > 0 && " ++
            "  out.afterLonghandClears === 0 && " ++
            "  out.backgroundRead === '' && " ++
            "  out.attrAfterClears === '' && " ++
            "  out.afterGap === 2 && " ++
            "  out.afterRowAlias === 1 && " ++
            "  out.columnGapSurvives === '20%' && " ++
            "  out.afterColumnAlias === 0 && " ++
            "  out.afterMargin === 4 && " ++
            "  out.afterMarginRemove === 0 && " ++
            "  out.marginTop === '';" ++
            "})()",
        );
    }
    recordCase(res, "inline-style-flush", ok);
}

// 6. inline-visibility-hidden
fn runInlineVisibilityHidden(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(600, 120);
    if (ok) {
        ok = client.setContent(
            "<style>" ++
            "  body { margin: 10px; font: 40px sans-serif; color: rgb(255, 0, 0); }" ++
            "  .pe::after { content: \"PE\"; visibility: hidden; }" ++
            "</style>" ++
            "<div>" ++
            "  <span id=\"text\" style=\"visibility:hidden\">HH</span>" ++
            "  <span class=\"pe\"></span>" ++
            "  <span style=\"visibility:hidden;background:rgb(0,255,0)\">BG</span>" ++
            "  <span style=\"visibility:hidden\"><b style=\"visibility:visible;color:rgb(0,0,255)\">V</b></span>" ++
            "  <span style=\"color:rgb(255,0,255)\">C</span>" ++
            "</div>",
        );
    }
    if (ok) {
        const png_bytes = captureScreenshotPng(client, client.alloc) orelse {
            recordCase(res, "inline-visibility-hidden", false);
            return;
        };
        defer client.alloc.free(png_bytes);
        const png = decodePng(client.alloc, png_bytes) orelse {
            recordCase(res, "inline-visibility-hidden", false);
            return;
        };
        defer client.alloc.free(png.rgba);

        const red_cnt = countPixels(png, isBrightRed);
        const green_cnt = countPixels(png, isBrightGreen);
        const blue_cnt = countPixels(png, isBrightBlue);
        const magenta_cnt = countPixels(png, isMagenta);
        ok = (red_cnt == 0) && (green_cnt == 0) && (blue_cnt > 20) && (magenta_cnt > 20);
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const el = document.getElementById('text');" ++
            "if (!el) return false;" ++
            "return el.getBoundingClientRect().width > 40;" ++
            "})()",
        );
    }
    recordCase(res, "inline-visibility-hidden", ok);
}

// 7. raw-text-inner-html
fn runRawTextInnerHtml(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<script id=\"tpl\" type=\"text/x-not-javascript\">if (a && b < c) run('x > y');</script>" ++
        "<style id=\"css\">.a > .b { content: \"&\"; }</style>" ++
        "<pre id=\"pre\">&lt;NAME&gt; &amp; co</pre>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const source = \"if (a && b < c) run('x > y');\";" ++
            "const script = document.getElementById('tpl');" ++
            "const style = document.getElementById('css');" ++
            "const pre = document.getElementById('pre');" ++
            "if (!script || !style || !pre) return false;" ++
            "return script.innerHTML === source && " ++
            "  script.textContent === source && " ++
            "  style.innerHTML === '.a > .b { content: \"&\"; }' && " ++
            "  script.outerHTML === '<script id=\"tpl\" type=\"text/x-not-javascript\">' + source + '</script>' && " ++
            "  pre.textContent === '<NAME> & co' && " ++
            "  pre.innerHTML === '&lt;NAME&gt; &amp; co';" ++
            "})()",
        );
    }
    recordCase(res, "raw-text-inner-html", ok);
}

// 8. window-constructors
fn runWindowConstructors(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<!doctype html><title>t</title><script>" ++
        "  function Base() {}" ++
        "  function Child() {}" ++
        "  Child.prototype = Object.create(Base.prototype);" ++
        "</script><script>" ++
        "  var r = {" ++
        "    fnProto: typeof self.Function.prototype," ++
        "    fnToString: typeof self.Function.prototype.toString," ++
        "    nativeCheck: /native code/.test(self.Function.prototype.toString.call(Object))," ++
        "    child: self.Child === Child && new self.Child() instanceof Base," ++
        "    timer: typeof self.setTimeout(function () {}, 0)," ++
        "  };" ++
        "  document.title = JSON.stringify(r);" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const r = JSON.parse(document.title);" ++
            "return r.fnProto === 'function' && " ++
            "  r.fnToString === 'function' && " ++
            "  r.nativeCheck === true && " ++
            "  r.child === true && " ++
            "  r.timer === 'number';" ++
            "})()",
        );
    }
    recordCase(res, "window-constructors", ok);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runIdlInterfaceShape(&client, res);
    runIncrementalShadowInsert(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runInlineOpacity(&client, res);
    runInlineStyleAttributeResync(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runInlineStyleFlush(&client, res);
    runInlineVisibilityHidden(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runRawTextInnerHtml(&client, res);
    runWindowConstructors(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 10 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
