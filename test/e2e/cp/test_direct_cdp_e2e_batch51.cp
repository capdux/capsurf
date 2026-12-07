// test/e2e/cp/test_direct_cdp_e2e_batch51.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 51 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 demo suites:
//   1. auto-navigate-demo (test/e2e/demo/auto-navigate-demo.e2e.test.ts)
//   2. bmp-emoji-fonts (test/e2e/demo/bmp-emoji-fonts.e2e.test.ts)
//   3. canvas-2d-draw-demo (test/e2e/demo/canvas-2d-draw-demo.e2e.test.ts)
//   4. canvas-2d-paint-demo (test/e2e/demo/canvas-2d-paint-demo.e2e.test.ts)
//   5. canvas-aspect-ratio-hack (test/e2e/demo/canvas-aspect-ratio-hack.e2e.test.ts)
//   6. canvas-detached-append (test/e2e/demo/canvas-detached-append.e2e.test.ts)
//   7. ce-upgrade-pipeline (test/e2e/demo/ce-upgrade-pipeline.e2e.test.ts)
//   8. clock-floor-stamp-demo (test/e2e/demo/clock-floor-stamp-demo.e2e.test.ts)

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

fn waitForTitlePrefix(client: *DirectCdpClient, prefix: []const u8, max_polls: usize): bool {
    let expr_buf: [256]u8 = [0; 256];
    const expr = std.fmt.bufPrint(
        &expr_buf,
        "document.title.indexOf('{s}') === 0",
        .{prefix},
    ) catch return false;
    let i: usize = 0;
    while (i < max_polls) : (i += 1) {
        if (client.evalTrue(expr)) return true;
        * = usleep(50_000);
    }
    return false;
}

// ---------------------------------------------------------------------------
// 1. auto-navigate-demo (test/e2e/demo/auto-navigate-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runAutoNavigateDemo(client: *DirectCdpClient, res: *SuiteResult) {
    const fixture_url = "https://ks.invalid/__fixtures/lifecycle.html";
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.navigate(fixture_url);
    }
    if (ok) {
        ok = client.evalTrue(
            "location.href === 'https://ks.invalid/__fixtures/lifecycle.html'",
        );
    }
    if (ok) {
        const ft = client.send("Page.getFrameTree", "{}") catch null;
        if (s := ft) {
            defer client.alloc.free(s);
            if (std.mem.indexOf(u8, s, fixture_url) == null) {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    if (ok) {
        const hist = client.send("Page.getNavigationHistory", "{}") catch null;
        if (s := hist) {
            defer client.alloc.free(s);
            if (std.mem.indexOf(u8, s, fixture_url) == null) {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    recordCase(res, "auto-navigate-demo", ok);
}

// ---------------------------------------------------------------------------
// 2. bmp-emoji-fonts (test/e2e/demo/bmp-emoji-fonts.e2e.test.ts)
// ---------------------------------------------------------------------------

fn countColorfulPixels(client: *DirectCdpClient): u32 {
    const png_bytes = captureScreenshotPng(client, client.alloc) ?? return 0;
    defer client.alloc.free(png_bytes);
    const png = decodePng(client.alloc, png_bytes) ?? return 0;
    defer client.alloc.free(png.rgba);

    const max_y: u32 = if (png.height < 90) png.height else 90;
    let colorful: u32 = 0;
    let y: u32 = 0;
    while (y < max_y) : (y += 1) {
        let x: u32 = 0;
        while (x < png.width) : (x += 1) {
            const idx: usize = (@as(usize, y) * @as(usize, png.width) + @as(usize, x)) * 4;
            const r = png.rgba[idx];
            const g = png.rgba[idx + 1];
            const b = png.rgba[idx + 2];
            const max_c = @max(r, @max(g, b));
            const min_c = @min(r, @min(g, b));
            if (max_c - min_c > 60) {
                colorful += 1;
            }
        }
    }
    return colorful;
}

fn checkBmpEmojiCase(client: *DirectCdpClient, html: []const u8): bool {
    if (!client.setContent(html)) return false;
    let polls: usize = 0;
    while (polls < 20) : (polls += 1) {
        if (countColorfulPixels(client) > 500) return true;
        * = usleep(50_000);
    }
    return false;
}

fn runBmpEmojiFonts(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = checkBmpEmojiCase(
            client,
            "<body style=\"margin:0;background:#fff\"><p style=\"font-size:64px;line-height:80px;font-family:sans-serif;margin:0\">\xe2\x9c\x85\xe2\x9d\x8c</p></body>",
        );
    }
    if (ok) {
        ok = checkBmpEmojiCase(
            client,
            "<body style=\"margin:0;background:#fff\"><p style=\"font-size:64px;line-height:80px;font-family:sans-serif;margin:0\">&#x2705;&#10060;</p></body>",
        );
    }
    if (ok) {
        ok = checkBmpEmojiCase(
            client,
            "<body style=\"margin:0;background:#fff\"><p id=row style=\"font-size:64px;line-height:80px;font-family:sans-serif;margin:0\"></p><script>row.textContent = String.fromCodePoint(0x2705, 0x274c);</script></body>",
        );
    }
    recordCase(res, "bmp-emoji-fonts", ok);
}

// ---------------------------------------------------------------------------
// 3. canvas-2d-draw-demo (test/e2e/demo/canvas-2d-draw-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runCanvas2dDrawDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<style>\n" ++
            "  body { margin: 0; background: #808080; }\n" ++
            "  #cv { position: absolute; left: 40px; top: 30px; }\n" ++
            "</style>\n" ++
            "<canvas id=\"cv\" width=\"200\" height=\"160\"></canvas>\n" ++
            "<script>\n" ++
            "(function () {\n" ++
            "  var out = {};\n" ++
            "  var cv = document.getElementById(\"cv\");\n" ++
            "  var ctx = cv.getContext(\"2d\");\n" ++
            "  out.ctxOk = !!ctx;\n" ++
            "  if (!ctx) { document.title = \"CANVASDRAW:\" + JSON.stringify(out); return; }\n" ++
            "  ctx.fillStyle = \"red\";\n" ++
            "  out.fillStyleSerialized = ctx.fillStyle;\n" ++
            "  ctx.fillStyle = \"not-a-color\";\n" ++
            "  out.invalidIgnored = ctx.fillStyle;\n" ++
            "  ctx.fillRect(0, 0, 100, 80);\n" ++
            "  ctx.fillStyle = \"#0000ff\";\n" ++
            "  ctx.beginPath();\n" ++
            "  ctx.arc(150, 40, 28, 0, Math.PI * 2);\n" ++
            "  ctx.fill();\n" ++
            "  ctx.save();\n" ++
            "  ctx.translate(0, 80);\n" ++
            "  ctx.fillStyle = \"rgb(0, 128, 0)\";\n" ++
            "  ctx.fillRect(0, 0, 100, 80);\n" ++
            "  ctx.restore();\n" ++
            "  var grad = ctx.createLinearGradient(100, 0, 200, 0);\n" ++
            "  grad.addColorStop(0, \"red\");\n" ++
            "  grad.addColorStop(1, \"yellow\");\n" ++
            "  ctx.fillStyle = grad;\n" ++
            "  ctx.fillRect(100, 80, 100, 80);\n" ++
            "  ctx.strokeStyle = \"white\";\n" ++
            "  ctx.lineWidth = 8;\n" ++
            "  ctx.beginPath();\n" ++
            "  ctx.moveTo(10, 120);\n" ++
            "  ctx.lineTo(90, 120);\n" ++
            "  ctx.stroke();\n" ++
            "  ctx.clearRect(0, 60, 10, 10);\n" ++
            "  ctx.save();\n" ++
            "  ctx.beginPath();\n" ++
            "  ctx.rect(120, 8, 20, 12);\n" ++
            "  ctx.clip();\n" ++
            "  ctx.fillStyle = \"black\";\n" ++
            "  ctx.fillRect(0, 0, 200, 160);\n" ++
            "  ctx.restore();\n" ++
            "  function px(x, y) {\n" ++
            "    var d = ctx.getImageData(x, y, 1, 1).data;\n" ++
            "    return d[0] + \",\" + d[1] + \",\" + d[2] + \",\" + d[3];\n" ++
            "  }\n" ++
            "  out.redAt = px(50, 40);\n" ++
            "  out.blueAt = px(150, 40);\n" ++
            "  out.greenAt = px(50, 100);\n" ++
            "  out.notchAt = px(5, 65);\n" ++
            "  out.clippedAt = px(130, 14);\n" ++
            "  out.unclippedAt = px(150, 70);\n" ++
            "  function inkCount(x, y, w, h) {\n" ++
            "    var t = ctx.getImageData(x, y, w, h).data;\n" ++
            "    var n = 0;\n" ++
            "    for (var i = 3; i < t.length; i += 4) { if (t[i] > 0) n++; }\n" ++
            "    return n;\n" ++
            "  }\n" ++
            "  ctx.fillStyle = \"black\";\n" ++
            "  ctx.font = \"24px sans-serif\";\n" ++
            "  var m = ctx.measureText(\"Hi\");\n" ++
            "  out.measuredWidth = m.width;\n" ++
            "  var before = inkCount(104, 40, 40, 24);\n" ++
            "  ctx.fillText(\"Hi\", 104, 60);\n" ++
            "  out.textInkDelta = inkCount(104, 40, 40, 24) - before;\n" ++
            "  var url = cv.toDataURL(\"image/png\");\n" ++
            "  out.dataUrlOk = url.indexOf(\"data:image/png;base64,\") === 0 && url.length > 200;\n" ++
            "  out.pointIn = ctx.isPointInPath(130, 14);\n" ++
            "  document.title = \"CANVASDRAW:\" + JSON.stringify(out);\n" ++
            "})();\n" ++
            "</script>",
        );
    }
    if (ok) {
        ok = waitForTitlePrefix(client, "CANVASDRAW:", 40);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const api = JSON.parse(document.title.slice('CANVASDRAW:'.length));\n" ++
            "  return api.ctxOk === true &&\n" ++
            "    api.fillStyleSerialized === '#ff0000' &&\n" ++
            "    api.invalidIgnored === '#ff0000' &&\n" ++
            "    api.redAt === '255,0,0,255' &&\n" ++
            "    api.blueAt === '0,0,255,255' &&\n" ++
            "    api.greenAt === '0,128,0,255' &&\n" ++
            "    api.notchAt === '0,0,0,0' &&\n" ++
            "    api.clippedAt === '0,0,0,255' &&\n" ++
            "    api.unclippedAt !== '0,0,0,255' &&\n" ++
            "    api.measuredWidth > 5 &&\n" ++
            "    api.textInkDelta > 10 &&\n" ++
            "    api.dataUrlOk === true &&\n" ++
            "    api.pointIn === true;\n" ++
            "})()",
        );
    }
    if (ok) {
        * = usleep(500_000);
        if (png_bytes := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(png_bytes);
            if (png := decodePng(client.alloc, png_bytes)) {
                defer client.alloc.free(png.rgba);
                ok = sampleNear(png, 40 + 50, 30 + 40, 255, 0, 0, 25) &&
                    sampleNear(png, 40 + 150, 30 + 40, 0, 0, 255, 25) &&
                    sampleNear(png, 40 + 50, 30 + 100, 0, 128, 0, 25) &&
                    sampleNear(png, 40 + 50, 30 + 120, 255, 255, 255, 25) &&
                    sampleNear(png, 40 + 104, 30 + 150, 250, 20, 0, 25) &&
                    sampleNear(png, 40 + 196, 30 + 150, 255, 245, 0, 25) &&
                    sampleNear(png, 40 + 5, 30 + 65, 128, 128, 128, 25) &&
                    sampleNear(png, 40 + 130, 30 + 14, 0, 0, 0, 25) &&
                    sampleNear(png, 40 + 260, 30 + 40, 128, 128, 128, 25);
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    recordCase(res, "canvas-2d-draw-demo", ok);
}

// ---------------------------------------------------------------------------
// 4. canvas-2d-paint-demo (test/e2e/demo/canvas-2d-paint-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn checkPixelExact(client: *DirectCdpClient, x: u32, y: u32, wr: u8, wg: u8, wb: u8): bool {
    const png_bytes = captureScreenshotPng(client, client.alloc) ?? return false;
    defer client.alloc.free(png_bytes);
    const png = decodePng(client.alloc, png_bytes) ?? return false;
    defer client.alloc.free(png.rgba);
    return sampleNear(png, x, y, wr, wg, wb, 0);
}

fn runCanvas2dPaintDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);

    // Part 1: a canvas drawn after its last push shows in the next frame
    if (ok) {
        ok = client.setContent(
            "<body style=\"margin:0\"><canvas id=c width=40 height=40></canvas><script>\n" ++
            "  globalThis[Symbol.for(\"kitesurf.internals\")].canvasPushMs = 600000;\n" ++
            "  const ctx = c.getContext(\"2d\");\n" ++
            "  globalThis.draw = (color) => { ctx.fillStyle = color; ctx.fillRect(0, 0, 40, 40); };\n" ++
            "</script>",
        );
    }
    if (ok) {
        const eval_red = client.eval("window.draw('red')") catch null;
        if (s := eval_red) {
            client.alloc.free(s);
        } else {
            ok = false;
        }
        if (ok) ok = checkPixelExact(client, 20, 20, 255, 0, 0);
    }
    if (ok) {
        const eval_blue = client.eval("window.draw('blue')") catch null;
        if (s := eval_blue) {
            client.alloc.free(s);
        } else {
            ok = false;
        }
        if (ok) ok = checkPixelExact(client, 20, 20, 0, 0, 255);
    }

    // Part 2: full-plane putImageData snapshots the latest pending pixels
    if (ok) {
        ok = client.setContent("<canvas width=2 height=1></canvas>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const canvas = document.querySelector('canvas');\n" ++
            "  const context = canvas && canvas.getContext('2d');\n" ++
            "  if (!context) return false;\n" ++
            "  const image = context.createImageData(2, 1);\n" ++
            "  image.data.set([255, 0, 0, 255, 255, 0, 0, 255]);\n" ++
            "  context.putImageData(image, 0, 0);\n" ++
            "  image.data.set([0, 0, 255, 255, 0, 0, 255, 255]);\n" ++
            "  context.putImageData(image, 0, 0);\n" ++
            "  image.data.fill(0);\n" ++
            "  const coalesced = Array.from(context.getImageData(0, 0, 2, 1).data);\n" ++
            "  image.data.set([0, 255, 0, 255, 0, 255, 0, 255]);\n" ++
            "  context.putImageData(image, 0, 0);\n" ++
            "  image.data.fill(0);\n" ++
            "  const finalPx = Array.from(context.getImageData(0, 0, 2, 1).data);\n" ++
            "  return JSON.stringify([coalesced, finalPx]) === JSON.stringify([[0, 0, 255, 255, 0, 0, 255, 255], [0, 255, 0, 255, 0, 255, 0, 255]]);\n" ++
            "})()",
        );
    }

    // Part 3: canvas-2d-paint-demo fixture
    if (ok) {
        ok = client.setContent(
            "<style>\n" ++
            "  body { margin: 0; background: #808080; }\n" ++
            "  #cv { position: absolute; left: 40px; top: 30px; width: 200px; height: 160px; }\n" ++
            "</style>\n" ++
            "<canvas id=\"cv\" width=\"100\" height=\"80\"></canvas>\n" ++
            "<script>\n" ++
            "(function () {\n" ++
            "  var out = {};\n" ++
            "  var cv = document.getElementById(\"cv\");\n" ++
            "  var ctx = cv.getContext(\"2d\");\n" ++
            "  out.ctxOk = !!ctx;\n" ++
            "  out.sameCtx = cv.getContext(\"2d\") === ctx;\n" ++
            "  out.webglNull = cv.getContext(\"webgl\") === null;\n" ++
            "  if (ctx) {\n" ++
            "    var img = ctx.createImageData(100, 80);\n" ++
            "    var colors = [[255,0,0],[0,128,0],[0,0,255],[255,255,0]];\n" ++
            "    for (var y = 0; y < 80; y++) {\n" ++
            "      for (var x = 0; x < 100; x++) {\n" ++
            "        var q = (y < 40 ? 0 : 2) + (x < 50 ? 0 : 1);\n" ++
            "        var i = (y * 100 + x) * 4;\n" ++
            "        img.data[i] = colors[q][0];\n" ++
            "        img.data[i+1] = colors[q][1];\n" ++
            "        img.data[i+2] = colors[q][2];\n" ++
            "        img.data[i+3] = 255;\n" ++
            "      }\n" ++
            "    }\n" ++
            "    ctx.putImageData(img, 0, 0);\n" ++
            "    var back = ctx.getImageData(60, 10, 1, 1);\n" ++
            "    out.roundTrip = back.data[0] + \",\" + back.data[1] + \",\" + back.data[2];\n" ++
            "  }\n" ++
            "  document.title = \"CANVAS2D:\" + JSON.stringify(out);\n" ++
            "})();\n" ++
            "</script>",
        );
    }
    if (ok) {
        ok = waitForTitlePrefix(client, "CANVAS2D:", 40);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const api = JSON.parse(document.title.slice('CANVAS2D:'.length));\n" ++
            "  return api.ctxOk === true && api.sameCtx === true && api.webglNull === true && api.roundTrip === '0,128,0';\n" ++
            "})()",
        );
    }
    if (ok) {
        let painted = false;
        let polls: usize = 0;
        while (polls < 30) : (polls += 1) {
            if (png_bytes := captureScreenshotPng(client, client.alloc)) {
                defer client.alloc.free(png_bytes);
                if (png := decodePng(client.alloc, png_bytes)) {
                    defer client.alloc.free(png.rgba);
                    if (sampleNear(png, 90, 70, 255, 0, 0, 0)) {
                        painted = sampleNear(png, 40 + 50, 30 + 40, 255, 0, 0, 10) &&
                            sampleNear(png, 40 + 150, 30 + 40, 0, 128, 0, 10) &&
                            sampleNear(png, 40 + 50, 30 + 120, 0, 0, 255, 10) &&
                            sampleNear(png, 40 + 150, 30 + 120, 255, 255, 0, 10) &&
                            sampleNear(png, 40 + 260, 30 + 40, 128, 128, 128, 10);
                        break;
                    }
                }
            }
            * = usleep(50_000);
        }
        ok = painted;
    }

    recordCase(res, "canvas-2d-paint-demo", ok);
}

// ---------------------------------------------------------------------------
// 5. canvas-aspect-ratio-hack (test/e2e/demo/canvas-aspect-ratio-hack.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runCanvasAspectRatioHack(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<style>\n" ++
            "  body { margin: 0; background: #808080; }\n" ++
            "  #wrap { position: absolute; left: 0; top: 0; width: 200px; height: 0; padding-bottom: 75%; }\n" ++
            "  #cv { position: absolute; left: 0; top: 0; width: 100%; }\n" ++
            "</style>\n" ++
            "<div id=\"wrap\"><canvas id=\"cv\" width=\"200\" height=\"150\"></canvas></div>\n" ++
            "<script>\n" ++
            "(function () {\n" ++
            "  var cv = document.getElementById(\"cv\");\n" ++
            "  var ctx = cv.getContext(\"2d\");\n" ++
            "  ctx.fillStyle = \"#ff0000\";\n" ++
            "  ctx.fillRect(0, 0, 200, 150);\n" ++
            "  setTimeout(function () {\n" ++
            "    var r = cv.getBoundingClientRect();\n" ++
            "    document.title = \"CANVASASPECT:\" + JSON.stringify({ w: Math.round(r.width), h: Math.round(r.height) });\n" ++
            "  }, 300);\n" ++
            "})();\n" ++
            "</script>",
        );
    }
    if (ok) {
        ok = waitForTitlePrefix(client, "CANVASASPECT:", 40);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const rect = JSON.parse(document.title.slice('CANVASASPECT:'.length));\n" ++
            "  return rect.w === 200 && rect.h > 100;\n" ++
            "})()",
        );
    }
    if (ok) {
        * = usleep(400_000);
        if (png_bytes := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(png_bytes);
            if (png := decodePng(client.alloc, png_bytes)) {
                defer client.alloc.free(png.rgba);
                ok = sampleNear(png, 100, 60, 255, 0, 0, 10);
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    recordCase(res, "canvas-aspect-ratio-hack", ok);
}

// ---------------------------------------------------------------------------
// 6. canvas-detached-append (test/e2e/demo/canvas-detached-append.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runCanvasDetachedAppend(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<style>\n" ++
            "  body { margin: 0; background: #808080; }\n" ++
            "  #cv { position: absolute; left: 40px; top: 30px; }\n" ++
            "</style>\n" ++
            "<script>\n" ++
            "(function () {\n" ++
            "  var cv = document.createElement(\"canvas\");\n" ++
            "  cv.id = \"cv\";\n" ++
            "  cv.width = 100;\n" ++
            "  cv.height = 100;\n" ++
            "  var ctx = cv.getContext(\"2d\");\n" ++
            "  ctx.fillStyle = \"#ff0000\";\n" ++
            "  ctx.fillRect(0, 0, 100, 100);\n" ++
            "  setTimeout(function () {\n" ++
            "    document.body.appendChild(cv);\n" ++
            "    setTimeout(function () {\n" ++
            "      document.title = \"CANVASDETACHED:\" + JSON.stringify({ appended: true });\n" ++
            "    }, 200);\n" ++
            "  }, 200);\n" ++
            "})();\n" ++
            "</script>",
        );
    }
    if (ok) {
        ok = waitForTitlePrefix(client, "CANVASDETACHED:", 40);
    }
    if (ok) {
        * = usleep(500_000);
        if (png_bytes := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(png_bytes);
            if (png := decodePng(client.alloc, png_bytes)) {
                defer client.alloc.free(png.rgba);
                ok = sampleNear(png, 40 + 50, 30 + 50, 255, 0, 0, 10) &&
                    sampleNear(png, 40 + 150, 30 + 50, 128, 128, 128, 10);
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    recordCase(res, "canvas-detached-append", ok);
}

// ---------------------------------------------------------------------------
// 7. ce-upgrade-pipeline (test/e2e/demo/ce-upgrade-pipeline.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runCeUpgradePipeline(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.navigate("http://localhost:8787/__fixtures/ce-mixin-late.html");
    }
    if (ok) {
        let ready = false;
        let polls: usize = 0;
        while (polls < 100) : (polls += 1) {
            if (client.evalTrue(
                "(() => {\n" ++
                "  const w = document.querySelector('my-mixed-widget');\n" ++
                "  const cls = customElements.get('my-mixed-widget');\n" ++
                "  const sr = w && w.shadowRoot;\n" ++
                "  const nested = sr && sr.querySelector('my-nested-widget');\n" ++
                "  return window.__chunkLoaded === true &&\n" ++
                "    !!(cls && w && cls.prototype.isPrototypeOf(w)) &&\n" ++
                "    w._ctorRan === true &&\n" ++
                "    !!(nested && nested.shadowRoot && String(nested.shadowRoot.innerHTML).length > 0);\n" ++
                "})()",
            )) {
                ready = true;
                break;
            }
            * = usleep(50_000);
        }
        ok = ready;
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const w = document.querySelector('my-mixed-widget');\n" ++
            "  const cls = customElements.get('my-mixed-widget');\n" ++
            "  const sr = w && w.shadowRoot;\n" ++
            "  const nested = sr && sr.querySelector('my-nested-widget');\n" ++
            "  const outerShadow = sr ? String(sr.innerHTML) : '';\n" ++
            "  const nestedShadow = nested && nested.shadowRoot ? String(nested.shadowRoot.innerHTML) : '';\n" ++
            "  return window.__chunkLoaded === true &&\n" ++
            "    !!(cls && w && cls.prototype.isPrototypeOf(w)) &&\n" ++
            "    w._ctorRan === true &&\n" ++
            "    outerShadow.indexOf('<b>pm-42-l10n:x</b>') !== -1 &&\n" ++
            "    nestedShadow === '<i>nested-up</i>';\n" ++
            "})()",
        );
    }
    recordCase(res, "ce-upgrade-pipeline", ok);
}

// ---------------------------------------------------------------------------
// 8. clock-floor-stamp-demo (test/e2e/demo/clock-floor-stamp-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runClockFloorStampDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        const ft = client.send("Page.getFrameTree", "{}") catch null;
        if (s := ft) {
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = client.setContent("<!doctype html><html><body>clock</body></html>");
    }
    if (ok) {
        * = usleep(50_000);
        const r1_res = client.eval(
            "(() => {\n" ++
            "  const internals = Reflect.get(globalThis, Symbol.for('kitesurf.internals'));\n" ++
            "  if (typeof internals !== 'object' || internals === null) return null;\n" ++
            "  const floor = Reflect.get(internals, 'clockFloorMs');\n" ++
            "  if (typeof floor !== 'number') return null;\n" ++
            "  const now = Date.now();\n" ++
            "  if (!(floor > now - 300000 && floor <= now + 5000)) return null;\n" ++
            "  globalThis.__clockFloor1 = floor;\n" ++
            "  return floor;\n" ++
            "})()",
        ) catch null;
        if (s := r1_res) {
            defer client.alloc.free(s);
            if (std.mem.indexOf(u8, s, "\"exceptionDetails\"") != null ||
                std.mem.indexOf(u8, s, "\"value\":null") != null)
            {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    if (ok) {
        * = usleep(300_000);
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const internals = Reflect.get(globalThis, Symbol.for('kitesurf.internals'));\n" ++
            "  if (typeof internals !== 'object' || internals === null) return false;\n" ++
            "  const floor = Reflect.get(internals, 'clockFloorMs');\n" ++
            "  return typeof floor === 'number' && typeof globalThis.__clockFloor1 === 'number' && floor > globalThis.__clockFloor1;\n" ++
            "})()",
        );
    }
    recordCase(res, "clock-floor-stamp-demo", ok);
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
    runAutoNavigateDemo(&client, res);
    runBmpEmojiFonts(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runCanvas2dDrawDemo(&client, res);
    runCanvas2dPaintDemo(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runCanvasAspectRatioHack(&client, res);
    runCanvasDetachedAppend(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runCeUpgradePipeline(&client, res);
    runClockFloorStampDemo(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 51 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
