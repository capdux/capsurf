// test/e2e/cp/test_direct_cdp_e2e_batch12.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 12 (4-thread concurrent, 32MB stack)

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

fn isRedPixel(r: u8, g: u8, b: u8): bool {
    return r > 150 && g < 80 && b < 80;
}

fn isNearPixel(r: u8, g: u8, b: u8, tr: u8, tg: u8, tb: u8): bool {
    const dr: i32 = @intCast(@abs(@as(i32, r) - @as(i32, tr)));
    const dg: i32 = @intCast(@abs(@as(i32, g) - @as(i32, tg)));
    const db: i32 = @intCast(@abs(@as(i32, b) - @as(i32, tb)));
    return dr < 12 && dg < 12 && db < 12;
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

fn bboxNear(png: DecodedPng, y0: u32, y1: u32, tr: u8, tg: u8, tb: u8): (BBox)? {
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
            if (isNearPixel(png.rgba[idx], png.rgba[idx + 1], png.rgba[idx + 2], tr, tg, tb)) {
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

// 1. legacy-event-init
fn runLegacyEventInit(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<script>" ++
        "  (function () {" ++
        "    var message = new MessageEvent(\"x\");" ++
        "    message.initMessageEvent(\"m\", true, false, 7, \"https://a.test\", \"id1\", null, []);" ++
        "    var storage = new StorageEvent(\"x\");" ++
        "    storage.initStorageEvent(\"s\", false, true, \"k\", null, \"new\", \"https://b.test\");" ++
        "    var composition = new CompositionEvent(\"x\");" ++
        "    composition.initCompositionEvent(\"c\", false, false, window, \"data\");" ++
        "    var text = new TextEvent(\"x\");" ++
        "    text.initTextEvent(\"t\");" ++
        "    var keyboard = new KeyboardEvent(\"x\", { repeat: true });" ++
        "    keyboard.initKeyboardEvent(\"k\", true, true, null, \"a\", 1, true, false, true, false);" ++
        "    var reinit = new Event(\"x\");" ++
        "    reinit.initEvent(null);" ++
        "    globalThis.__initReport = JSON.stringify({" ++
        "      types: [new Event(null).type, new Event(undefined).type, new Event(0).type, reinit.type]," ++
        "      message: [message.type, message.bubbles, message.data, message.origin, message.lastEventId, message.source, message.ports.length]," ++
        "      storage: [storage.type, storage.cancelable, storage.key, storage.oldValue, storage.newValue, storage.url, storage.storageArea]," ++
        "      composition: [composition.type, composition.view === window, composition.data]," ++
        "      text: [text.type, text.data]," ++
        "      keyboard: [keyboard.type, keyboard.key, keyboard.location, keyboard.ctrlKey, keyboard.altKey, keyboard.shiftKey, keyboard.metaKey, keyboard.repeat]," ++
        "    });" ++
        "  })();" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "if (!globalThis.__initReport) return false;" ++
            "const expected = JSON.stringify({" ++
            "  types: ['null', 'undefined', '0', 'null']," ++
            "  message: ['m', true, 7, 'https://a.test', 'id1', null, 0]," ++
            "  storage: ['s', true, 'k', null, 'new', 'https://b.test', null]," ++
            "  composition: ['c', true, 'data']," ++
            "  text: ['t', 'undefined']," ++
            "  keyboard: ['k', 'a', 1, true, false, true, false, true]" ++
            "});" ++
            "return globalThis.__initReport === expected;" ++
            "})()",
        );
    }
    recordCase(res, "legacy-event-init", ok);
}

// 2. light-dark-color-scheme
fn runLightDarkColorScheme(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<!doctype html><html><head></head><body></body></html>");
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const LIGHT = 'rgb(1, 2, 3)';" ++
            "const DARK = 'rgb(9, 8, 7)';" ++
            "const read = () => {" ++
            "  const bg = (id) => getComputedStyle(document.getElementById(id)).backgroundColor;" ++
            "  return { dark: bg('cs-dark'), light: bg('cs-light'), normal: bg('cs-normal'), inherited: bg('cs-inherited'), themed: bg('cs-themed') };" ++
            "};" ++
            "const style = document.createElement('style');" ++
            "style.textContent = '" ++
            "  .ld { background-color: light-dark(rgb(1,2,3), rgb(9,8,7)); }" ++
            "  #cs-dark { color-scheme: dark; }" ++
            "  #cs-light { color-scheme: light; }" ++
            "  #cs-normal { color-scheme: normal; }" ++
            "  #cs-host { color-scheme: dark; }" ++
            "  [data-theme=\"dark\"] #cs-themed { color-scheme: dark; }" ++
            "';" ++
            "document.head.appendChild(style);" ++
            "const host = document.createElement('div');" ++
            "host.id = 'cs-host';" ++
            "document.body.appendChild(host);" ++
            "const pairs = [['cs-dark', document.body], ['cs-light', document.body], ['cs-normal', document.body], ['cs-inherited', host], ['cs-themed', document.body]];" ++
            "for (const [id, parent] of pairs) {" ++
            "  const d = document.createElement('div');" ++
            "  d.id = id;" ++
            "  d.className = 'ld';" ++
            "  parent.appendChild(d);" ++
            "}" ++
            "const before = read();" ++
            "if (before.dark !== DARK || before.light !== LIGHT || before.normal !== LIGHT || before.inherited !== DARK || before.themed !== LIGHT) return false;" ++
            "document.documentElement.setAttribute('data-theme', 'dark');" ++
            "if (read().themed !== DARK) return false;" ++
            "document.documentElement.removeAttribute('data-theme');" ++
            "return read().themed === LIGHT;" ++
            "})()",
        );
    }
    recordCase(res, "light-dark-color-scheme", ok);
}

// 3. load-event-propagation
fn runLoadEventPropagation(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<script>" ++
        "  window.__loadCaptures = { document: 0, window: 0 };" ++
        "  document.addEventListener('load', () => __loadCaptures.document++, true);" ++
        "  window.addEventListener('load', () => __loadCaptures.window++, true);" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const captures = window.__loadCaptures;" ++
            "if (!captures) return false;" ++
            "const beforeDoc = captures.document;" ++
            "const beforeWin = captures.window;" ++
            "const image = document.createElement('img');" ++
            "document.documentElement.appendChild(image);" ++
            "image.dispatchEvent(new Event('load'));" ++
            "return (captures.document - beforeDoc) === 1 && (captures.window - beforeWin) === 0;" ++
            "})()",
        );
    }
    recordCase(res, "load-event-propagation", ok);
}

// 4. offset-geometry
fn runOffsetGeometry(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<style>" ++
            "  #rel { position: relative; margin-top: 12px; border: 4px solid #999; padding: 6px; width: 300px; height: 200px }" ++
            "  #inner { margin-top: 10px; margin-left: 20px; width: 100px; height: 40px; background: #ccf }" ++
            "  #abs { position: absolute; top: 25px; left: 35px; width: 50px; height: 20px; background: #fcc }" ++
            "  #scroller { overflow: scroll; height: 100px; position: relative; margin-top: 8px }" ++
            "  #spacer { height: 200px }" ++
            "  #after { height: 30px; background: #cfc }" ++
            "  #fixed { position: fixed; top: 5px; left: 7px; width: 40px; height: 16px }" ++
            "  table { border-collapse: collapse; margin-top: 8px }" ++
            "  td { padding: 3px; border: 1px solid #000 }" ++
            "</style>" ++
            "<div id=\"first\" style=\"height: 50px\">first</div>" ++
            "<div id=\"rel\">" ++
            "  <div id=\"inner\">inner</div>" ++
            "  <div id=\"abs\">abs</div>" ++
            "</div>" ++
            "<div id=\"scroller\">" ++
            "  <div id=\"spacer\"></div>" ++
            "  <div id=\"after\">after</div>" ++
            "</div>" ++
            "<div id=\"fixed\">fixed</div>" ++
            "<div id=\"contents\" style=\"display: contents\"><span>flattened</span></div>" ++
            "<table><tr><td id=\"cell\"><span id=\"incell\">x</span></td></tr></table>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const $ = (id) => document.getElementById(id);" ++
            "const parentId = (el) => el.offsetParent ? (el.offsetParent.id || el.offsetParent.tagName) : null;" ++
            "const r1 = {" ++
            "  first: [parentId($('first')), $('first').offsetTop, $('first').offsetLeft]," ++
            "  rel: [parentId($('rel')), $('rel').offsetTop, $('rel').offsetLeft]," ++
            "  inner: [parentId($('inner')), $('inner').offsetTop, $('inner').offsetLeft]," ++
            "  abs: [parentId($('abs')), $('abs').offsetTop, $('abs').offsetLeft]," ++
            "  after: [parentId($('after')), $('after').offsetTop, $('after').offsetLeft]," ++
            "  fixed: [parentId($('fixed')), $('fixed').offsetTop, $('fixed').offsetLeft]," ++
            "  contents: [parentId($('contents')), $('contents').offsetTop, $('contents').offsetLeft]," ++
            "  cell: parentId($('cell'))," ++
            "  incell: parentId($('incell'))," ++
            "  body: [document.body.offsetParent, document.body.offsetTop]," ++
            "  html: [document.documentElement.offsetParent]" ++
            "};" ++
            "const e1 = {" ++
            "  first: ['BODY', 8, 8]," ++
            "  rel: ['BODY', 70, 8]," ++
            "  inner: ['rel', 16, 26]," ++
            "  abs: ['rel', 25, 35]," ++
            "  after: ['scroller', 200, 0]," ++
            "  fixed: [null, 5, 7]," ++
            "  contents: [null, 0, 0]," ++
            "  cell: 'TABLE'," ++
            "  incell: 'cell'," ++
            "  body: [null, 0]," ++
            "  html: [null]" ++
            "};" ++
            "if (JSON.stringify(r1) !== JSON.stringify(e1)) return false;" ++
            "const mk = (html) => {" ++
            "  const host = document.createElement('div');" ++
            "  host.innerHTML = html;" ++
            "  document.body.appendChild(host);" ++
            "  return host;" ++
            "};" ++
            "const s = mk('<div id=\"st\" style=\"width:40px;height:20px;top:50px;left:50px\"></div>');" ++
            "const stBefore = s.firstElementChild.getBoundingClientRect();" ++
            "const r = mk('<div style=\"width:100px;height:100px\"><div id=\"rp\" style=\"position:relative;top:-50%;width:40px;height:20px\"></div></div>');" ++
            "const rpRect = r.firstElementChild.firstElementChild.getBoundingClientRect();" ++
            "const rTop = r.firstElementChild.getBoundingClientRect().top;" ++
            "const a = mk('<div style=\"width:100px\"><div id=\"ra\" style=\"position:relative;top:-50%;width:40px;height:20px\"></div></div>');" ++
            "const raRect = a.firstElementChild.firstElementChild.getBoundingClientRect();" ++
            "const aTop = a.firstElementChild.getBoundingClientRect().top;" ++
            "const staticUnmoved = stBefore.left === s.getBoundingClientRect().left && stBefore.top === s.getBoundingClientRect().top;" ++
            "const relPctShift = Math.round(rpRect.top - rTop);" ++
            "const relAutoShift = Math.round(raRect.top - aTop);" ++
            "s.remove(); r.remove(); a.remove();" ++
            "if (!staticUnmoved || relPctShift !== -50 || relAutoShift !== 0) return false;" ++
            "const scroller = document.getElementById('scroller');" ++
            "const after = document.getElementById('after');" ++
            "const beforeRect = after.getBoundingClientRect().top;" ++
            "scroller.scrollTop = 150;" ++
            "return after.offsetTop === 200 && after.getBoundingClientRect().top !== beforeRect;" ++
            "})()",
        );
    }
    recordCase(res, "offset-geometry", ok);
}

// 5. overflow-clip-one-axis
fn checkOverflowClipBbox(client: *DirectCdpClient, overflow_css: []const u8, exp_w: u32, exp_h: u32): bool {
    let html_buf: [512]u8 = undefined;
    const html = std.fmt.bufPrint(
        &html_buf,
        "<!doctype html><meta charset=\"utf-8\"><style>" ++
        "body {{ margin: 0; background: #fff }}" ++
        ".clip {{ width: 100px; height: 50px; {s} }}" ++
        ".child {{ width: 300px; height: 150px; background: #e00 }}" ++
        "</style><div class=\"clip\"><div class=\"child\"></div></div>",
        .{overflow_css},
    ) catch return false;
    if (!client.setContent(html)) return false;
    if (shot := captureScreenshotPng(client, client.alloc)) {
        defer client.alloc.free(shot);
        if (png := decodePng(client.alloc, shot)) {
            defer client.alloc.free(png.rgba);
            if (b := bboxRed(png, 0, 200)) {
                return b.x == 0 && b.y == 0 && b.w == exp_w && b.h == exp_h;
            }
        }
    }
    return false;
}

fn runOverflowClipOneAxis(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(400, 200);
    if (ok) ok = checkOverflowClipBbox(client, "overflow-x: clip", 100, 150);
    if (ok) ok = checkOverflowClipBbox(client, "overflow-y: clip", 300, 50);
    if (ok) ok = checkOverflowClipBbox(client, "overflow: clip", 100, 50);
    if (ok) ok = checkOverflowClipBbox(client, "overflow-x: hidden", 100, 50);
    if (ok) ok = checkOverflowClipBbox(client, "", 300, 150);
    recordCase(res, "overflow-clip-one-axis", ok);
}

// 6. placeholder-pseudo-style
fn runPlaceholderPseudoStyle(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(400, 240);
    if (ok) {
        ok = client.setContent(
            "<!doctype html><meta charset=\"utf-8\"><style>" ++
            "  body { margin: 0; background: #fff }" ++
            "  input { display: block; margin: 0 0 20px; width: 300px; height: 40px; border: 0; padding: 0;" ++
            "          font: 24px sans-serif; color: rgb(0, 0, 200); background: #fff }" ++
            "  .author { --ph: rgb(220, 0, 0) }" ++
            "  .author::placeholder { color: var(--ph) }" ++
            "  .webkit::-webkit-input-placeholder { color: rgb(0, 150, 0) }" ++
            "</style>" ++
            "<input placeholder=\"WWWWWW\">" ++
            "<input class=\"author\" placeholder=\"WWWWWW\">" ++
            "<input value=\"WWWWWW\">" ++
            "<input class=\"webkit\" placeholder=\"WWWWWW\">",
        );
    }
    if (ok) {
        if (shot1 := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(shot1);
            if (png1 := decodePng(client.alloc, shot1)) {
                defer client.alloc.free(png1.rgba);
                ok = bboxNear(png1, 0, 40, 117, 117, 117) != null &&
                    bboxNear(png1, 0, 40, 0, 0, 200) == null &&
                    bboxNear(png1, 60, 100, 220, 0, 0) != null &&
                    bboxNear(png1, 120, 160, 0, 0, 200) != null &&
                    bboxNear(png1, 180, 220, 0, 150, 0) != null;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    if (ok) ok = client.setViewport(400, 180);
    if (ok) {
        ok = client.setContent(
            "<!doctype html><meta charset=\"utf-8\"><style>" ++
            "  body { margin: 0; background: #fff }" ++
            "  input { display: block; margin: 0 0 20px; width: 300px; height: 40px; border: 0; padding: 0;" ++
            "          font: 24px sans-serif; background: #fff }" ++
            "  .flagged::placeholder { color: rgb(220, 0, 0) }" ++
            "  [data-g]::placeholder { color: rgb(0, attr(data-g number, 0), 0) }" ++
            "</style>" ++
            "<input id=\"cls\" placeholder=\"WWWWWW\">" ++
            "<input id=\"attr\" data-g=\"80\" placeholder=\"WWWWWW\">" ++
            "<input id=\"sib\" placeholder=\"WWWWWW\">",
        );
    }
    if (ok) {
        if (shot_before := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(shot_before);
            if (png_before := decodePng(client.alloc, shot_before)) {
                defer client.alloc.free(png_before.rgba);
                ok = bboxNear(png_before, 0, 40, 117, 117, 117) != null &&
                    bboxNear(png_before, 60, 100, 0, 80, 0) != null;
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
            "document.getElementById('cls')?.classList.add('flagged');" ++
            "document.getElementById('attr')?.setAttribute('data-g', '200');" ++
            "return true;" ++
            "})()",
        );
    }
    if (ok) {
        if (shot_after := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(shot_after);
            if (png_after := decodePng(client.alloc, shot_after)) {
                defer client.alloc.free(png_after.rgba);
                ok = bboxNear(png_after, 0, 40, 220, 0, 0) != null &&
                    bboxNear(png_after, 0, 40, 117, 117, 117) == null &&
                    bboxNear(png_after, 60, 100, 0, 200, 0) != null &&
                    bboxNear(png_after, 60, 100, 0, 80, 0) == null &&
                    bboxNear(png_after, 120, 160, 117, 117, 117) != null;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    recordCase(res, "placeholder-pseudo-style", ok);
}

// 7. positioned-root-hoist
struct HoistCase {
    name: []const u8,
    css: []const u8,
}

const HOIST_CASES: [9]HoistCase = [
    HoistCase{ name: "body-fixed", css: "body{position:fixed;top:0;left:0}" },
    HoistCase{ name: "body-abs", css: "body{position:absolute;top:0;left:0}" },
    HoistCase{ name: "html-abs", css: "html{position:absolute;top:0;left:0}" },
    HoistCase{ name: "html-fixed", css: "html{position:fixed;top:0;left:0}" },
    HoistCase{ name: "html-abs-body-abs", css: "html{position:absolute;top:0;left:0}body{position:absolute;top:0;left:0}" },
    HoistCase{ name: "html-fixed-body-fixed", css: "html{position:fixed;top:0;left:0}body{position:fixed;top:0;left:0}" },
    HoistCase{ name: "html-abs-body-fixed", css: "html{position:absolute;top:0;left:0}body{position:fixed;top:0;left:0}" },
    HoistCase{ name: "html-sticky-body-fixed", css: "html{position:sticky;top:0}body{position:fixed;top:0;left:0}" },
    HoistCase{ name: "html-rel-body-fixed", css: "html{position:relative}body{position:fixed;top:0;left:0}" },
];

fn encodeUriComponent(buf: []u8, pos: *usize, s: []const u8): bool {
    const hex = "0123456789ABCDEF";
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        const unreserved = (c >= 'A' && c <= 'Z') ||
            (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '!' ||
            c == '~' || c == '*' || c == '\'' || c == '(' || c == ')';
        if (unreserved) {
            if (pos.* + 1 > buf.len) return false;
            buf[pos.*] = c;
            pos.* += 1;
        } else {
            if (pos.* + 3 > buf.len) return false;
            buf[pos.*] = '%';
            buf[pos.* + 1] = hex[@as(usize, (c >> 4) & 0x0f)];
            buf[pos.* + 2] = hex[@as(usize, c & 0x0f)];
            pos.* += 3;
        }
    }
    return true;
}

fn runPositionedRootHoist(client: *DirectCdpClient, res: *SuiteResult) {
    const magic: [8]u8 = [0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a];
    let ok = true;
    for (hc of HOIST_CASES) {
        if (!ok) break;
        let html_buf: [512]u8 = undefined;
        const html = std.fmt.bufPrint(
            &html_buf,
            "<!doctype html><html><style>{s}</style><body><div>hoist {s}</div></body></html>",
            .{ hc.css, hc.name },
        ) catch {
            ok = false;
            break;
        };
        let url_buf: [2048]u8 = undefined;
        const prefix = "data:text/html,";
        std.mem.copyForwards(u8, url_buf[0..prefix.len], prefix);
        let url_pos: usize = prefix.len;
        if (!encodeUriComponent(url_buf[0..], &url_pos, html)) {
            ok = false;
            break;
        }
        if (!client.navigate(url_buf[0..url_pos])) {
            ok = false;
            break;
        }
        if (shot := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(shot);
            if (shot.len <= 500 || !std.mem.eql(u8, shot[0..8], magic[0..])) {
                ok = false;
                break;
            }
        } else {
            ok = false;
            break;
        }
        let expr_buf: [256]u8 = undefined;
        const expr = std.fmt.bufPrint(
            &expr_buf,
            "(document.querySelector('div')?.textContent ?? '') === 'hoist {s}'",
            .{hc.name},
        ) catch {
            ok = false;
            break;
        };
        if (!client.evalTrue(expr)) {
            ok = false;
            break;
        }
    }
    recordCase(res, "positioned-root-hoist", ok);
}

// 8. prefixed-attribute-writes
fn runPrefixedAttributeWrites(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<svg xmlns:xlink=\"http://www.w3.org/1999/xlink\"><use id=\"u\" xlink:href=\"#a\"></use><use id=\"v\" xlink:href=\"#v\"></use></svg>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const XLINK = 'http://www.w3.org/1999/xlink';" ++
            "const byId = (id) => { const el = document.getElementById(id); if (!el) throw new Error('missing #' + id); return el; };" ++
            "const xlinkCount = (el) => el.getAttributeNames().filter((name) => name === 'xlink:href').length;" ++
            "const u = byId('u');" ++
            "const v = byId('v');" ++
            "const out = [];" ++
            "u.setAttribute('xlink:href', '#b');" ++
            "out.push(u.getAttribute('xlink:href'), u.getAttributeNS(XLINK, 'href'));" ++
            "u.setAttributeNS(XLINK, 'xlink:href', '#c');" ++
            "out.push(u.getAttributeNS(XLINK, 'href'), u.getAttribute('xlink:href'), xlinkCount(u));" ++
            "u.removeAttribute('xlink:href');" ++
            "out.push(u.hasAttribute('xlink:href'), xlinkCount(u));" ++
            "v.removeAttributeNS(XLINK, 'href');" ++
            "out.push(v.hasAttribute('xlink:href'), xlinkCount(v));" ++
            "return JSON.stringify(out) === JSON.stringify(['#b', '#b', '#c', '#c', 1, false, 0, false, 0]);" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.setContent(
            "<svg xmlns:xlink=\"http://www.w3.org/1999/xlink\"><use id=\"u\" xlink:href=\"#a\"></use></svg>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const XLINK = 'http://www.w3.org/1999/xlink';" ++
            "const u = document.getElementById('u');" ++
            "if (!u) return false;" ++
            "u.setAttributeNS('urn:other', 'xlink:href', '#z');" ++
            "const out = [" ++
            "  u.getAttributeNS(XLINK, 'href')," ++
            "  u.getAttributeNS('urn:other', 'href')," ++
            "  u.getAttributeNames().filter((name) => name === 'xlink:href').length" ++
            "];" ++
            "return JSON.stringify(out) === JSON.stringify(['#a', '#z', 2]);" ++
            "})()",
        );
    }
    recordCase(res, "prefixed-attribute-writes", ok);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runLegacyEventInit(&client, res);
    runLightDarkColorScheme(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runLoadEventPropagation(&client, res);
    runOffsetGeometry(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runOverflowClipOneAxis(&client, res);
    runPlaceholderPseudoStyle(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runPositionedRootHoist(&client, res);
    runPrefixedAttributeWrites(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 12 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
