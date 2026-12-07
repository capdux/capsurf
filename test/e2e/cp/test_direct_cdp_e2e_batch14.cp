// test/e2e/cp/test_direct_cdp_e2e_batch14.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 14 (4-thread concurrent, 32MB stack)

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

struct BandScan {
    r: u8,
    g: u8,
    b: u8,
    ink: i32,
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

fn findJsonKeyColon(json: []const u8, key: []const u8): (usize)? {
    let pat_buf: [128]u8 = undefined;
    const pat = std.fmt.bufPrint(&pat_buf, "\"{s}\":", .{key}) catch return null;
    if (pos := std.mem.indexOf(u8, json, pat)) {
        return pos + pat.len;
    }
    const esc_pat = std.fmt.bufPrint(&pat_buf, "\\\"{s}\\\":", .{key}) catch return null;
    if (pos := std.mem.indexOf(u8, json, esc_pat)) {
        return pos + esc_pat.len;
    }
    return null;
}

fn extractJsonInt(json: []const u8, key: []const u8): (i64)? {
    let i = findJsonKeyColon(json, key) orelse return null;
    while (i < json.len && (json[i] == ' ' || json[i] == '\t')) : (i += 1) {}
    if (i >= json.len) return null;
    const start = i;
    if (json[i] == '-') i += 1;
    while (i < json.len && json[i] >= '0' && json[i] <= '9') : (i += 1) {}
    if (i == start) return null;
    return std.fmt.parseInt(i64, json[start..i], 10) catch null;
}

fn extractJsonNumber(json: []const u8, key: []const u8): (f64)? {
    let i = findJsonKeyColon(json, key) orelse return null;
    while (i < json.len && (json[i] == ' ' || json[i] == '\t')) : (i += 1) {}
    if (i >= json.len) return null;
    const start = i;
    while (i < json.len) : (i += 1) {
        const c = json[i];
        if ((c >= '0' && c <= '9') || c == '-' || c == '+' || c == '.' || c == 'e' || c == 'E') {
            continue;
        }
        break;
    }
    if (i == start) return null;
    return std.fmt.parseFloat(f64, json[start..i]) catch null;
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

fn sampleRgbEq(png: DecodedPng, x: u32, y: u32, r: u8, g: u8, b: u8): bool {
    if (x >= png.width || y >= png.height) return false;
    const idx = (@as(usize, y) * @as(usize, png.width) + @as(usize, x)) * 4;
    return png.rgba[idx] == r && png.rgba[idx + 1] == g && png.rgba[idx + 2] == b;
}

fn isUnencodedUriByte(c: u8): bool {
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) return true;
    return c == '-' || c == '_' || c == '.' || c == '!' || c == '~' || c == '*' || c == '\'' || c == '(' || c == ')';
}

fn navigateDataHtml(client: *DirectCdpClient, alloc: std.mem.Allocator, html: []const u8): bool {
    const prefix = "data:text/html,";
    const cap = prefix.len + html.len * 3 + 4;
    let buf = alloc.alloc(u8, cap) catch return false;
    defer alloc.free(buf);
    @memcpy(buf[0..prefix.len], prefix);
    let pos: usize = prefix.len;
    const hex = "0123456789ABCDEF";
    let i: usize = 0;
    while (i < html.len) : (i += 1) {
        const c = html[i];
        if (isUnencodedUriByte(c)) {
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

fn bboxLight(png: DecodedPng, y0: u32, y1: u32): (BBox)? {
    let min_x: u32 = png.width;
    let min_y: u32 = png.height;
    let max_x: i64 = -1;
    let max_y: i64 = -1;
    const y_end = @min(y1, png.height);
    let y: u32 = y0;
    while (y < y_end) : (y += 1) {
        let x: u32 = 0;
        while (x < png.width) : (x += 1) {
            const idx = (@as(usize, y) * @as(usize, png.width) + @as(usize, x)) * 4;
            const r = png.rgba[idx];
            const g = png.rgba[idx + 1];
            const b = png.rgba[idx + 2];
            if (r > 180 && g > 180 && b > 180) {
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

fn scanBand(png: DecodedPng, y0: u32, y1: u32): BandScan {
    let best_r: u8 = 255;
    let best_g: u8 = 255;
    let best_b: u8 = 255;
    let best_score: i32 = -1;
    const y_end = @min(y1, png.height);
    const x_end: u32 = if (png.width > 2) @min(png.width - 2, 220) else 0;
    let y: u32 = y0;
    while (y < y_end) : (y += 1) {
        let x: u32 = 2;
        while (x < x_end) : (x += 1) {
            const idx = (@as(usize, y) * @as(usize, png.width) + @as(usize, x)) * 4;
            const r = png.rgba[idx];
            const g = png.rgba[idx + 1];
            const b = png.rgba[idx + 2];
            const score: i32 = 765 - (@as(i32, r) + @as(i32, g) + @as(i32, b));
            if (score > best_score) {
                best_score = score;
                best_r = r;
                best_g = g;
                best_b = b;
            }
        }
    }
    return BandScan{ r: best_r, g: best_g, b: best_b, ink: best_score };
}

fn countRedInBand(png: DecodedPng, y0: u32, y1: u32): u32 {
    let reddish: u32 = 0;
    const y_end = @min(y1, png.height);
    const x_end: u32 = if (png.width > 2) @min(png.width - 2, 220) else 0;
    let y: u32 = y0;
    while (y < y_end) : (y += 1) {
        let x: u32 = 2;
        while (x < x_end) : (x += 1) {
            const idx = (@as(usize, y) * @as(usize, png.width) + @as(usize, x)) * 4;
            if (png.rgba[idx] > 150 && png.rgba[idx + 2] < 110) {
                reddish += 1;
            }
        }
    }
    return reddish;
}

fn dispatchTabKey(client: *DirectCdpClient, modifiers: i32): bool {
    let buf: [160]u8 = undefined;
    const down_params = std.fmt.bufPrint(
        &buf,
        "{{\"type\":\"keyDown\",\"key\":\"Tab\",\"code\":\"Tab\",\"modifiers\":{d}}}",
        .{modifiers},
    ) catch return false;
    const r1 = client.send("Input.dispatchKeyEvent", down_params) catch return false;
    client.alloc.free(r1);

    const up_params = std.fmt.bufPrint(
        &buf,
        "{{\"type\":\"keyUp\",\"key\":\"Tab\",\"code\":\"Tab\",\"modifiers\":{d}}}",
        .{modifiers},
    ) catch return false;
    const r2 = client.send("Input.dispatchKeyEvent", up_params) catch return false;
    client.alloc.free(r2);
    return true;
}

fn dispatchMouse(client: *DirectCdpClient, etype: []const u8, x: f64, y: f64, button: []const u8, buttons: i32, click_count: i32): bool {
    let buf: [256]u8 = undefined;
    const params = if (button.len > 0)
        std.fmt.bufPrint(
            &buf,
            "{{\"type\":\"{s}\",\"x\":{d:.2},\"y\":{d:.2},\"button\":\"{s}\",\"buttons\":{d},\"clickCount\":{d}}}",
            .{ etype, x, y, button, buttons, click_count },
        ) catch return false
    else
        std.fmt.bufPrint(
            &buf,
            "{{\"type\":\"{s}\",\"x\":{d:.2},\"y\":{d:.2}}}",
            .{ etype, x, y },
        ) catch return false;
    const res = client.send("Input.dispatchMouseEvent", params) catch return false;
    defer client.alloc.free(res);
    return std.mem.indexOf(u8, res, "\"error\"") == null;
}

fn clickSelector(client: *DirectCdpClient, selector_expr: []const u8): bool {
    const res = client.eval(selector_expr) catch return false;
    defer client.alloc.free(res);
    if (std.mem.indexOf(u8, res, "\"exceptionDetails\"") != null) return false;
    const json_str = extractJsonString(res, "value") orelse return false;
    const x = extractJsonNumber(json_str, "x") orelse return false;
    const y = extractJsonNumber(json_str, "y") orelse return false;
    if (!dispatchMouse(client, "mouseMoved", x, y, "", 0, 0)) return false;
    if (!dispatchMouse(client, "mousePressed", x, y, "left", 1, 1)) return false;
    if (!dispatchMouse(client, "mouseReleased", x, y, "left", 0, 1)) return false;
    return true;
}

// 1. svg-text-escape
fn runSvgTextEscape(client: *DirectCdpClient, res: *SuiteResult) {
    const alloc = std.heap.page_allocator;
    let ok = client.setViewport(200, 160);
    if (ok) {
        ok = client.setContent(
            "<style>body { margin: 0; background: #fff } svg { display: block }</style>" ++
            "<svg width=\"200\" height=\"40\"><rect width=\"40\" height=\"40\" fill=\"#f00\"/><text x=\"50\" y=\"25\">AT&amp;T</text></svg>" ++
            "<svg width=\"200\" height=\"40\"><rect width=\"40\" height=\"40\" fill=\"#f00\"/><text x=\"50\" y=\"25\">a &lt; b</text></svg>" ++
            "<svg width=\"200\" height=\"40\"><rect width=\"40\" height=\"40\" fill=\"#f00\"/><title>x &amp; y</title></svg>" ++
            "<svg width=\"200\" height=\"40\"><style>g > rect { fill: #00f }</style><g><rect width=\"40\" height=\"40\" fill=\"#f00\"/></g></svg>",
        );
    }
    if (ok) {
        if (png_bytes := captureScreenshotPng(client, alloc)) {
            defer alloc.free(png_bytes);
            if (png := decodePng(alloc, png_bytes)) {
                defer alloc.free(png.rgba);
                ok = sampleRgbEq(png, 20, 20, 255, 0, 0) &&
                    sampleRgbEq(png, 20, 60, 255, 0, 0) &&
                    sampleRgbEq(png, 20, 100, 255, 0, 0) &&
                    sampleRgbEq(png, 20, 140, 0, 0, 255);
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    recordCase(res, "svg-text-escape", ok);
}

// 2. tab-focus
fn runTabFocus(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<style>a:focus { background-color: rgb(1, 2, 3) }</style>" ++
        "<a id=\"link\" href=\"#done\">follow me</a>" ++
        "<a id=\"empty-tabindex\" href=\"#empty\" tabindex=\"\">empty</a>" ++
        "<a id=\"invalid-tabindex\" href=\"#invalid\" tabindex=\"abc\">invalid</a>" ++
        "<a id=\"partial-tabindex\" href=\"#partial\" tabindex=\"3abc\">partial</a>" ++
        "<div id=\"not-focusable\" tabindex=\"abc\">skip me</div>" ++
        "<button id=\"disabled\" disabled>disabled</button>" ++
        "<a id=\"hidden\" href=\"#hidden\" style=\"display:none\">hidden</a>" ++
        "<div id=\"inert\" inert><a id=\"inert-link\" href=\"#inert\">inert</a></div>" ++
        "<input id=\"field\">" ++
        "<a id=\"negative\" href=\"#negative\" tabindex=\"-1\">negative</a>" ++
        "<div id=\"editable\" contenteditable=\"true\">edit</div>" ++
        "<div id=\"second\" tabindex=\"2\">second</div>" ++
        "<div id=\"first\" tabindex=\"1\">first</div>" ++
        "<a id=\"later\" href=\"#later\" style=\"margin-top: 600px; display:block\">later</a>" ++
        "<div id=\"done\">destination</div>",
    );
    if (ok) {
        ok = client.setViewport(400, 160);
    }
    const expected_ids: [10][]const u8 = [
        "first",
        "second",
        "link",
        "empty-tabindex",
        "invalid-tabindex",
        "partial-tabindex",
        "field",
        "editable",
        "later",
        "first",
    ];
    let idx: usize = 0;
    while (ok && idx < expected_ids.len) : (idx += 1) {
        if (!dispatchTabKey(client, 0)) {
            ok = false;
            break;
        }
        let expr_buf: [128]u8 = undefined;
        const expr = std.fmt.bufPrint(
            &expr_buf,
            "document.activeElement?.id === '{s}'",
            .{expected_ids[idx]},
        ) catch {
            ok = false;
            break;
        };
        if (!client.evalTrue(expr)) {
            ok = false;
            break;
        }
    }
    if (ok) {
        ok = dispatchTabKey(client, 8) &&
            client.evalTrue("document.activeElement?.id === 'later'") &&
            client.evalTrue("window.scrollY > 0");
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const field = document.querySelector('#field');" ++
            "if (!field) return false;" ++
            "field.addEventListener('keydown', (event) => { event.preventDefault(); });" ++
            "field.focus();" ++
            "return true;" ++
            "})()",
        );
    }
    if (ok) {
        ok = dispatchTabKey(client, 0) &&
            client.evalTrue("document.activeElement?.id === 'field'") &&
            dispatchTabKey(client, 8) &&
            client.evalTrue("document.activeElement?.id === 'field'");
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const link = document.querySelector('#link');" ++
            "if (!link) return false;" ++
            "link.focus();" ++
            "return getComputedStyle(link).backgroundColor === 'rgb(1, 2, 3)';" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const link = document.querySelector('#link');" ++
            "if (!link) return false;" ++
            "link.dataset.clicks = '0';" ++
            "link.addEventListener('click', () => {" ++
            "  link.dataset.clicks = String(Number(link.dataset.clicks) + 1);" ++
            "});" ++
            "return true;" ++
            "})()",
        );
    }
    if (ok) {
        const kr = client.send("Input.dispatchKeyEvent", "{\"type\":\"keyDown\",\"key\":\"Enter\"}") catch null;
        if (r := kr) {
            client.alloc.free(r);
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = client.evalTrue(
            "document.querySelector('#link')?.dataset.clicks === '1' && location.hash === '#done'",
        );
    }
    recordCase(res, "tab-focus", ok);
}

// 3. table-anonymous-boxes
fn runTableAnonymousBoxes(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(500, 400);
    if (ok) {
        ok = client.setContent(
            "<style>" ++
            "  body { margin: 0; font: 16px/1 monospace; }" ++
            "  .cell { display: table-cell; width: 60px; height: 20px; }" ++
            "  #wrap { width: 300px; }" ++
            "  #centered { display: table; margin: 0 auto; }" ++
            "  #inner { width: 120px; height: 40px; background: #cfc; }" ++
            "  #mixed { display: table; }" ++
            "  #mixed .r { display: table-row; }" ++
            "  #mixed .c { display: table-cell; width: 50px; height: 20px; }" ++
            "</style>" ++
            "<div id=\"wrap\">" ++
            "  <span id=\"a\" class=\"cell\">a</span>" ++
            "  <span id=\"b\" class=\"cell\">b</span>" ++
            "  <span id=\"c\" class=\"cell\">c</span>" ++
            "</div>" ++
            "<div id=\"centered\"><div id=\"inner\">centered</div></div>" ++
            "<div id=\"mixed\">" ++
            "  <div id=\"stray1\" class=\"c\">s1</div>" ++
            "  <div id=\"stray2\" class=\"c\">s2</div>" ++
            "  <div class=\"r\"><div id=\"r1c1\" class=\"c\">x</div><div id=\"r1c2\" class=\"c\">y</div></div>" ++
            "</div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const r = (id) => {" ++
            "  const b = document.getElementById(id).getBoundingClientRect();" ++
            "  return { x: Math.round(b.x), y: Math.round(b.y), w: Math.round(b.width), h: Math.round(b.height) };" ++
            "};" ++
            "const a = r('a'), b = r('b'), c = r('c');" ++
            "const inner = r('inner'), centered = r('centered');" ++
            "const s1 = r('stray1'), s2 = r('stray2'), r1c1 = r('r1c1');" ++
            "return a.y === b.y && b.y === c.y &&" ++
            "  a.x < b.x && b.x < c.x &&" ++
            "  inner.w === 120 && inner.h === 40 &&" ++
            "  centered.x === 190 &&" ++
            "  s1.y === s2.y && s1.x < s2.x &&" ++
            "  r1c1.y > s1.y;" ++
            "})()",
        );
    }
    recordCase(res, "table-anonymous-boxes", ok);
}

// 4. text-fill-color
fn runTextFillColor(client: *DirectCdpClient, res: *SuiteResult) {
    const alloc = std.heap.page_allocator;
    let ok = client.setViewport(300, 320);
    if (ok) {
        ok = client.setContent(
            "<style>" ++
            "  html, body { margin: 0; padding: 0; background: #ffffff; }" ++
            "  div { font: 40px/50px monospace; letter-spacing: 0; }" ++
            "  #plain { color: #ff0000; }" ++
            "  #filled { color: #ff0000; -webkit-text-fill-color: #00ff00; }" ++
            "  #hidden { color: #ff0000; -webkit-text-fill-color: transparent; }" ++
            "  #decorated {" ++
            "    color: #0000ff;" ++
            "    -webkit-text-fill-color: transparent;" ++
            "    text-decoration: underline;" ++
            "  }" ++
            "  #gradient {" ++
            "    color: #f6821f;" ++
            "    -webkit-text-fill-color: transparent;" ++
            "    background: linear-gradient(to right, #ff6633, #f6821f, #fcb42f);" ++
            "    background-clip: text;" ++
            "    -webkit-background-clip: text;" ++
            "  }" ++
            "  #multilayer {" ++
            "    color: #ff0000;" ++
            "    -webkit-text-fill-color: transparent;" ++
            "    background-image: none, linear-gradient(#0000ff, #0000ff);" ++
            "    background-clip: text, border-box;" ++
            "    -webkit-background-clip: text, border-box;" ++
            "  }" ++
            "</style>" ++
            "<div id=\"plain\">MMMM</div>" ++
            "<div id=\"filled\">MMMM</div>" ++
            "<div id=\"hidden\">MMMM</div>" ++
            "<div id=\"decorated\">MMMM</div>" ++
            "<div id=\"gradient\">MMMM</div>" ++
            "<div id=\"multilayer\">MMMM</div>",
        );
    }
    if (ok) {
        if (png_bytes := captureScreenshotPng(client, alloc)) {
            defer alloc.free(png_bytes);
            if (png := decodePng(alloc, png_bytes)) {
                defer alloc.free(png.rgba);
                const plain = scanBand(png, 0, 50);
                const filled = scanBand(png, 50, 100);
                const hidden = scanBand(png, 100, 150);
                const decorated = scanBand(png, 150, 200);
                const gradient = scanBand(png, 200, 250);
                const multilayer = scanBand(png, 250, 300);

                ok = plain.r > 150 && plain.g < 110 &&
                    filled.g > 150 && filled.r < 110 &&
                    hidden.ink < 60 &&
                    decorated.ink > 60 && decorated.b > 120 &&
                    gradient.ink > 60 &&
                    multilayer.b > 150 &&
                    countRedInBand(png, 250, 300) == 0 &&
                    countRedInBand(png, 0, 50) > 0;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    recordCase(res, "text-fill-color", ok);
}

fn evalBandTopBottom(client: *DirectCdpClient, id: []const u8): ([2]u32)? {
    let expr_buf: [256]u8 = undefined;
    const expr = std.fmt.bufPrint(
        &expr_buf,
        "(function(){{ const r = document.getElementById('{s}').getBoundingClientRect(); return JSON.stringify({{ t: Math.floor(r.top), b: Math.ceil(r.bottom) }}); }})()",
        .{id},
    ) catch return null;
    const res = client.eval(expr) catch return null;
    defer client.alloc.free(res);
    if (std.mem.indexOf(u8, res, "\"exceptionDetails\"") != null) return null;
    const json_str = extractJsonString(res, "value") orelse return null;
    const t = extractJsonInt(json_str, "t") orelse return null;
    const b = extractJsonInt(json_str, "b") orelse return null;
    if (t < 0 || b < 0) return null;
    let out: [2]u32 = [@as(u32, @intCast(t)), @as(u32, @intCast(b))];
    return out;
}

// 5. theme-flip-repaint
fn runThemeFlipRepaint(client: *DirectCdpClient, res: *SuiteResult) {
    const alloc = std.heap.page_allocator;
    const page_html =
        "<!doctype html><html><head><style>" ++
        "  :root { --ink: #101010 }" ++
        "  html.dark { --ink: #f0f0f0 }" ++
        "  body { margin: 0; background: #000; font: 28px sans-serif }" ++
        "  .themed { color: var(--ink) }" ++
        "  .row { display: flex }" ++
        "</style></head><body>" ++
        "  <div class=\"themed row\" id=\"flex\">FLEXTEXT</div>" ++
        "  <svg class=\"themed\" id=\"icon\" width=\"40\" height=\"40\" viewBox=\"0 0 40 40\">" ++
        "    <rect x=\"0\" y=\"0\" width=\"40\" height=\"40\" fill=\"currentColor\" />" ++
        "    <svg x=\"5\" y=\"5\" width=\"30\" height=\"30\" viewBox=\"0 0 30 30\">" ++
        "      <rect x=\"0\" y=\"0\" width=\"30\" height=\"30\" fill=\"currentColor\" />" ++
        "    </svg>" ++
        "  </svg>" ++
        "</body></html>";

    let ok = client.setViewport(320, 120) && navigateDataHtml(client, alloc, page_html);
    let flex_band: [2]u32 = [0, 0];
    let icon_band: [2]u32 = [0, 0];
    if (ok) {
        if (fb := evalBandTopBottom(client, "flex")) {
            flex_band = fb;
        } else {
            ok = false;
        }
        if (ib := evalBandTopBottom(client, "icon")) {
            icon_band = ib;
        } else {
            ok = false;
        }
    }
    if (ok) {
        if (b_bytes := captureScreenshotPng(client, alloc)) {
            defer alloc.free(b_bytes);
            if (before := decodePng(alloc, b_bytes)) {
                defer alloc.free(before.rgba);
                ok = bboxLight(before, flex_band[0], flex_band[1]) == null &&
                    bboxLight(before, icon_band[0], icon_band[1]) == null;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = client.evalTrue("(function(){ document.getElementById('icon').setAttribute('opacity', '0.99'); return true; })()");
    }
    if (ok) {
        if (mid_bytes := captureScreenshotPng(client, alloc)) {
            alloc.free(mid_bytes);
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "document.documentElement.className = 'dark';" ++
            "return getComputedStyle(document.getElementById('flex')).color === 'rgb(240, 240, 240)' &&" ++
            "  getComputedStyle(document.getElementById('icon')).color === 'rgb(240, 240, 240)';" ++
            "})()",
        );
    }
    if (ok) {
        if (a_bytes := captureScreenshotPng(client, alloc)) {
            defer alloc.free(a_bytes);
            if (after := decodePng(alloc, a_bytes)) {
                defer alloc.free(after.rgba);
                let flex_ok = false;
                if (fi := bboxLight(after, flex_band[0], flex_band[1])) {
                    flex_ok = fi.w > 40;
                }
                let icon_ok = false;
                if (ii := bboxLight(after, icon_band[0], icon_band[1])) {
                    icon_ok = ii.w > 30;
                }
                ok = flex_ok && icon_ok;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    // Subtest 2: an SVG mutation after first paint rebuilds its snapshot
    const structural_page =
        "<!doctype html><html><body style=\"margin:0;background:#000\">" ++
        "  <svg id=\"icon\" width=\"80\" height=\"40\" viewBox=\"0 0 80 40\">" ++
        "    <rect id=\"shape\" x=\"0\" y=\"0\" width=\"10\" height=\"40\" fill=\"#f0f0f0\" />" ++
        "  </svg>" ++
        "</body></html>";

    if (ok) {
        ok = client.setViewport(120, 80) && navigateDataHtml(client, alloc, structural_page);
    }
    let band: [2]u32 = [0, 0];
    if (ok) {
        if (b := evalBandTopBottom(client, "icon")) {
            band = b;
        } else {
            ok = false;
        }
    }
    if (ok) {
        if (b_bytes := captureScreenshotPng(client, alloc)) {
            defer alloc.free(b_bytes);
            if (before := decodePng(alloc, b_bytes)) {
                defer alloc.free(before.rgba);
                if (bi := bboxLight(before, band[0], band[1])) {
                    ok = bi.w < 20;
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
        ok = client.evalTrue("(function(){ document.getElementById('shape').setAttribute('width', '40'); return true; })()");
    }
    if (ok) {
        if (a_bytes := captureScreenshotPng(client, alloc)) {
            defer alloc.free(a_bytes);
            if (after := decodePng(alloc, a_bytes)) {
                defer alloc.free(after.rgba);
                if (ai := bboxLight(after, band[0], band[1])) {
                    ok = ai.w > 30;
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
    recordCase(res, "theme-flip-repaint", ok);
}

// 6. transition-reused-node-slot
fn runTransitionReusedNodeSlot(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<style>span { transition: opacity 0.2s } p span { opacity: 0 }</style>" ++
        "<p>abc</p><p>xyz</p>" ++
        "<script>" ++
        "  for (const p of document.querySelectorAll('p'))" ++
        "    p.innerHTML = p.textContent.replace(/./g, '<span>$&</span>');" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){ for (const s of document.querySelectorAll('span')) s.style.opacity = '1'; return true; })()",
        );
    }
    if (ok) {
        let settled = false;
        let i: u32 = 0;
        while (i < 20) : (i += 1) {
            if (client.evalTrue(
                "(function(){" ++
                "const list = [...document.querySelectorAll('span')].map((s) => getComputedStyle(s).opacity);" ++
                "return list.length === 6 && list.every((o) => o === '1');" ++
                "})()",
            )) {
                settled = true;
                break;
            }
            * = usleep(100_000);
        }
        ok = settled;
    }
    recordCase(res, "transition-reused-node-slot", ok);
}

// 7. trusted-events
fn runTrustedEvents(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<button id=\"button\">click</button><form id=\"form\"></form>");
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "let symbolReads = 0;" ++
            "const init = new Proxy({}, {" ++
            "  get(target, key, receiver) {" ++
            "    if (typeof key === 'symbol') { symbolReads++; return true; }" ++
            "    return Reflect.get(target, key, receiver);" ++
            "  }" ++
            "});" ++
            "const event = new Event('forged', init);" ++
            "document.body.dispatchEvent(event);" ++
            "return event.isTrusted === false && symbolReads === 0;" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const button = document.querySelector('#button');" ++
            "window.trustedClick = null;" ++
            "window.interceptedClickTrust = [];" ++
            "button.addEventListener('click', (event) => {" ++
            "  window.trustedClick = event;" ++
            "  event._inFlight = false;" ++
            "  try {" ++
            "    document.body.dispatchEvent(event);" ++
            "  } catch (error) {" ++
            "    window.reentrantDispatchError = error.name;" ++
            "  }" ++
            "  window.trustedAfterReentrantAttempt = event.isTrusted;" ++
            "}, { once: true });" ++
            "button.dispatchEvent = (event) => {" ++
            "  window.interceptedClickTrust.push(event.isTrusted);" ++
            "  return true;" ++
            "};" ++
            "return true;" ++
            "})()",
        );
    }
    if (ok) {
        ok = clickSelector(
            client,
            "(function(){ const r = document.querySelector('#button').getBoundingClientRect(); return JSON.stringify({ x: r.left + r.width / 2, y: r.top + r.height / 2 }); })()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const button = document.querySelector('#button');" ++
            "delete button.dispatchEvent;" ++
            "const event = window.trustedClick;" ++
            "const initiallyTrusted = event.isTrusted;" ++
            "let trustedDuringRedispatch = null;" ++
            "document.body.addEventListener('click', (redispatched) => {" ++
            "  trustedDuringRedispatch = redispatched.isTrusted;" ++
            "}, { once: true });" ++
            "document.body.dispatchEvent(event);" ++
            "return initiallyTrusted === true &&" ++
            "  trustedDuringRedispatch === false &&" ++
            "  event.isTrusted === false &&" ++
            "  window.reentrantDispatchError === 'InvalidStateError' &&" ++
            "  window.trustedAfterReentrantAttempt === true &&" ++
            "  window.interceptedClickTrust.length > 0 &&" ++
            "  window.interceptedClickTrust.every((trusted) => !trusted);" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const event = new MouseEvent('exceptional');" ++
            "Object.defineProperty(event, 'relatedTarget', {" ++
            "  configurable: true," ++
            "  get() { throw new Error('blocked relatedTarget read'); }" ++
            "});" ++
            "let firstError = '';" ++
            "try { document.body.dispatchEvent(event); } catch (error) { firstError = error.message; }" ++
            "Object.defineProperty(event, 'relatedTarget', { configurable: true, value: null });" ++
            "return firstError === 'blocked relatedTarget read' && document.body.dispatchEvent(event) === true;" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const event = new Event('locked');" ++
            "const body = document.body;" ++
            "const originalId = body._id;" ++
            "let listenerCalls = 0;" ++
            "let nestedError = '';" ++
            "let targetNestedError = '';" ++
            "document.body.addEventListener('locked', () => { listenerCalls++; }, { once: true });" ++
            "Object.defineProperty(event, 'relatedTarget', {" ++
            "  configurable: true," ++
            "  get() {" ++
            "    try { document.body.dispatchEvent(event); } catch (error) { nestedError = error.name; }" ++
            "    return null;" ++
            "  }" ++
            "});" ++
            "Object.defineProperty(event, 'defaultPrevented', { configurable: true, get: () => true });" ++
            "Object.defineProperty(event, '_defaultPrevented', { configurable: true, get: () => true });" ++
            "Object.defineProperty(body, '_id', {" ++
            "  configurable: true," ++
            "  get() {" ++
            "    try { body.dispatchEvent(event); } catch (error) { targetNestedError = error.name; }" ++
            "    return originalId;" ++
            "  }" ++
            "});" ++
            "let dispatchResult = false;" ++
            "try { dispatchResult = body.dispatchEvent(event); }" ++
            "finally { Object.defineProperty(body, '_id', { configurable: true, value: originalId, writable: true }); }" ++
            "return dispatchResult === true && listenerCalls === 1 && nestedError === 'InvalidStateError' && targetNestedError === 'InvalidStateError';" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const form = document.querySelector('#form');" ++
            "let event = null;" ++
            "let intercepted = false;" ++
            "form.addEventListener('reset', (resetEvent) => { event = resetEvent; }, { once: true });" ++
            "form.dispatchEvent = () => { intercepted = true; return true; };" ++
            "form.reset();" ++
            "delete form.dispatchEvent;" ++
            "const initiallyTrusted = event.isTrusted;" ++
            "form.dispatchEvent(event);" ++
            "return initiallyTrusted === true && intercepted === false && event.isTrusted === false;" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const form = document.querySelector('#form');" ++
            "const descriptor = Object.getOwnPropertyDescriptor(Event.prototype, 'type');" ++
            "let forgedListenerCalled = false;" ++
            "let resetListenerCalled = false;" ++
            "form.addEventListener('forged-reset', () => { forgedListenerCalled = true; });" ++
            "form.addEventListener('reset', () => { resetListenerCalled = true; }, { once: true });" ++
            "Object.defineProperty(Event.prototype, 'type', { configurable: true, get: () => 'forged-reset' });" ++
            "try { form.reset(); } finally { Object.defineProperty(Event.prototype, 'type', descriptor); }" ++
            "return forgedListenerCalled === false && resetListenerCalled === true;" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const button = document.querySelector('#button');" ++
            "let listenerCalled = false;" ++
            "button.addEventListener('reset', () => { listenerCalled = true; });" ++
            "let errorName = '';" ++
            "try { HTMLFormElement.prototype.reset.call(button); } catch (error) { errorName = error.name; }" ++
            "return errorName === 'TypeError' && listenerCalled === false;" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const form = document.createElementNS('urn:example', 'form');" ++
            "let listenerCalled = false;" ++
            "form.addEventListener('reset', () => { listenerCalled = true; });" ++
            "let errorName = '';" ++
            "try { HTMLFormElement.prototype.reset.call(form); } catch (error) { errorName = error.name; }" ++
            "return errorName === 'TypeError' && listenerCalled === false;" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const button = document.querySelector('#button');" ++
            "const form = document.querySelector('#form');" ++
            "const originalId = form._id;" ++
            "let victimTriggered = false;" ++
            "button.addEventListener('reset', () => { victimTriggered = true; });" ++
            "form._id = button._id;" ++
            "let errorName = '';" ++
            "try { form.reset(); } catch (error) { errorName = error.name; } finally { form._id = originalId; }" ++
            "return errorName === 'TypeError' && victimTriggered === false;" ++
            "})()",
        );
    }
    recordCase(res, "trusted-events", ok);
}

// 8. vendor-prefix-style
fn runVendorPrefixStyle(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<body></body>");
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const el = document.createElement('div');" ++
            "document.body.appendChild(el);" ++
            "el.style.setProperty('-webkit-border-radius', '1px');" ++
            "const prefixedSet = el.style.getPropertyValue('-webkit-border-radius');" ++
            "el.style.cssText = '';" ++
            "el.style.setProperty('-webkit-align-content', 'center');" ++
            "const aliasTarget = el.style.getPropertyValue('align-content');" ++
            "el.style.cssText = '';" ++
            "el.style.webkitTransform = 'scale(4)';" ++
            "const camelWrite = el.style.getPropertyValue('-webkit-transform');" ++
            "el.style.cssText = 'transform: scale(5)';" ++
            "const computedAlias = getComputedStyle(el).getPropertyValue('-webkit-transform');" ++
            "return prefixedSet === '1px' &&" ++
            "  aliasTarget === 'center' &&" ++
            "  camelWrite === 'scale(4)' &&" ++
            "  computedAlias === 'matrix(5, 0, 0, 5, 0, 0)';" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const box = document.createElement('div');" ++
            "box.style.cssText = 'float: left; width: 40px; height: 40px';" ++
            "document.body.appendChild(box);" ++
            "const aliasRead = box.style.cssFloat;" ++
            "const plainRead = box.style.float;" ++
            "const computedRead = getComputedStyle(box).float;" ++
            "box.style.cssFloat = 'right';" ++
            "const afterAliasWrite = getComputedStyle(box).float;" ++
            "const plainSeesIt = box.style.float;" ++
            "const text = box.style.cssText;" ++
            "box.style.setProperty('float', 'none');" ++
            "const afterSetProperty = getComputedStyle(box).float;" ++
            "return aliasRead === 'left' &&" ++
            "  plainRead === 'left' &&" ++
            "  computedRead === 'left' &&" ++
            "  afterAliasWrite === 'right' &&" ++
            "  plainSeesIt === 'right' &&" ++
            "  text.indexOf('css-float') < 0 &&" ++
            "  afterSetProperty === 'none';" ++
            "})()",
        );
    }
    recordCase(res, "vendor-prefix-style", ok);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runSvgTextEscape(&client, res);
    runTabFocus(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runTableAnonymousBoxes(&client, res);
    runTextFillColor(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runThemeFlipRepaint(&client, res);
    runTransitionReusedNodeSlot(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runTrustedEvents(&client, res);
    runVendorPrefixStyle(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 14 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
