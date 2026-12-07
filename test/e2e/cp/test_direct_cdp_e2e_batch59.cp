// test/e2e/cp/test_direct_cdp_e2e_batch59.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 59 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 7 demo suites:
//   1. screenshot-demo (test/e2e/demo/screenshot-demo.e2e.test.ts)
//   2. selection-paint-bridge (test/e2e/demo/selection-paint-bridge.e2e.test.ts)
//   3. skip-speculative-raster (test/e2e/demo/skip-speculative-raster.e2e.test.ts)
//   4. text-input-caret-font (test/e2e/demo/text-input-caret-font.e2e.test.ts)
//   5. top-level-await-fetch-probe (test/e2e/demo/top-level-await-fetch-probe.e2e.test.ts)
//   6. unforgeable-location-demo (test/e2e/demo/unforgeable-location-demo.e2e.test.ts)
//   7. webrtc-stub-demo (test/e2e/demo/webrtc-stub-demo.e2e.test.ts)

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
    let pat_buf: [128]u8 = [0; 128];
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

fn extractJsonInt(json: []const u8, key_prefix: []const u8): i64? {
    const idx_opt = std.mem.indexOf(u8, json, key_prefix);
    let idx: usize = 0;
    if (v := idx_opt) {
        idx = v;
    } else {
        return null;
    }
    let i = idx + key_prefix.len;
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

fn extractJsonFloat(json: []const u8, key_prefix: []const u8): f64? {
    const idx_opt = std.mem.indexOf(u8, json, key_prefix);
    let idx: usize = 0;
    if (v := idx_opt) {
        idx = v;
    } else {
        return null;
    }
    let i = idx + key_prefix.len;
    while (i < json.len && (json[i] == ' ' || json[i] == '\t')) : (i += 1) {}
    if (i >= json.len) return null;
    const start = i;
    if (json[i] == '-') i += 1;
    while (i < json.len && ((json[i] >= '0' && json[i] <= '9') || json[i] == '.')) : (i += 1) {}
    if (i == start) return null;
    return std.fmt.parseFloat(f64, json[start..i]) catch return null;
}

fn captureScreenshotPng(client: *DirectCdpClient, alloc: std.mem.Allocator): ([]u8)? {
    const send_fn = DirectCdpClient.send;
    const res = send_fn(client, "Page.captureScreenshot", "{\"format\":\"png\"}") catch return null;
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

fn samplePng(png: DecodedPng, x: u32, y: u32): [3]u8 {
    if (x >= png.width || y >= png.height) {
        const z: u8 = 0;
        const out0: [3]u8 = [z, z, z];
        return out0;
    }
    const idx = (@as(usize, y) * @as(usize, png.width) + @as(usize, x)) * 4;
    const out1: [3]u8 = [png.rgba[idx], png.rgba[idx + 1], png.rgba[idx + 2]];
    return out1;
}

fn nearRgb(c: [3]u8, er: u8, eg: u8, eb: u8): bool {
    const dr: i32 = @as(i32, c[0]) - @as(i32, er);
    const dg: i32 = @as(i32, c[1]) - @as(i32, eg);
    const db: i32 = @as(i32, c[2]) - @as(i32, eb);
    return @abs(dr) <= 20 && @abs(dg) <= 20 && @abs(db) <= 20;
}

fn dispatchMouseClick(client: *DirectCdpClient, x: i32, y: i32): bool {
    const send_fn = DirectCdpClient.send;
    let buf: [256]u8 = [0; 256];
    const down_params = std.fmt.bufPrint(
        &buf,
        "{{\"type\":\"mousePressed\",\"x\":{d},\"y\":{d},\"button\":\"left\",\"clickCount\":1}}",
        .{ x, y },
    ) catch return false;
    const r1 = send_fn(client, "Input.dispatchMouseEvent", down_params) catch return false;
    client.alloc.free(r1);

    const up_params = std.fmt.bufPrint(
        &buf,
        "{{\"type\":\"mouseReleased\",\"x\":{d},\"y\":{d},\"button\":\"left\",\"clickCount\":1}}",
        .{ x, y },
    ) catch return false;
    const r2 = send_fn(client, "Input.dispatchMouseEvent", up_params) catch return false;
    client.alloc.free(r2);
    return true;
}

fn dispatchKeyChar(client: *DirectCdpClient, ch: u8): bool {
    const send_fn = DirectCdpClient.send;
    let down_buf: [128]u8 = [0; 128];
    const down_params = std.fmt.bufPrint(
        &down_buf,
        "{{\"type\":\"keyDown\",\"key\":\"{c}\",\"text\":\"{c}\"}}",
        .{ ch, ch },
    ) catch return false;
    const r1 = send_fn(client, "Input.dispatchKeyEvent", down_params) catch return false;
    client.alloc.free(r1);

    let up_buf: [128]u8 = [0; 128];
    const up_params = std.fmt.bufPrint(
        &up_buf,
        "{{\"type\":\"keyUp\",\"key\":\"{c}\",\"text\":\"{c}\"}}",
        .{ ch, ch },
    ) catch return false;
    const r2 = send_fn(client, "Input.dispatchKeyEvent", up_params) catch return false;
    client.alloc.free(r2);
    return true;
}

// ---------------------------------------------------------------------------
// 1. screenshot-demo (test/e2e/demo/screenshot-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

const SCREENSHOT_DEMO_HTML =
    "<!doctype html>\n" ++
    "<html><head><meta charset=\"utf-8\"><title>scrn-1</title>\n" ++
    "<style>\n" ++
    "  body { margin: 0; padding: 24px; font-family: sans-serif; background: #fafbfc; color: #222; }\n" ++
    "  h1 { color: #c0392b; margin: 0 0 12px 0; font-size: 28px; }\n" ++
    "  .row { display: flex; gap: 12px; margin-top: 16px; }\n" ++
    "  .card { background: #4a90e2; color: white; padding: 12px 16px; border-radius: 6px; flex: 1; }\n" ++
    "  .card.alt { background: #50c878; }\n" ++
    "  .footer { margin-top: 24px; color: #666; font-size: 14px; }\n" ++
    "</style></head>\n" ++
    "<body>\n" ++
    "  <h1>kitesurf screenshots are real</h1>\n" ++
    "  <p>This page is rendered inside workerd via Blitz: stylo for cascade, taffy for layout, vello_cpu for raster, png for encoding.</p>\n" ++
    "  <div class=\"row\">\n" ++
    "    <div class=\"card\">First card</div>\n" ++
    "    <div class=\"card alt\">Second card</div>\n" ++
    "  </div>\n" ++
    "  <p class=\"footer\">Slice scrn-1 — Page.captureScreenshot</p>\n" ++
    "</body></html>";

fn runScreenshotDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(SCREENSHOT_DEMO_HTML);
    }
    if (ok) {
        if (buf := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(buf);
            if (buf.len < 500) {
                ok = false;
            } else {
                const sig: [8]u8 = [0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a];
                let i: usize = 0;
                while (i < 8) : (i += 1) {
                    if (buf[i] != sig[i]) {
                        ok = false;
                        break;
                    }
                }
                if (ok) {
                    const w = readBeU32(buf, 16);
                    const h = readBeU32(buf, 20);
                    if (w != 800 || h != 600) ok = false;
                }
            }
        } else {
            ok = false;
        }
    }
    recordCase(res, "screenshot-demo", ok);
}

// ---------------------------------------------------------------------------
// 2. selection-paint-bridge (test/e2e/demo/selection-paint-bridge.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runSelectionPaintBridge(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<!doctype html><body style=\"font-size:24px\">\n" ++
            "  <p id=\"p1\">The quick brown fox jumps.</p>\n" ++
            "  <p id=\"p2\">Second paragraph <b>with bold</b> text.</p>\n" ++
            "</body>",
        );
    }
    if (!ok) {
        recordCase(res, "selection-paint-bridge", false);
        return;
    }

    const base_opt = captureScreenshotPng(client, client.alloc);
    if (base_opt == null) {
        recordCase(res, "selection-paint-bridge", false);
        return;
    }
    const base = base_opt.?;
    defer client.alloc.free(base);

    // 1. Highlighted selection
    ok = client.evalTrue(
        "(() => {\n" ++
        "  const sel = getSelection();\n" ++
        "  sel.setBaseAndExtent(\n" ++
        "    document.getElementById('p1').firstChild,\n" ++
        "    4,\n" ++
        "    document.getElementById('p2').querySelector('b').firstChild,\n" ++
        "    6\n" ++
        "  );\n" ++
        "  return true;\n" ++
        "})()",
    );
    if (ok) {
        if (highlighted := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(highlighted);
            if (std.mem.eql(u8, base, highlighted)) ok = false;
        } else {
            ok = false;
        }
    }

    // 2. Collapsed selection paints nothing
    if (ok) {
        ok = client.evalTrue(
            "(() => { getSelection().collapse(document.getElementById('p1').firstChild, 2); return true; })()",
        );
    }
    if (ok) {
        if (collapsed := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(collapsed);
            if (!std.mem.eql(u8, base, collapsed)) ok = false;
        } else {
            ok = false;
        }
    }

    // 3. selectAllChildren paints highlight
    if (ok) {
        ok = client.evalTrue(
            "(() => { getSelection().selectAllChildren(document.getElementById('p2')); return true; })()",
        );
    }
    if (ok) {
        if (select_all := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(select_all);
            if (std.mem.eql(u8, base, select_all)) ok = false;
        } else {
            ok = false;
        }
    }

    // 4. removeAllRanges restores base paint
    if (ok) {
        ok = client.evalTrue("(() => { getSelection().removeAllRanges(); return true; })()");
    }
    if (ok) {
        if (cleared := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(cleared);
            if (!std.mem.eql(u8, base, cleared)) ok = false;
        } else {
            ok = false;
        }
    }

    // 5. Backward vs forward element-boundary selection
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  getSelection().setBaseAndExtent(document.getElementById('p2'), 1, document.getElementById('p1'), 0);\n" ++
            "  return true;\n" ++
            "})()",
        );
    }
    let backward_opt: ([]u8)? = null;
    if (ok) {
        backward_opt = captureScreenshotPng(client, client.alloc);
        if (backward_opt == null) ok = false;
    }
    defer if (b := backward_opt) client.alloc.free(b);

    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  getSelection().setBaseAndExtent(document.getElementById('p1'), 0, document.getElementById('p2'), 1);\n" ++
            "  return true;\n" ++
            "})()",
        );
    }
    let forward_opt: ([]u8)? = null;
    if (ok) {
        forward_opt = captureScreenshotPng(client, client.alloc);
        if (forward_opt == null) ok = false;
    }
    defer if (f := forward_opt) client.alloc.free(f);

    if (ok) {
        const backward = backward_opt.?;
        const forward = forward_opt.?;
        if (!std.mem.eql(u8, backward, forward)) ok = false;
        if (std.mem.eql(u8, forward, base)) ok = false;

        // 6. Live Range mutation repaints highlight
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const p1 = document.getElementById('p1');\n" ++
            "  getSelection().getRangeAt(0).setEnd(p1.firstChild, 8);\n" ++
            "  return true;\n" ++
            "})()",
        );
        if (ok) {
            if (shrunk := captureScreenshotPng(client, client.alloc)) {
                defer client.alloc.free(shrunk);
                if (std.mem.eql(u8, shrunk, forward)) ok = false;
            } else {
                ok = false;
            }
        }
    }

    // 7. Clear after live mutation restores base paint
    if (ok) {
        ok = client.evalTrue("(() => { getSelection().removeAllRanges(); return true; })()");
    }
    if (ok) {
        if (cleared2 := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(cleared2);
            if (!std.mem.eql(u8, base, cleared2)) ok = false;
        } else {
            ok = false;
        }
    }

    recordCase(res, "selection-paint-bridge", ok);
}

// ---------------------------------------------------------------------------
// 3. skip-speculative-raster (test/e2e/demo/skip-speculative-raster.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runSkipSpeculativeRaster(client: *DirectCdpClient, res: *SuiteResult) {
    const send_fn = DirectCdpClient.send;
    let ok = true;

    // Sub-test 1: skip_raster = true -> no renderer isolate on pixel-free connection
    let c1 = DirectCdpClient.init(client.alloc) catch {
        recordCase(res, "skip-speculative-raster", false);
        return;
    };
    defer c1.deinit();
    c1.session.skip_raster = true;

    if (!c1.setViewport(800, 600)) ok = false;
    if (ok && !c1.navigate("https://ks.invalid/__fixtures/oopif-host-color-swap.html")) ok = false;

    if (ok) {
        const ft = send_fn(&c1, "Page.getFrameTree", "{}") catch "";
        if (ft.len == 0) {
            ok = false;
        } else {
            defer c1.alloc.free(ft);
            if (std.mem.indexOf(u8, ft, "\"childFrames\":[{") == null) ok = false;
        }
    }

    if (ok) {
        const info = send_fn(&c1, "Kitesurf.getRendererInfo", "{}") catch "";
        if (info.len == 0) {
            ok = false;
        } else {
            defer c1.alloc.free(info);
            if (std.mem.indexOf(u8, info, "\"active\":false") == null) ok = false;
            const fr_opt = extractJsonInt(info, "\"framesRendered\":");
            if (fr := fr_opt) {
                if (fr != 0) ok = false;
            } else {
                ok = false;
            }
        }
    }

    if (ok) {
        * = usleep(1_500_000);
        if (shot := captureScreenshotPng(&c1, c1.alloc)) {
            defer c1.alloc.free(shot);
            if (png := decodePng(c1.alloc, shot)) {
                defer c1.alloc.free(png.rgba);
                const px = samplePng(png, 200, 150);
                if (!nearRgb(px, 0, 255, 0)) ok = false;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    if (ok) {
        const after = send_fn(&c1, "Kitesurf.getRendererInfo", "{}") catch "";
        if (after.len == 0) {
            ok = false;
        } else {
            defer c1.alloc.free(after);
            if (std.mem.indexOf(u8, after, "\"active\":true") == null) ok = false;
        }
    }

    // Sub-test 2: default connection (skip_raster = false) still rasters at load
    if (ok) {
        let c2 = DirectCdpClient.init(client.alloc) catch {
            recordCase(res, "skip-speculative-raster", false);
            return;
        };
        defer c2.deinit();
        c2.session.skip_raster = false;

        if (!c2.setViewport(800, 600)) ok = false;
        if (ok && !c2.navigate("https://ks.invalid/__fixtures/oopif-host-color-swap.html")) ok = false;

        if (ok) {
            const info2 = send_fn(&c2, "Kitesurf.getRendererInfo", "{}") catch "";
            if (info2.len == 0) {
                ok = false;
            } else {
                defer c2.alloc.free(info2);
                if (std.mem.indexOf(u8, info2, "\"active\":true") == null) ok = false;
                const fr2_opt = extractJsonInt(info2, "\"framesRendered\":");
                if (fr2 := fr2_opt) {
                    if (fr2 < 1) ok = false;
                } else {
                    ok = false;
                }
            }
        }
    }

    recordCase(res, "skip-speculative-raster", ok);
}

// ---------------------------------------------------------------------------
// 4. text-input-caret-font (test/e2e/demo/text-input-caret-font.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runTextInputCaretFont(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<!doctype html><style>\n" ++
            "  html, body { margin: 0; background: #ffffff; }\n" ++
            "  #measure, #editor { position: absolute; left: 20px; top: 20px;\n" ++
            "    padding: 0; border: 0; font: 16px/24px monospace; white-space: pre; }\n" ++
            "  #measure { display: inline-block; width: max-content; visibility: hidden; }\n" ++
            "  #editor { width: 400px; height: 40px; color: transparent;\n" ++
            "    caret-color: rgb(255, 0, 0); background: #ffffff; }\n" ++
            "</style><span id=\"measure\">&lt;html&gt; adfasdfasdfas &lt;/html&gt;</span><textarea id=\"editor\"></textarea>",
        );
    }
    if (ok) {
        * = usleep(250_000);
        ok = dispatchMouseClick(client, 40, 35);
    }
    if (ok) {
        const typed = "<html> adfasdfasdfas </html>";
        let i: usize = 0;
        while (i < typed.len) : (i += 1) {
            if (!dispatchKeyChar(client, typed[i])) {
                ok = false;
                break;
            }
        }
    }
    if (ok) {
        * = usleep(150_000);
        const eval_res = client.eval(
            "(() => {\n" ++
            "  const er = document.getElementById('editor').getBoundingClientRect();\n" ++
            "  const mr = document.getElementById('measure').getBoundingClientRect();\n" ++
            "  return { top: er.top, bottom: er.bottom, expected: mr.right };\n" ++
            "})()",
        ) catch "";
        if (eval_res.len == 0) {
            ok = false;
        } else {
            defer client.alloc.free(eval_res);
            const top_opt = extractJsonFloat(eval_res, "\"top\":");
            const bot_opt = extractJsonFloat(eval_res, "\"bottom\":");
            const exp_opt = extractJsonFloat(eval_res, "\"expected\":");
            if (top_opt == null || bot_opt == null || exp_opt == null) {
                ok = false;
            } else {
                const rect_top = top_opt.?;
                const rect_bot = bot_opt.?;
                const expected = exp_opt.?;
                if (shot := captureScreenshotPng(client, client.alloc)) {
                    defer client.alloc.free(shot);
                    if (png := decodePng(client.alloc, shot)) {
                        defer client.alloc.free(png.rgba);
                        const y_start: u32 = if (rect_top > 0.0) @intFromFloat(@floor(rect_top)) else 0;
                        const y_end_raw: u32 = if (rect_bot > 0.0) @intFromFloat(@ceil(rect_bot)) else 0;
                        const y_end: u32 = if (y_end_raw < png.height) y_end_raw else png.height;

                        let found_match = false;
                        let x: u32 = 0;
                        while (x < png.width) : (x += 1) {
                            let red_pixels: u32 = 0;
                            let y: u32 = y_start;
                            while (y < y_end) : (y += 1) {
                                const idx = (@as(usize, y) * @as(usize, png.width) + @as(usize, x)) * 4;
                                const r = png.rgba[idx];
                                const g = png.rgba[idx + 1];
                                const b = png.rgba[idx + 2];
                                if (r > 200 && g < 160 && b < 160) red_pixels += 1;
                            }
                            if (red_pixels >= 12) {
                                if (@abs(@as(f64, @floatFromInt(x)) - expected) <= 2.0) {
                                    found_match = true;
                                    break;
                                }
                            }
                        }
                        if (!found_match) ok = false;
                    } else {
                        ok = false;
                    }
                } else {
                    ok = false;
                }
            }
        }
    }
    recordCase(res, "text-input-caret-font", ok);
}

// ---------------------------------------------------------------------------
// 5. top-level-await-fetch-probe (test/e2e/demo/top-level-await-fetch-probe.e2e.test.ts)
// ---------------------------------------------------------------------------

const TLA_FETCH_HTML =
    "<!doctype html><html><body>\n" ++
    "  <div id=\"control\">control-init</div>\n" ++
    "  <div id=\"offending\">offending-init</div>\n" ++
    "  <script type=\"module\">\n" ++
    "  const el = document.getElementById(\"control\");\n" ++
    "  if (el) el.textContent = \"control-ran\";\n" ++
    "  window.__control_ran = true;\n" ++
    "  </script>\n" ++
    "  <script type=\"module\">\n" ++
    "  window.__offending_started = true;\n" ++
    "  const r = await fetch(\"data:text/plain,hello-from-tla\");\n" ++
    "  const text = await r.text();\n" ++
    "  window.__offending_fetched_text = text;\n" ++
    "  const el = document.getElementById(\"offending\");\n" ++
    "  if (el) el.textContent = \"offending-ran:\" + text;\n" ++
    "  window.__offending_completed = true;\n" ++
    "  </script>\n" ++
    "</body></html>";

fn runTopLevelAwaitFetchProbe(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        const enc_len = std.base64.standard.Encoder.calcSize(TLA_FETCH_HTML.len);
        const prefix = "data:text/html;base64,";
        const url_buf = client.alloc.alloc(u8, prefix.len + enc_len) catch {
            recordCase(res, "top-level-await-fetch-probe", false);
            return;
        };
        defer client.alloc.free(url_buf);
        std.mem.copyForwards(u8, url_buf[0..prefix.len], prefix);
        * = std.base64.standard.Encoder.encode(url_buf[prefix.len..], TLA_FETCH_HTML);
        ok = client.navigate(url_buf);
    }
    if (ok) {
        let polls: u32 = 0;
        while (polls < 100) : (polls += 1) {
            if (client.evalTrue("window.__offending_completed === true")) break;
            * = usleep(50_000);
        }
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const control_ran = window.__control_ran === true;\n" ++
            "  const control_text = document.getElementById('control')?.textContent;\n" ++
            "  const offending_started = window.__offending_started === true;\n" ++
            "  const offending_fetched_text = window.__offending_fetched_text ?? null;\n" ++
            "  const offending_completed = window.__offending_completed === true;\n" ++
            "  const offending_text = document.getElementById('offending')?.textContent;\n" ++
            "  return control_ran === true &&\n" ++
            "    control_text === 'control-ran' &&\n" ++
            "    offending_started === true &&\n" ++
            "    offending_fetched_text === 'hello-from-tla' &&\n" ++
            "    offending_text === 'offending-ran:hello-from-tla' &&\n" ++
            "    offending_completed === true;\n" ++
            "})()",
        );
    }
    recordCase(res, "top-level-await-fetch-probe", ok);
}

// ---------------------------------------------------------------------------
// 6. unforgeable-location-demo (test/e2e/demo/unforgeable-location-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

const UNFORGEABLE_URL =
    "data:text/html;charset=utf-8,%3C!doctype%20html%3E%3Chtml%3E%3Cbody%3E%3Ch1%3EUnforgeable%20test%3C%2Fh1%3E%3C%2Fbody%3E%3C%2Fhtml%3E";

fn runUnforgeableLocationDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.navigate(UNFORGEABLE_URL);
    }
    // 1. window and document.location are own non-configurable accessors
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const inspect = (obj, name) => {\n" ++
            "    const d = Object.getOwnPropertyDescriptor(obj, name);\n" ++
            "    if (!d) return { defined: false };\n" ++
            "    return { defined: true, hasGet: typeof d.get === 'function', configurable: d.configurable };\n" ++
            "  };\n" ++
            "  const wl = inspect(window, 'location');\n" ++
            "  const ww = inspect(window, 'window');\n" ++
            "  const wd = inspect(window, 'document');\n" ++
            "  const wt = inspect(window, 'top');\n" ++
            "  const dl = inspect(document, 'location');\n" ++
            "  return wl.defined && wl.hasGet && wl.configurable === false &&\n" ++
            "    ww.defined && ww.configurable === false &&\n" ++
            "    wd.defined && wd.configurable === false &&\n" ++
            "    wt.defined && wt.configurable === false &&\n" ++
            "    dl.defined && dl.configurable === false;\n" ++
            "})()",
        );
    }
    // 2. window and document.location resist redefinition
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const tryRedefine = (obj, name) => {\n" ++
            "    try {\n" ++
            "      Object.defineProperty(obj, name, { value: { href: 'https://ks.invalid/' }, configurable: true });\n" ++
            "      return false;\n" ++
            "    } catch { return true; }\n" ++
            "  };\n" ++
            "  return tryRedefine(window, 'location') &&\n" ++
            "    tryRedefine(window, 'document') &&\n" ++
            "    tryRedefine(window, 'top') &&\n" ++
            "    tryRedefine(document, 'location');\n" ++
            "})()",
        );
    }
    // 3. location.toString and location.valueOf are own non-configurable properties & resist redefinition
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const ts = Object.getOwnPropertyDescriptor(location, 'toString');\n" ++
            "  const vo = Object.getOwnPropertyDescriptor(location, 'valueOf');\n" ++
            "  const tryRedefine = (name, desc) => {\n" ++
            "    try { Object.defineProperty(location, name, desc); return false; } catch { return true; }\n" ++
            "  };\n" ++
            "  return !!ts && ts.configurable === false &&\n" ++
            "    !!vo && vo.configurable === false &&\n" ++
            "    tryRedefine('toString', { get() {}, set() {}, enumerable: true, configurable: true }) &&\n" ++
            "    tryRedefine('valueOf', { get() {}, enumerable: false, configurable: true });\n" ++
            "})()",
        );
    }
    // 4. window is a Window with own unforgeable members & window.constructor is Window
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const unforgeable = ['window', 'document', 'location', 'top'];\n" ++
            "  for (const id of unforgeable) {\n" ++
            "    if (!(id in window) || (id in Window.prototype)) return false;\n" ++
            "  }\n" ++
            "  const ctor = Object.getOwnPropertyDescriptor(Window.prototype, 'constructor');\n" ++
            "  return typeof Window === 'function' &&\n" ++
            "    window instanceof Window &&\n" ++
            "    !Object.prototype.hasOwnProperty.call(window, 'constructor') &&\n" ++
            "    ctor?.writable === true &&\n" ++
            "    ctor?.enumerable === false &&\n" ++
            "    ctor?.configurable === true &&\n" ++
            "    window.constructor === Window &&\n" ++
            "    ctor?.value === Window;\n" ++
            "})()",
        );
    }
    // 5. every location member is own, non-configurable, and resists redefinition
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const names = ['href','origin','protocol','host','hostname','port','pathname','search','hash','toString','valueOf','assign','replace','reload'];\n" ++
            "  for (const name of names) {\n" ++
            "    const d = Object.getOwnPropertyDescriptor(location, name);\n" ++
            "    let threw = false;\n" ++
            "    try { Object.defineProperty(location, name, { value: 'spoofed', configurable: true }); } catch { threw = true; }\n" ++
            "    if (!d || d.configurable !== false || !threw) return false;\n" ++
            "  }\n" ++
            "  return true;\n" ++
            "})()",
        );
    }
    // 6. location.valueOf, Symbol.toPrimitive, toJSON, String(location)
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const prefix = 'data:text/html;charset=utf-8,';\n" ++
            "  const d = Object.getOwnPropertyDescriptor(location, Symbol.toPrimitive);\n" ++
            "  return location.valueOf === Object.prototype.valueOf &&\n" ++
            "    d?.enumerable === false &&\n" ++
            "    d?.writable === false &&\n" ++
            "    d?.configurable === false &&\n" ++
            "    typeof location.valueOf.call(5) === 'object' &&\n" ++
            "    location.toJSON === undefined &&\n" ++
            "    Object.getOwnPropertyDescriptor(location, 'toJSON') === undefined &&\n" ++
            "    location.hasOwnProperty('toJSON') === false &&\n" ++
            "    location[Symbol.toPrimitive] === undefined &&\n" ++
            "    d !== undefined &&\n" ++
            "    String(location).startsWith(prefix);\n" ++
            "})()",
        );
    }
    // 7. location reads, setters, and methods work on the real URL
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const prefix = 'data:text/html;charset=utf-8,';\n" ++
            "  const href = window.location.href;\n" ++
            "  const docHref = document.location.href;\n" ++
            "  if (!href.startsWith(prefix)) return false;\n" ++
            "  if (docHref !== href) return false;\n" ++
            "  if (window !== window.self) return false;\n" ++
            "  if (window.top !== window) return false;\n" ++
            "  if (document.defaultView !== window) return false;\n" ++
            "  if (typeof location.assign !== 'function' || typeof location.replace !== 'function') return false;\n" ++
            "  window.location = href + '#hash-via-setter';\n" ++
            "  if (window.location.hash !== '#hash-via-setter') return false;\n" ++
            "  const before = document.location.href.split('#')[0];\n" ++
            "  document.location = before + '#via-document';\n" ++
            "  return window.location.hash === '#via-document';\n" ++
            "})()",
        );
    }
    recordCase(res, "unforgeable-location-demo", ok);
}

// ---------------------------------------------------------------------------
// 7. webrtc-stub-demo (test/e2e/demo/webrtc-stub-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runWebrtcStubDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent("<!doctype html><html><body></body></html>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  const g = globalThis;\n" ++
            "  const out = {};\n" ++
            "  out.hasPC = typeof g.RTCPeerConnection === 'function';\n" ++
            "  out.hasDC = typeof g.RTCDataChannel === 'function';\n" ++
            "  out.hasDesc = typeof g.RTCSessionDescription === 'function';\n" ++
            "  out.hasCand = typeof g.RTCIceCandidate === 'function';\n" ++
            "  out.hasErr = typeof g.RTCError === 'function';\n" ++
            "  out.hasMS = typeof g.MediaStream === 'function';\n" ++
            "  out.hasMST = typeof g.MediaStreamTrack === 'function';\n" ++
            "  out.hasWebkitPC = typeof g.webkitRTCPeerConnection === 'function';\n" ++
            "  out.hasErrorEvent = typeof g.RTCErrorEvent === 'function';\n" ++
            "  out.hasIceEvent = typeof g.RTCPeerConnectionIceEvent === 'function';\n" ++
            "  out.hasDataEvent = typeof g.RTCDataChannelEvent === 'function';\n" ++
            "  out.hasTrackEvent = typeof g.RTCTrackEvent === 'function';\n" ++
            "  let pc;\n" ++
            "  try { pc = new g.RTCPeerConnection(); out.ctorOk = true; } catch { out.ctorOk = false; }\n" ++
            "  if (!pc) return false;\n" ++
            "  out.initialConnectionState = pc.connectionState;\n" ++
            "  out.initialIceState = pc.iceConnectionState;\n" ++
            "  out.initialSignalingState = pc.signalingState;\n" ++
            "  let stateChanges = 0;\n" ++
            "  let resolveFailure;\n" ++
            "  const connectionFailed = new Promise((resolve) => { resolveFailure = resolve; });\n" ++
            "  pc.onconnectionstatechange = () => {\n" ++
            "    stateChanges++;\n" ++
            "    if (pc.connectionState === 'failed') resolveFailure();\n" ++
            "  };\n" ++
            "  try { await pc.setRemoteDescription({ type: 'offer', sdp: '' }); out.setRemoteDescOk = true; } catch {}\n" ++
            "  try { const ans = await pc.createAnswer(); out.createAnswerType = ans && ans.type; } catch {}\n" ++
            "  try { await pc.setLocalDescription({ type: 'answer', sdp: '' }); out.setLocalDescOk = true; } catch {}\n" ++
            "  try { await pc.addIceCandidate({ candidate: '' }); out.addIceOk = true; } catch {}\n" ++
            "  try {\n" ++
            "    const stats = await pc.getStats();\n" ++
            "    out.statsMapLike = typeof stats?.forEach === 'function' && typeof stats?.get === 'function';\n" ++
            "  } catch {}\n" ++
            "  const track = new g.MediaStreamTrack('video');\n" ++
            "  const stream = new g.MediaStream([track]);\n" ++
            "  const sender = pc.addTrack(track, stream);\n" ++
            "  out.senderHasReplaceTrack = !!(sender && typeof sender.replaceTrack === 'function');\n" ++
            "  let dcOpened = false;\n" ++
            "  let resolveChannelOpen;\n" ++
            "  const channelOpened = new Promise((resolve) => { resolveChannelOpen = resolve; });\n" ++
            "  const dc = pc.createDataChannel('test');\n" ++
            "  out.dcLabel = dc.label;\n" ++
            "  out.dcInitialReadyState = dc.readyState;\n" ++
            "  dc.onopen = () => { dcOpened = true; resolveChannelOpen(); };\n" ++
            "  await Promise.all([connectionFailed, channelOpened]);\n" ++
            "  out.dcOpenedAfterTick = dcOpened;\n" ++
            "  out.dcReadyStateAfterTick = dc.readyState;\n" ++
            "  out.connectionStateAfterTick = pc.connectionState;\n" ++
            "  out.stateChangesAfterTick = stateChanges;\n" ++
            "  out.finalIceState = pc.iceConnectionState;\n" ++
            "  pc.close();\n" ++
            "  out.afterCloseConnectionState = pc.connectionState;\n" ++
            "  out.afterCloseSignalingState = pc.signalingState;\n" ++
            "  const stream2 = new g.MediaStream([new g.MediaStreamTrack('audio'), new g.MediaStreamTrack('video')]);\n" ++
            "  out.streamTracks = stream2.getTracks().length;\n" ++
            "  out.audioTracks = stream2.getAudioTracks().length;\n" ++
            "  out.videoTracks = stream2.getVideoTracks().length;\n" ++
            "  out.cloneTracks = stream2.clone().getTracks().length;\n" ++
            "  const t = new g.MediaStreamTrack('video');\n" ++
            "  let trackEnded = false;\n" ++
            "  t.onended = () => { trackEnded = true; };\n" ++
            "  t.stop();\n" ++
            "  out.trackEndedReadyState = t.readyState;\n" ++
            "  out.trackEndedFired = trackEnded;\n" ++
            "  const mediaDevices = g.navigator.mediaDevices;\n" ++
            "  out.hasMediaDevices = !!(g.navigator && mediaDevices);\n" ++
            "  out.hasGUM = typeof mediaDevices.getUserMedia === 'function';\n" ++
            "  try { await mediaDevices.getUserMedia({ video: true }); } catch (e) { out.gumRejectedName = e && e.name; }\n" ++
            "  try { const devices = await mediaDevices.enumerateDevices(); out.enumDevicesIsArray = Array.isArray(devices) && devices.length === 0; } catch {}\n" ++
            "  const desc = new g.RTCSessionDescription({ type: 'offer', sdp: 'v=0' });\n" ++
            "  out.descType = desc.type;\n" ++
            "  out.descSdp = desc.sdp;\n" ++
            "  out.descJson = JSON.stringify(desc);\n" ++
            "  const cand = new g.RTCIceCandidate({ candidate: 'candidate:1 1 UDP 1 1.1.1.1 1 typ host' });\n" ++
            "  out.candidate = cand.candidate;\n" ++
            "  return out.hasPC && out.hasDC && out.hasDesc && out.hasCand && out.hasErr &&\n" ++
            "    out.hasMS && out.hasMST && out.hasWebkitPC && out.hasErrorEvent &&\n" ++
            "    out.hasIceEvent && out.hasDataEvent && out.hasTrackEvent && out.ctorOk &&\n" ++
            "    out.initialConnectionState === 'new' && out.initialIceState === 'new' &&\n" ++
            "    out.initialSignalingState === 'stable' && out.setRemoteDescOk === true &&\n" ++
            "    out.createAnswerType === 'answer' && out.setLocalDescOk === true &&\n" ++
            "    out.addIceOk === true && out.statsMapLike === true && out.senderHasReplaceTrack === true &&\n" ++
            "    out.dcLabel === 'test' && out.dcInitialReadyState === 'connecting' &&\n" ++
            "    out.dcOpenedAfterTick === true && out.dcReadyStateAfterTick === 'open' &&\n" ++
            "    out.connectionStateAfterTick === 'failed' && out.stateChangesAfterTick >= 1 &&\n" ++
            "    out.finalIceState === 'failed' && out.afterCloseConnectionState === 'closed' &&\n" ++
            "    out.afterCloseSignalingState === 'closed' && out.streamTracks === 2 &&\n" ++
            "    out.audioTracks === 1 && out.videoTracks === 1 && out.cloneTracks === 2 &&\n" ++
            "    out.trackEndedReadyState === 'ended' && out.trackEndedFired === true &&\n" ++
            "    out.hasMediaDevices && out.hasGUM && out.gumRejectedName === 'NotAllowedError' &&\n" ++
            "    out.enumDevicesIsArray === true && out.descType === 'offer' && out.descSdp === 'v=0' &&\n" ++
            "    /\"type\":\"offer\"/.test(out.descJson) && typeof out.candidate === 'string' && out.candidate.length > 0;\n" ++
            "})()",
        );
    }
    recordCase(res, "webrtc-stub-demo", ok);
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
    runScreenshotDemo(&client, res);
    runSelectionPaintBridge(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runSkipSpeculativeRaster(&client, res);
    runTextInputCaretFont(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runTopLevelAwaitFetchProbe(&client, res);
    runUnforgeableLocationDemo(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 1;
        return;
    };
    defer client.deinit();
    runWebrtcStubDemo(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 59 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 7) {
        std.process.exit(1);
    }
}
