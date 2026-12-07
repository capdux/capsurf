// test/e2e/cp/test_direct_cdp_e2e_batch26.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 26 (4-thread concurrent, 32MB stack)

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

fn sleepMs(ms: u32) {
    let rem: u32 = ms;
    while (rem > 0) {
        const chunk: u32 = if (rem > 50) 50 else rem;
        * = usleep(chunk * 1000);
        rem -= chunk;
    }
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

fn extractJsonInt(json: []const u8, key: []const u8): i64? {
    let pat_buf: [128]u8 = undefined;
    const pat = std.fmt.bufPrint(&pat_buf, "\"{s}\":", .{key}) catch return null;
    const pos = std.mem.indexOf(u8, json, pat) orelse return null;
    let i = pos + pat.len;
    while (i < json.len && (json[i] == ' ' || json[i] == '\t')) : (i += 1) {}
    if (i >= json.len) return null;
    let end = i;
    if (json[end] == '-') end += 1;
    while (end < json.len && json[end] >= '0' && json[end] <= '9') : (end += 1) {}
    if (end == i || (json[i] == '-' && end == i + 1)) return null;
    return std.fmt.parseInt(i64, json[i..end], 10) catch null;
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

fn mouseMove(client: *DirectCdpClient, x: i32, y: i32): bool {
    let buf: [256]u8 = undefined;
    const params = std.fmt.bufPrint(
        &buf,
        "{{\"type\":\"mouseMoved\",\"x\":{d},\"y\":{d}}}",
        .{ x, y },
    ) catch return false;
    const res = client.send("Input.dispatchMouseEvent", params) catch return false;
    client.alloc.free(res);
    return true;
}

fn mouseWheel(client: *DirectCdpClient, x: i32, y: i32, dx: i32, dy: i32): bool {
    let buf: [256]u8 = undefined;
    const params = std.fmt.bufPrint(
        &buf,
        "{{\"type\":\"mouseWheel\",\"x\":{d},\"y\":{d},\"deltaX\":{d},\"deltaY\":{d}}}",
        .{ x, y, dx, dy },
    ) catch return false;
    const res = client.send("Input.dispatchMouseEvent", params) catch return false;
    client.alloc.free(res);
    return true;
}

const FIXED_POS_HTML: []const u8 =
    "<!doctype html>\n" ++
    "<html>\n" ++
    "<head><meta charset=\"utf-8\" /><title>fixed position</title>\n" ++
    "<style>\n" ++
    "  body { margin: 0 }\n" ++
    "  #bar { position: fixed; top: 10px; left: 20px; width: 200px; height: 40px; background: #0c0 }\n" ++
    "  #inbar { position: relative; top: 5px; left: 5px; width: 50px; height: 10px; background: #00c }\n" ++
    "  #rel1, #rel2 { position: relative }\n" ++
    "  #churn { width: 10px; height: 2px; background: #0c0 }\n" ++
    "  #sronly { position: absolute; top: 20px; left: 10px; width: 1px; height: 1px;\n" ++
    "            overflow: hidden; clip: rect(0, 0, 0, 0); clip-path: inset(50%);\n" ++
    "            font: 16px monospace; color: #f0f; white-space: pre }\n" ++
    "  #abs { position: absolute; top: 60px; left: 30px; width: 80px; height: 20px; background: #c00 }\n" ++
    "  #stick { position: sticky; top: 15px; width: 100px; height: 30px; background: #cc0 }\n" ++
    "  #spacer { height: 3000px }\n" ++
    "</style>\n" ++
    "</head>\n" ++
    "<body>\n" ++
    "  <div id=\"bar\"><div id=\"inbar\"></div><div id=\"churn\"></div>\n" ++
    "    <div id=\"rel1\"><div id=\"rel2\"><div><span id=\"sronly\">HIDDEN LABEL TEXT</span></div></div></div>\n" ++
    "  </div>\n" ++
    "  <div id=\"abs\"></div>\n" ++
    "  <div id=\"stick\"></div>\n" ++
    "  <div id=\"spacer\"></div>\n" ++
    "  <script>\n" ++
    "    addEventListener(\"scroll\", () => {\n" ++
    "      document.getElementById(\"churn\").style.width =\n" ++
    "        (10 + (Math.round(window.pageYOffset / 100) % 7)) + \"px\";\n" ++
    "    });\n" ++
    "  </script>\n" ++
    "</body>\n" ++
    "</html>";

// 1. fixed-position-scroll
fn runFixedPositionScroll(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(600, 300) && client.setContent(FIXED_POS_HTML);
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const r = (id) => {" ++
            "    const b = document.getElementById(id).getBoundingClientRect();" ++
            "    return [Math.round(b.x), Math.round(b.y), Math.round(b.width), Math.round(b.height)];" ++
            "  };" ++
            "  const before = r('bar');" ++
            "  window.scrollTo(0, 500);" ++
            "  const bar = r('bar');" ++
            "  const inbar = r('inbar');" ++
            "  const abs = r('abs');" ++
            "  const stick = r('stick');" ++
            "  return JSON.stringify(before) === '[20,10,200,40]' &&" ++
            "    window.pageYOffset === 500 &&" ++
            "    JSON.stringify(bar) === '[20,10,200,40]' &&" ++
            "    JSON.stringify(inbar) === '[25,15,50,10]' &&" ++
            "    JSON.stringify(abs) === '[30,-440,80,20]' &&" ++
            "    JSON.stringify(stick) === '[0,15,100,30]';" ++
            "})()",
        );
    }

    if (ok) {
        ok = client.setViewport(600, 300) && client.setContent(FIXED_POS_HTML);
        if (ok) ok = mouseMove(client, 300, 150);
        if (ok) {
            let i: u32 = 0;
            while (i < 20) : (i += 1) {
                if (!mouseWheel(client, 300, 150, 0, 200)) {
                    ok = false;
                    break;
                }
            }
        }
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const b = document.getElementById('bar').getBoundingClientRect();" ++
                "  const s = document.getElementById('stick').getBoundingClientRect();" ++
                "  return Math.round(window.pageYOffset) > 1000 &&" ++
                "    Math.round(b.x) === 20 && Math.round(b.y) === 10 &&" ++
                "    Math.round(s.x) === 0 && Math.round(s.y) === 15;" ++
                "})()",
            );
        }
        if (ok) {
            if (png_bytes := captureScreenshotPng(client, client.alloc)) {
                defer client.alloc.free(png_bytes);
                if (png := decodePng(client.alloc, png_bytes)) {
                    defer client.alloc.free(png.rgba);
                    let magenta: usize = 0;
                    let idx: usize = 0;
                    while (idx + 3 < png.rgba.len) : (idx += 4) {
                        const r = png.rgba[idx];
                        const g = png.rgba[idx + 1];
                        const b = png.rgba[idx + 2];
                        if (r > 150 && g < 80 && b > 150) magenta += 1;
                    }
                    ok = magenta == 0;
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
    }

    recordCase(res, "fixed-position-scroll", ok);
}

// 2. fixed-position-viewport
fn runFixedPositionViewport(client: *DirectCdpClient, res: *SuiteResult) {
    const html1 =
        "<!doctype html>\n" ++
        "<style>\n" ++
        "  body { margin: 0; }\n" ++
        "  div { position: fixed; }\n" ++
        "</style>\n" ++
        "<p style=\"margin:0;height:20px\">short document</p>\n" ++
        "<div id=\"overlay\" style=\"inset:0\"></div>\n" ++
        "<div id=\"footer\" style=\"left:0;right:0;bottom:0;height:30px\"></div>\n" ++
        "<div id=\"pct\" style=\"top:50%;left:25%;width:10px;height:10px\"></div>\n" ++
        "<div id=\"margins\" style=\"top:0;bottom:0;left:0;width:10px;margin:10px 0\"></div>";

    let ok = client.setViewport(600, 300) && client.setContent(html1);
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const out = {};" ++
            "  for (const el of document.querySelectorAll('div[id]')) {" ++
            "    const b = el.getBoundingClientRect();" ++
            "    out[el.id] = [b.x, b.y, b.width, b.height].map(Math.round);" ++
            "  }" ++
            "  return JSON.stringify(out.overlay) === '[0,0,600,300]' &&" ++
            "    JSON.stringify(out.footer) === '[0,270,600,30]' &&" ++
            "    JSON.stringify(out.pct) === '[150,150,10,10]' &&" ++
            "    JSON.stringify(out.margins) === '[0,10,10,280]';" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.setViewport(400, 500);
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const out = {};" ++
                "  for (const el of document.querySelectorAll('div[id]')) {" ++
                "    const b = el.getBoundingClientRect();" ++
                "    out[el.id] = [b.x, b.y, b.width, b.height].map(Math.round);" ++
                "  }" ++
                "  return JSON.stringify(out.overlay) === '[0,0,400,500]' &&" ++
                "    JSON.stringify(out.footer) === '[0,470,400,30]' &&" ++
                "    JSON.stringify(out.pct) === '[100,250,10,10]' &&" ++
                "    JSON.stringify(out.margins) === '[0,10,10,480]';" ++
                "})()",
            );
        }
    }

    if (ok) {
        const html2 =
            "<!doctype html>\n" ++
            "<body style=\"position:fixed;inset:0;margin:0;overflow:hidden\">\n" ++
            "  <div style=\"position:absolute;inset:0;background:rgb(255,0,0)\"></div>\n" ++
            "</body>";
        ok = client.setViewport(400, 300) && client.setContent(html2);
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const b = document.body.getBoundingClientRect();" ++
                "  return b.width === 400 && b.height === 300 &&" ++
                "    document.documentElement.getBoundingClientRect().height === 0;" ++
                "})()",
            );
        }
        if (ok) {
            if (png_bytes := captureScreenshotPng(client, client.alloc)) {
                defer client.alloc.free(png_bytes);
                if (png := decodePng(client.alloc, png_bytes)) {
                    defer client.alloc.free(png.rgba);
                    if (png.width >= 400 && png.height >= 300) {
                        const px1: usize = (150 * @as(usize, png.width) + 200) * 4;
                        const px2: usize = (299 * @as(usize, png.width) + 399) * 4;
                        ok = png.rgba[px1] == 255 && png.rgba[px1 + 1] == 0 && png.rgba[px1 + 2] == 0 &&
                            png.rgba[px2] == 255 && png.rgba[px2 + 1] == 0 && png.rgba[px2 + 2] == 0;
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

    recordCase(res, "fixed-position-viewport", ok);
}

// 3. history-shim-probe
fn runHistoryShimProbe(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<!doctype html><html><head><title>lifecycle</title></head><body>ok</body></html>");
    if (ok) {
        ok = client.evalTrue(
            "(async () => {" ++
            "  const hasHistory = typeof window.history === 'object' && window.history !== null;" ++
            "  if (!hasHistory || window.history.state !== null || window.history.length !== 1 || window.history.scrollRestoration !== 'auto') return false;" ++
            "  window.history.pushState({ page: 1 }, '', '/active');" ++
            "  if (JSON.stringify(window.history.state) !== '{\"page\":1}') return false;" ++
            "  if (window.history.length !== 2 || window.location.pathname !== '/active' || !window.location.href.endsWith('/active')) return false;" ++
            "  window.history.replaceState({ page: 2 }, '', '/completed');" ++
            "  if (JSON.stringify(window.history.state) !== '{\"page\":2}') return false;" ++
            "  if (window.history.length !== 2 || window.location.pathname !== '/completed') return false;" ++
            "  let captured = null;" ++
            "  const handler = (e) => { captured = { state: e.state, type: e.type }; };" ++
            "  window.addEventListener('popstate', handler);" ++
            "  window.history.go(-1);" ++
            "  await new Promise((r) => setTimeout(r, 0));" ++
            "  window.removeEventListener('popstate', handler);" ++
            "  if (!captured || captured.type !== 'popstate' || captured.state !== null) return false;" ++
            "  if (window.history.state !== null) return false;" ++
            "  if (typeof window.history.back !== 'function' || typeof window.history.forward !== 'function' || typeof window.history.go !== 'function') return false;" ++
            "  const beforeLen = window.history.length;" ++
            "  const beforeState = window.history.state;" ++
            "  window.history.go(99);" ++
            "  return window.history.length === beforeLen && window.history.state === beforeState;" ++
            "})()",
        );
    }
    recordCase(res, "history-shim-probe", ok);
}

// 4. onhashchange-probe
fn runOnhashchangeProbe(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<!doctype html><html><body></body></html>");
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const out = {};" ++
            "  out.onhashchange_in_window = 'onhashchange' in window;" ++
            "  out.onpopstate_in_window = 'onpopstate' in window;" ++
            "  out.documentMode_is_undefined = document.documentMode === undefined;" ++
            "  out.directorBranchTaken = 'onhashchange' in window && (document.documentMode === undefined || document.documentMode > 7);" ++
            "  let _fired = 'not-yet';" ++
            "  window.onhashchange = function(_e) { _fired = 'called'; };" ++
            "  out.assignmentReadsBack = typeof window.onhashchange === 'function';" ++
            "  return !!out.onhashchange_in_window && !!out.onpopstate_in_window && !!out.documentMode_is_undefined && !!out.directorBranchTaken && !!out.assignmentReadsBack;" ++
            "})()",
        );
    }
    recordCase(res, "onhashchange-probe", ok);
}

// 5. link-onload-media
fn runLinkOnloadMedia(client: *DirectCdpClient, res: *SuiteResult) {
    const html1 =
        "<!doctype html>\n" ++
        "<html>\n" ++
        "<head>\n" ++
        "  <link rel=\"stylesheet\" href=\"data:text/css,%23hero%20%7B%20color%3A%20rgb(184%2C%2063%2C%2069)%3B%20font-size%3A%2080px%3B%20%7D\"\n" ++
        "        media=\"print\" onload=\"this.media='all'\">\n" ++
        "</head>\n" ++
        "<body>\n" ++
        "  <div id=\"hero\">hero</div>\n" ++
        "</body>\n" ++
        "</html>";

    let ok = client.setContent(html1);
    if (ok) {
        ok = client.evalTrue(
            "(async () => {" ++
            "  const link = document.querySelector(\"link[rel~='stylesheet']\");" ++
            "  for (let i = 0; i < 50 && link && link.media !== 'all'; i++) {" ++
            "    await new Promise((r) => setTimeout(r, 20));" ++
            "  }" ++
            "  const cs = getComputedStyle(document.getElementById('hero'));" ++
            "  return !!link && link.media === 'all' && cs.color === 'rgb(184, 63, 69)' && cs.fontSize === '80px';" ++
            "})()",
        );
    }

    if (ok) {
        const html2 =
            "<!doctype html>\n" ++
            "<html>\n" ++
            "<head>\n" ++
            "  <link rel=\"stylesheet\" href=\"data:text/css,%23masthead%20%7B%20background-color%3A%20rgb(140%2C%2045%2C%2025)%3B%20%7D\" media=\"screen\">\n" ++
            "  <link rel=\"stylesheet\" href=\"data:text/css,%23masthead%20%7B%20display%3A%20none%3B%20%7D\" media=\"print\">\n" ++
            "</head>\n" ++
            "<body>\n" ++
            "  <div id=\"masthead\">masthead</div>\n" ++
            "</body>\n" ++
            "</html>";
        ok = client.setContent(html2);
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const el = document.getElementById('masthead');" ++
                "  const printLink = document.querySelector(\"link[media='print']\");" ++
                "  const before = getComputedStyle(el).display;" ++
                "  printLink.media = 'screen';" ++
                "  const after = getComputedStyle(el).display;" ++
                "  printLink.media = 'print';" ++
                "  const restored = getComputedStyle(el).display;" ++
                "  return before === 'block' && after === 'none' && restored === 'block';" ++
                "})()",
            );
        }
    }

    recordCase(res, "link-onload-media", ok);
}

// 6. target-dom-reclaim
const BIG_DOC_ROWS: usize = 6000;
const MAX_ENGINE_WASM_GROWTH_BYTES: i64 = 8 * 1024 * 1024;

fn buildBigDocHtml(alloc: std.mem.Allocator, row_count: usize, seed: usize): ([]u8)? {
    let body: std.ArrayList(u8) = .empty;
    errdefer body.deinit(alloc);

    let head_buf: [512]u8 = undefined;
    const head = std.fmt.bufPrint(
        &head_buf,
        "<!doctype html>\n<html>\n<head>\n<meta charset=\"utf-8\">\n<title>big-doc {d}</title>\n" ++
        "<style>p {{ margin: 0; font-size: 12px; }} .a {{ color: #036; }} .b {{ color: #630; }}</style>\n" ++
        "</head>\n<body>\n<h1>big-doc {d}</h1>\n",
        .{ seed, seed },
    ) catch return null;
    body.appendSlice(alloc, head) catch return null;

    let row_buf: [256]u8 = undefined;
    let r: usize = 0;
    while (r < row_count) : (r += 1) {
        const line = std.fmt.bufPrint(
            &row_buf,
            "<p class=\"r{d}\" data-seed=\"{d}\" data-i=\"{d}\"><span class=\"a\">row {d}</span> <em>of seed {d}</em> <span class=\"b\">lorem ipsum dolor sit amet consectetur</span></p>\n",
            .{ r, seed, r, r, seed },
        ) catch return null;
        body.appendSlice(alloc, line) catch return null;
    }
    body.appendSlice(alloc, "</body>\n</html>") catch return null;
    return body.toOwnedSlice(alloc) catch null;
}

fn getWasmBytes(client: *DirectCdpClient): i64? {
    const res = client.send("Kitesurf.getMemoryStats", "{}") catch return null;
    defer client.alloc.free(res);
    return extractJsonInt(res, "wasmBytes");
}

fn runTargetDomReclaim(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = true;

    // Subcase 1: repeated navigates of a large document keep engine wasm bounded
    if (html0 := buildBigDocHtml(client.alloc, BIG_DOC_ROWS, 0)) {
        defer client.alloc.free(html0);
        ok = client.setContent(html0) && client.evalTrue("document.title === 'big-doc 0'");
    } else {
        ok = false;
    }

    const before1 = if (ok) getWasmBytes(client) else null;
    if (before1 == null) ok = false;

    if (ok) {
        let title_expr_buf: [128]u8 = undefined;
        let i: usize = 1;
        while (i <= 5) : (i += 1) {
            if (html_i := buildBigDocHtml(client.alloc, BIG_DOC_ROWS, i)) {
                defer client.alloc.free(html_i);
                const tex = std.fmt.bufPrint(
                    &title_expr_buf,
                    "document.title === 'big-doc {d}'",
                    .{i},
                ) catch {
                    ok = false;
                    break;
                };
                if (!client.setContent(html_i) || !client.evalTrue(tex)) {
                    ok = false;
                    break;
                }
            } else {
                ok = false;
                break;
            }
        }
    }

    if (ok) {
        if (after1 := getWasmBytes(client)) {
            const grew1 = after1 - before1.?;
            if (grew1 >= MAX_ENGINE_WASM_GROWTH_BYTES) ok = false;
        } else {
            ok = false;
        }
    }

    // Subcase 2: concurrent targets don't each pin a resident parse
    if (ok) {
        if (html100 := buildBigDocHtml(client.alloc, BIG_DOC_ROWS, 100)) {
            defer client.alloc.free(html100);
            ok = client.setContent(html100) && client.evalTrue("document.title === 'big-doc 100'");
        } else {
            ok = false;
        }
    }

    const before2 = if (ok) getWasmBytes(client) else null;
    if (before2 == null) ok = false;

    if (ok) {
        let extra1 = DirectCdpClient.init(client.alloc) catch null;
        defer if (e1 := *extra1) e1.deinit();
        let extra2 = DirectCdpClient.init(client.alloc) catch null;
        defer if (e2 := *extra2) e2.deinit();
        let extra3 = DirectCdpClient.init(client.alloc) catch null;
        defer if (e3 := *extra3) e3.deinit();

        if (extra1 == null || extra2 == null || extra3 == null) {
            ok = false;
        } else {
            if (h1 := buildBigDocHtml(client.alloc, BIG_DOC_ROWS, 101)) {
                defer client.alloc.free(h1);
                if (!extra1.?.setContent(h1) || !extra1.?.evalTrue("document.title === 'big-doc 101'")) ok = false;
            } else {
                ok = false;
            }
            if (ok) {
                if (h2 := buildBigDocHtml(client.alloc, BIG_DOC_ROWS, 102)) {
                    defer client.alloc.free(h2);
                    if (!extra2.?.setContent(h2) || !extra2.?.evalTrue("document.title === 'big-doc 102'")) ok = false;
                } else {
                    ok = false;
                }
            }
            if (ok) {
                if (h3 := buildBigDocHtml(client.alloc, BIG_DOC_ROWS, 103)) {
                    defer client.alloc.free(h3);
                    if (!extra3.?.setContent(h3) || !extra3.?.evalTrue("document.title === 'big-doc 103'")) ok = false;
                } else {
                    ok = false;
                }
            }
        }

        if (ok) {
            if (after2 := getWasmBytes(client)) {
                const grew2 = after2 - before2.?;
                if (grew2 >= MAX_ENGINE_WASM_GROWTH_BYTES) ok = false;
            } else {
                ok = false;
            }
        }
    }

    recordCase(res, "target-dom-reclaim", ok);
}

// 7. timer-wheel
fn getWakesFired(client: *DirectCdpClient): i64? {
    let params_buf: [256]u8 = undefined;
    const params = std.fmt.bufPrint(
        &params_buf,
        "{{\"targetId\":\"{s}\"}}",
        .{client.session.target_id},
    ) catch return null;
    const res = client.send("Kitesurf.getMemoryStats", params) catch return null;
    defer client.alloc.free(res);
    const tw_pos = std.mem.indexOf(u8, res, "\"timerWheel\"") orelse return null;
    return extractJsonInt(res[tw_pos..], "wakesFired");
}

fn runTimerWheel(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("");
    if (ok) {
        ok = client.evalTrue(
            "(async () => {" ++
            "  const timeoutIds = [];" ++
            "  let timeoutError = null;" ++
            "  try {" ++
            "    for (let i = 0; i < 11000; i++) {" ++
            "      timeoutIds.push(setTimeout(() => {}, 5000));" ++
            "    }" ++
            "  } catch (error) {" ++
            "    timeoutError = error.name;" ++
            "  }" ++
            "  let zeroFired = false;" ++
            "  const zeroStartedAt = Date.now();" ++
            "  await new Promise((resolve) => setTimeout(() => {" ++
            "    zeroFired = true;" ++
            "    resolve();" ++
            "  }, 0));" ++
            "  const zeroDelay = Date.now() - zeroStartedAt;" ++
            "  for (const id of timeoutIds) clearTimeout(id);" ++
            "  return timeoutError === null && zeroFired === true && zeroDelay < 1000;" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const ids = [];" ++
            "  let errorName = null;" ++
            "  try {" ++
            "    for (let i = 0; i < 11000; i++) ids.push(setTimeout('void 0', 5000));" ++
            "  } catch (error) {" ++
            "    errorName = error.name;" ++
            "  }" ++
            "  for (const id of ids) clearTimeout(String(id));" ++
            "  return errorName === null;" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const intervalIds = [];" ++
            "  let intervalError = null;" ++
            "  try {" ++
            "    for (let i = 0; i < 11000; i++) {" ++
            "      intervalIds.push(setInterval(() => {}, 5000));" ++
            "    }" ++
            "  } catch (error) {" ++
            "    intervalError = error.name;" ++
            "  }" ++
            "  for (const id of intervalIds) clearInterval(id);" ++
            "  return intervalError === null;" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {" ++
            "  const crossCleared = [];" ++
            "  const timeoutId = setTimeout(() => { crossCleared.push('timeout'); }, 0);" ++
            "  clearInterval(timeoutId);" ++
            "  const intervalId = setInterval(() => { crossCleared.push('interval'); }, 0);" ++
            "  clearTimeout(intervalId);" ++
            "  let selfClearingIntervalCalls = 0;" ++
            "  await new Promise((resolve) => {" ++
            "    const id = setInterval(() => {" ++
            "      selfClearingIntervalCalls++;" ++
            "      clearInterval(id);" ++
            "      setTimeout(resolve, 5);" ++
            "    }, 0);" ++
            "  });" ++
            "  return crossCleared.length === 0 && selfClearingIntervalCalls === 1;" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {" ++
            "  const startedAt = performance.now();" ++
            "  await new Promise((resolve) => setTimeout(resolve, '20'));" ++
            "  const coercedDelay = performance.now() - startedAt;" ++
            "  const originalDateNow = Date.now;" ++
            "  Date.now = () => 0;" ++
            "  let firedWithPatchedDate = false;" ++
            "  await new Promise((resolve) => setTimeout(() => {" ++
            "    firedWithPatchedDate = true;" ++
            "    resolve();" ++
            "  }, 5));" ++
            "  Date.now = originalDateNow;" ++
            "  let repeatedIntervalCalls = 0;" ++
            "  await new Promise((resolve) => {" ++
            "    const id = setInterval(() => {" ++
            "      repeatedIntervalCalls++;" ++
            "      if (repeatedIntervalCalls === 3) {" ++
            "        clearInterval(id);" ++
            "        resolve();" ++
            "      }" ++
            "    }, 1);" ++
            "  });" ++
            "  return coercedDelay >= 10 && firedWithPatchedDate === true && repeatedIntervalCalls === 3;" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {" ++
            "  const order = [];" ++
            "  await new Promise((resolve) => {" ++
            "    setTimeout(() => { order.push(1); }, 0);" ++
            "    setTimeout(() => { order.push(2); }, 0);" ++
            "    setTimeout(() => { order.push(3); }, 0);" ++
            "    setTimeout(resolve, 0);" ++
            "  });" ++
            "  return JSON.stringify(order) === '[1,2,3]';" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {" ++
            "  const order = [];" ++
            "  await new Promise((resolve) => {" ++
            "    setTimeout(() => {" ++
            "      order.push('timer-a');" ++
            "      Promise.resolve()" ++
            "        .then(() => { order.push('microtask-a'); })" ++
            "        .then(() => {" ++
            "          order.push('microtask-b');" ++
            "          clearTimeout(timerB);" ++
            "        });" ++
            "    }, 0);" ++
            "    const timerB = setTimeout(() => { order.push('timer-b'); }, 0);" ++
            "    setTimeout(resolve, 10);" ++
            "  });" ++
            "  return JSON.stringify(order) === '[\"timer-a\",\"microtask-a\",\"microtask-b\"]';" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {" ++
            "  const originalRaf = requestAnimationFrame;" ++
            "  requestAnimationFrame = (callback) => originalRaf(callback);" ++
            "  const res = await new Promise((resolve) => {" ++
            "    const timeout = setTimeout(() => resolve('timeout'), 1000);" ++
            "    requestAnimationFrame(() => {" ++
            "      clearTimeout(timeout);" ++
            "      resolve('raf');" ++
            "    });" ++
            "  });" ++
            "  return res === 'raf';" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {" ++
            "  let ranAfterThrow = false;" ++
            "  await new Promise((resolve) => {" ++
            "    setTimeout(() => { throw new Error('expected timer-wheel test error'); }, 0);" ++
            "    setTimeout(() => {" ++
            "      ranAfterThrow = true;" ++
            "      resolve();" ++
            "    }, 0);" ++
            "  });" ++
            "  return ranAfterThrow === true;" ++
            "})()",
        );
    }

    if (ok) {
        ok = client.setContent("");
        if (ok) {
            const before = getWakesFired(client);
            if (before != null) {
                const eval_ok = client.evalTrue(
                    "new Promise((resolve) => {" ++
                    "  let left = 10;" ++
                    "  (function tick() { if (--left === 0) resolve(true); else setTimeout(tick, 20); })();" ++
                    "})",
                );
                const after = getWakesFired(client);
                if (after != null && eval_ok) {
                    const fired = after.? - before.?;
                    ok = fired <= 60;
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
    }

    recordCase(res, "timer-wheel", ok);
}

// 8. timer-wheel-foreign-clear
fn runTimerWheelForeignClear(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<div id=\"n\">0</div><script>" ++
        "  for (let i = 1; i < 500; i++) { clearTimeout(i); clearInterval(i); }" ++
        "  let n = 0;" ++
        "  const el = document.getElementById('n');" ++
        "  setInterval(() => { n++; el.textContent = String(n); }, 20);" ++
        "  setTimeout(() => { el.setAttribute('data-timeout', 'fired'); }, 50);" ++
        "</script>",
    );

    if (ok) {
        let ready = false;
        let polls: u32 = 0;
        while (polls < 500) : (polls += 1) {
            if (client.evalTrue(
                "Number(document.getElementById('n').textContent) >= 5 && " ++
                "document.getElementById('n').getAttribute('data-timeout') === 'fired'",
            )) {
                ready = true;
                break;
            }
            sleepMs(20);
        }
        ok = ready;
    }

    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  for (let i = 1; i < 5000; i++) clearTimeout(i);" ++
            "  window.__beforeForeignClear = Number(document.getElementById('n').textContent);" ++
            "  return typeof window.__beforeForeignClear === 'number';" ++
            "})()",
        );
    }

    if (ok) {
        let advanced = false;
        let polls: u32 = 0;
        while (polls < 500) : (polls += 1) {
            if (client.evalTrue(
                "Number(document.getElementById('n').textContent) >= window.__beforeForeignClear + 5",
            )) {
                advanced = true;
                break;
            }
            sleepMs(20);
        }
        ok = advanced;
    }

    recordCase(res, "timer-wheel-foreign-clear", ok);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runFixedPositionScroll(&client, res);
    runFixedPositionViewport(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runHistoryShimProbe(&client, res);
    runOnhashchangeProbe(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runLinkOnloadMedia(&client, res);
    runTargetDomReclaim(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runTimerWheel(&client, res);
    runTimerWheelForeignClear(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 26 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
