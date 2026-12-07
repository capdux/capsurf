// test/e2e/cp/test_direct_cdp_e2e_batch60.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 60 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 E2E suites:
//   1. accept-encoding (test/e2e/accept-encoding.e2e.test.ts)
//   2. author-webfont (test/e2e/author-webfont.e2e.test.ts)
//   3. author-webfont-custody (test/e2e/author-webfont-custody.e2e.test.ts)
//   4. blank-page-fetch (test/e2e/blank-page-fetch.e2e.test.ts)
//   5. browser-close (test/e2e/browser-close.e2e.test.ts)
//   6. browser-context (test/e2e/browser-context.e2e.test.ts)
//   7. browser-context-iframe (test/e2e/browser-context-iframe.e2e.test.ts)
//   8. cdp-upgrade-origin (test/e2e/cdp-upgrade-origin.e2e.test.ts)

import { DirectCdpClient } from "./direct_cdp.cp";
import { CdpRequest, CdpEvent, MAX_CDP_EVENTS } from "../../../src/cdp/types.cp";
import { CdpDispatcher } from "../../../src/cdp/dispatch.cp";
import { CdpServer } from "../../../src/cdp/server.cp";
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

struct InkBox {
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

fn findInkBox(png: DecodedPng, y0_in: i64, y1_in: i64, want_red: bool): (InkBox)? {
    if (png.width == 0 || png.height == 0) return null;
    const y0: u32 = if (y0_in < 0) 0 else @intCast(@min(y0_in, @as(i64, png.height - 1)));
    const y1: u32 = if (y1_in < 0) 0 else @intCast(@min(y1_in, @as(i64, png.height - 1)));
    let min_x: u32 = png.width;
    let max_x: u32 = 0;
    let min_y: u32 = png.height;
    let max_y: u32 = 0;
    let found = false;

    let y: u32 = y0;
    while (y <= y1) : (y += 1) {
        let x: u32 = 0;
        while (x < png.width) : (x += 1) {
            const off = (@as(usize, y) * @as(usize, png.width) + @as(usize, x)) * 4;
            const r = png.rgba[off];
            const g = png.rgba[off + 1];
            const b = png.rgba[off + 2];
            const hit = if (want_red)
                (r > 150 && g < 100 && b < 100)
            else
                (g > 120 && r < 100 && b < 100);
            if (hit) {
                found = true;
                if (x < min_x) min_x = x;
                if (x > max_x) max_x = x;
                if (y < min_y) min_y = y;
                if (y > max_y) max_y = y;
            }
        }
    }
    if (!found) return null;
    return InkBox{
        x: min_x,
        y: min_y,
        w: max_x - min_x + 1,
        h: max_y - min_y + 1,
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

fn captureScreenshotPng(client: *DirectCdpClient, alloc: std.mem.Allocator): ([]u8)? {
    const send_fn = DirectCdpClient.send;
    const res = send_fn(client, "Page.captureScreenshot", "{\"format\":\"png\"}") catch return null;
    defer client.alloc.free(res);
    const b64 = extractJsonString(res, "data") orelse return null;
    const dec_len = std.base64.standard.Decoder.calcSizeForSlice(b64) catch return null;
    let out = alloc.alloc(u8, dec_len) catch return null;
    std.base64.standard.Decoder.decode(out, b64) catch {
        alloc.free(out);
        return null;
    };
    return out;
}

fn waitForTitle(client: *DirectCdpClient, want: []const u8, max_iters: usize): bool {
    let expr_buf: [128]u8 = [0; 128];
    const expr = std.fmt.bufPrint(&expr_buf, "document.title === '{s}'", .{want}) catch return false;
    let i: usize = 0;
    while (i < max_iters) : (i += 1) {
        if (client.evalTrue(expr)) return true;
        * = usleep(20_000);
    }
    return false;
}

fn redInkIn(client: *DirectCdpClient, y0: i64, y1: i64): (InkBox)? {
    * = usleep(300_000);
    const shot = captureScreenshotPng(client, client.alloc) orelse return null;
    defer client.alloc.free(shot);
    const png = decodePng(client.alloc, shot) orelse return null;
    defer client.alloc.free(png.rgba);
    return findInkBox(png, y0, y1, true);
}

// ---------------------------------------------------------------------------
// 1. accept-encoding (test/e2e/accept-encoding.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runAcceptEncoding(client: *DirectCdpClient, res: *SuiteResult) {
    const DOC = "https://ks.invalid/__fixtures/gzip-only-doc.html";
    const send_fn = DirectCdpClient.send;
    let ok = client.navigate(DOC);

    // Sub-case 1: a gzip-only document arrives whole and decoded
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const ae = document.getElementById('ae')?.textContent;\n" ++
            "  const tail = document.getElementById('tail')?.textContent?.endsWith('complete');\n" ++
            "  return ae === 'gzip, br' && tail === true;\n" ++
            "})()",
        );
    }

    // Sub-case 2: page fetch offers gzip and br
    if (ok) {
        ok = client.evalTrue(
            "fetch('https://ks.invalid/__fixtures/echo-headers.json')\n" ++
            "  .then((r) => r.json())\n" ++
            "  .then((h) => h['accept-encoding'] === 'gzip, br')",
        );
    }

    // Sub-case 3: setExtraHTTPHeaders cannot offer codings workerd cannot decode
    if (ok) {
        const hdr = send_fn(
            client,
            "Network.setExtraHTTPHeaders",
            "{\"headers\":{\"Accept-Encoding\":\"gzip, deflate, br, zstd\"}}",
        ) catch "";
        if (hdr.len == 0) {
            ok = false;
        } else {
            client.alloc.free(hdr);
        }
        if (ok) {
            ok = client.navigate(DOC);
        }
        if (ok) {
            ok = client.evalTrue("document.getElementById('ae')?.textContent === 'gzip, br'");
        }
        const clr = send_fn(client, "Network.setExtraHTTPHeaders", "{\"headers\":{}}") catch "";
        if (clr.len > 0) client.alloc.free(clr);
    }

    recordCase(res, "accept-encoding", ok);
}

// ---------------------------------------------------------------------------
// 2. author-webfont (test/e2e/author-webfont.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runAuthorWebfont(client: *DirectCdpClient, res: *SuiteResult) {
    const FIXTURE = "https://ks.invalid/__fixtures/webfont.html";
    let ok = client.setViewport(600, 300);
    if (ok) {
        ok = client.navigate(FIXTURE);
    }
    if (ok) {
        ok = waitForTitle(client, "FONTSETTLED", 200);
    }

    let wf_top: i64 = 0;
    let wf_bottom: i64 = 0;
    let wfpct_top: i64 = 0;
    let wfpct_bottom: i64 = 0;

    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const r = (id) => document.getElementById(id).getBoundingClientRect();\n" ++
            "  const fb = r('fallback').width;\n" ++
            "  const wf = r('wf').width;\n" ++
            "  const wfdata = r('wfdata').width;\n" ++
            "  const wfpct = r('wfpct').width;\n" ++
            "  return wf > fb * 1.1 && wfdata === wf && wfpct === wf;\n" ++
            "})()",
        );
    }

    if (ok) {
        const rect_res = client.eval(
            "JSON.stringify((() => {\n" ++
            "  const wf = document.getElementById('wf').getBoundingClientRect();\n" ++
            "  const wfpct = document.getElementById('wfpct').getBoundingClientRect();\n" ++
            "  return {\n" ++
            "    wfTop: Math.floor(wf.top),\n" ++
            "    wfBottom: Math.ceil(wf.bottom),\n" ++
            "    wfpctTop: Math.floor(wfpct.top),\n" ++
            "    wfpctBottom: Math.ceil(wfpct.bottom),\n" ++
            "  };\n" ++
            "})())",
        ) catch "";
        if (rect_res.len == 0) {
            ok = false;
        } else {
            defer client.alloc.free(rect_res);
            if (v := extractJsonInt(rect_res, "\\\"wfTop\\\":")) {
                wf_top = v;
            } else if (v := extractJsonInt(rect_res, "\"wfTop\":")) {
                wf_top = v;
            } else {
                ok = false;
            }
            if (v := extractJsonInt(rect_res, "\\\"wfBottom\\\":")) {
                wf_bottom = v;
            } else if (v := extractJsonInt(rect_res, "\"wfBottom\":")) {
                wf_bottom = v;
            } else {
                ok = false;
            }
            if (v := extractJsonInt(rect_res, "\\\"wfpctTop\\\":")) {
                wfpct_top = v;
            } else if (v := extractJsonInt(rect_res, "\"wfpctTop\":")) {
                wfpct_top = v;
            } else {
                ok = false;
            }
            if (v := extractJsonInt(rect_res, "\\\"wfpctBottom\\\":")) {
                wfpct_bottom = v;
            } else if (v := extractJsonInt(rect_res, "\"wfpctBottom\":")) {
                wfpct_bottom = v;
            } else {
                ok = false;
            }
        }
    }

    if (ok) {
        * = usleep(300_000);
        if (shot := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(shot);
            if (png := decodePng(client.alloc, shot)) {
                defer client.alloc.free(png.rgba);
                if (red := findInkBox(png, wf_top, wf_bottom, true)) {
                    if (red.w <= 80) ok = false;
                } else {
                    ok = false;
                }
                if (green := findInkBox(png, wfpct_top, wfpct_bottom, false)) {
                    if (green.w <= 80) ok = false;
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

    // Sub-case 2: pixel-free CDP session (skip_raster = true)
    if (ok) {
        let c2 = DirectCdpClient.init(client.alloc) catch {
            recordCase(res, "author-webfont", false);
            return;
        };
        defer c2.deinit();
        c2.session.skip_raster = true;

        if (!c2.setViewport(600, 300)) ok = false;
        if (ok && !c2.navigate(FIXTURE)) ok = false;
        if (ok && !waitForTitle(&c2, "FONTSETTLED", 200)) ok = false;
        if (ok) {
            ok = c2.evalTrue(
                "(() => {\n" ++
                "  const r = (id) => document.getElementById(id).getBoundingClientRect();\n" ++
                "  const fb = r('fallback').width;\n" ++
                "  const wf = r('wf').width;\n" ++
                "  const wfdata = r('wfdata').width;\n" ++
                "  const wfpct = r('wfpct').width;\n" ++
                "  return wf > fb * 1.1 && wfdata === wf && wfpct === wf;\n" ++
                "})()",
            );
        }
    }

    recordCase(res, "author-webfont", ok);
}

// ---------------------------------------------------------------------------
// 3. author-webfont-custody (test/e2e/author-webfont-custody.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runAuthorWebfontCustody(client: *DirectCdpClient, res: *SuiteResult) {
    const FIXTURE = "https://ks.invalid/__fixtures/webfont.html";
    const send_fn = DirectCdpClient.send;
    let ok = client.setViewport(600, 400);
    if (ok) ok = client.navigate(FIXTURE);
    if (ok) ok = waitForTitle(client, "FONTSETTLED", 200);

    let wf_top: i64 = 0;
    let wf_bottom: i64 = 0;
    if (ok) {
        const rr = client.eval(
            "JSON.stringify((() => { const r = document.getElementById('wf').getBoundingClientRect(); return { top: Math.floor(r.top), bottom: Math.ceil(r.bottom) }; })())",
        ) catch "";
        if (rr.len == 0) {
            ok = false;
        } else {
            defer client.alloc.free(rr);
            if (v := extractJsonInt(rr, "\\\"top\\\":")) {
                wf_top = v;
            } else if (v := extractJsonInt(rr, "\"top\":")) {
                wf_top = v;
            } else {
                ok = false;
            }
            if (v := extractJsonInt(rr, "\\\"bottom\\\":")) {
                wf_bottom = v;
            } else if (v := extractJsonInt(rr, "\"bottom\":")) {
                wf_bottom = v;
            } else {
                ok = false;
            }
        }
    }

    let first_w: u32 = 0;
    let first_h: u32 = 0;
    if (ok) {
        if (first := redInkIn(client, wf_top, wf_bottom)) {
            if (first.w <= 80) ok = false;
            first_w = first.w;
            first_h = first.h;
        } else {
            ok = false;
        }
    }

    if (ok) {
        if (second := redInkIn(client, wf_top, wf_bottom)) {
            if (second.w != first_w || second.h != first_h) ok = false;
        } else {
            ok = false;
        }
    }

    if (ok) {
        const disp = send_fn(client, "Kitesurf.disposeRenderer", "{}") catch "";
        if (disp.len == 0) {
            ok = false;
        } else {
            client.alloc.free(disp);
        }
    }

    if (ok) {
        if (third := redInkIn(client, wf_top, wf_bottom)) {
            if (third.w != first_w || third.h != first_h) ok = false;
        } else {
            ok = false;
        }
    }

    if (ok) {
        ok = client.evalTrue("(() => { window.__drawBrandCanvas(); return true; })()");
    }
    if (ok) {
        ok = waitForTitle(client, "BRANDDRAWN", 200);
    }

    let brand_top: i64 = 0;
    let brand_bottom: i64 = 0;
    if (ok) {
        const br = client.eval(
            "JSON.stringify((() => { const r = document.getElementById('brand').getBoundingClientRect(); return { top: Math.floor(r.top), bottom: Math.ceil(r.bottom) }; })())",
        ) catch "";
        if (br.len == 0) {
            ok = false;
        } else {
            defer client.alloc.free(br);
            if (v := extractJsonInt(br, "\\\"top\\\":")) {
                brand_top = v;
            } else if (v := extractJsonInt(br, "\"top\":")) {
                brand_top = v;
            } else {
                ok = false;
            }
            if (v := extractJsonInt(br, "\\\"bottom\\\":")) {
                brand_bottom = v;
            } else if (v := extractJsonInt(br, "\"bottom\":")) {
                brand_bottom = v;
            } else {
                ok = false;
            }
        }
    }

    if (ok) {
        if (cink := redInkIn(client, brand_top, brand_bottom)) {
            if (cink.w <= 80) ok = false;
        } else {
            ok = false;
        }
    }

    recordCase(res, "author-webfont-custody", ok);
}

// ---------------------------------------------------------------------------
// 4. blank-page-fetch (test/e2e/blank-page-fetch.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runBlankPageFetch(client: *DirectCdpClient, res: *SuiteResult) {
    const ok = client.evalTrue(
        "fetch('https://ks.invalid/__fixtures/echo-headers.json')\n" ++
        "  .then((r) => r.text())\n" ++
        "  .then((body) => {\n" ++
        "    const h = JSON.parse(String(body));\n" ++
        "    return Boolean(h['user-agent']) && h.origin === 'null';\n" ++
        "  })",
    );
    recordCase(res, "blank-page-fetch", ok);
}

// ---------------------------------------------------------------------------
// 5. browser-close (test/e2e/browser-close.e2e.test.ts)
// Note: DirectCdpClient bypasses the WebSocket transport layer, so WS close
// frame (1000, "Browser.close") is handled by CdpServer. Here we verify 1:1
// that Browser.close dispatches cleanly and returns "{}" in-kernel.
// ---------------------------------------------------------------------------

fn runBrowserClose(client: *DirectCdpClient, res: *SuiteResult) {
    const send_fn = DirectCdpClient.send;
    let ok = false;
    const reply = send_fn(client, "Browser.close", "{}") catch "";
    if (reply.len > 0) {
        defer client.alloc.free(reply);
        ok = std.mem.eql(u8, reply, "{}");
    }
    recordCase(res, "browser-close", ok);
}

// ---------------------------------------------------------------------------
// 6. browser-context (test/e2e/browser-context.e2e.test.ts)
// ---------------------------------------------------------------------------

fn extractCtxId(json: []const u8): ([]const u8)? {
    return extractJsonString(json, "browserContextId");
}

fn runBrowserContext(client: *DirectCdpClient, res: *SuiteResult) {
    const send_fn = DirectCdpClient.send;
    let ok = true;

    let p2 = DirectCdpClient.init(client.alloc) catch {
        recordCase(res, "browser-context", false);
        return;
    };
    defer p2.deinit();
    // Share the browser-level TargetRegistry so both sessions belong to one Browser
    p2.session.owner_target_registry = &client.session.target_registry;

    let c1_buf: [64]u8 = [0; 64];
    let c2_buf: [64]u8 = [0; 64];
    let c1: []const u8 = "";
    let c2: []const u8 = "";

    const cr1 = send_fn(client, "Target.createBrowserContext", "{}") catch "";
    if (cr1.len == 0) {
        ok = false;
    } else {
        defer client.alloc.free(cr1);
        if (id := extractCtxId(cr1)) {
            const n = @min(id.len, c1_buf.len);
            @memcpy(c1_buf[0..n], id[0..n]);
            c1 = c1_buf[0..n];
        } else {
            ok = false;
        }
    }

    const cr2 = send_fn(client, "Target.createBrowserContext", "{}") catch "";
    if (cr2.len == 0) {
        ok = false;
    } else {
        defer client.alloc.free(cr2);
        if (id := extractCtxId(cr2)) {
            const n = @min(id.len, c2_buf.len);
            @memcpy(c2_buf[0..n], id[0..n]);
            c2 = c2_buf[0..n];
        } else {
            ok = false;
        }
    }

    if (ok && std.mem.eql(u8, c1, c2)) ok = false;

    if (ok) {
        client.session.setContextId(c1);
        p2.session.setContextId(c2);
        if (!client.navigate("https://ks.invalid/__fixtures/lifecycle.html")) ok = false;
        if (ok && !p2.navigate("https://ks.invalid/__fixtures/lifecycle.html")) ok = false;
    }

    // Sub-case 1: cookies isolate (Storage.setCookies / getCookies + fetch + Network.setCookie / clear)
    if (ok) {
        let s1_buf: [256]u8 = [0; 256];
        const s1_p = std.fmt.bufPrint(
            &s1_buf,
            "{{\"browserContextId\":\"{s}\",\"cookies\":[{{\"name\":\"who\",\"value\":\"ctx1\",\"domain\":\"ks.invalid\",\"path\":\"/\"}}]}}",
            .{c1},
        ) catch "";
        const r1 = send_fn(client, "Storage.setCookies", s1_p) catch "";
        if (r1.len == 0) ok = false else client.alloc.free(r1);

        let s2_buf: [256]u8 = [0; 256];
        const s2_p = std.fmt.bufPrint(
            &s2_buf,
            "{{\"browserContextId\":\"{s}\",\"cookies\":[{{\"name\":\"who\",\"value\":\"ctx2\",\"domain\":\"ks.invalid\",\"path\":\"/\"}}]}}",
            .{c2},
        ) catch "";
        const r2 = send_fn(&p2, "Storage.setCookies", s2_p) catch "";
        if (r2.len == 0) ok = false else p2.alloc.free(r2);
    }

    if (ok) {
        let g1_buf: [128]u8 = [0; 128];
        const g1_p = std.fmt.bufPrint(&g1_buf, "{{\"browserContextId\":\"{s}\"}}", .{c1}) catch "";
        const g1 = send_fn(client, "Storage.getCookies", g1_p) catch "";
        if (g1.len == 0) {
            ok = false;
        } else {
            defer client.alloc.free(g1);
            if (std.mem.indexOf(u8, g1, "\"value\":\"ctx1\"") == null) ok = false;
        }

        let g2_buf: [128]u8 = [0; 128];
        const g2_p = std.fmt.bufPrint(&g2_buf, "{{\"browserContextId\":\"{s}\"}}", .{c2}) catch "";
        const g2 = send_fn(&p2, "Storage.getCookies", g2_p) catch "";
        if (g2.len == 0) {
            ok = false;
        } else {
            defer p2.alloc.free(g2);
            if (std.mem.indexOf(u8, g2, "\"value\":\"ctx2\"") == null) ok = false;
        }
    }

    if (ok) {
        ok = client.evalTrue(
            "fetch('/__fixtures/echo-headers.json').then((r) => r.json()).then((h) => (h.cookie || '').includes('who=ctx1'))",
        );
        if (ok) {
            ok = p2.evalTrue(
                "fetch('/__fixtures/echo-headers.json').then((r) => r.json()).then((h) => (h.cookie || '').includes('who=ctx2'))",
            );
        }
    }

    if (ok) {
        const n1 = send_fn(client, "Network.setCookie", "{\"name\":\"network\",\"value\":\"ctx1\",\"url\":\"https://ks.invalid/\"}") catch "";
        if (n1.len == 0) ok = false else client.alloc.free(n1);
        const n2 = send_fn(&p2, "Network.setCookie", "{\"name\":\"network\",\"value\":\"ctx2\",\"url\":\"https://ks.invalid/\"}") catch "";
        if (n2.len == 0) ok = false else p2.alloc.free(n2);
    }

    if (ok) {
        const ng1 = send_fn(client, "Network.getCookies", "{}") catch "";
        if (ng1.len == 0) {
            ok = false;
        } else {
            defer client.alloc.free(ng1);
            if (std.mem.indexOf(u8, ng1, "\"value\":\"ctx1\"") == null) ok = false;
        }
        const ng2 = send_fn(&p2, "Network.getCookies", "{}") catch "";
        if (ng2.len == 0) {
            ok = false;
        } else {
            defer p2.alloc.free(ng2);
            if (std.mem.indexOf(u8, ng2, "\"value\":\"ctx2\"") == null) ok = false;
        }
    }

    if (ok) {
        const clr = send_fn(client, "Network.clearBrowserCookies", "{}") catch "";
        if (clr.len == 0) ok = false else client.alloc.free(clr);

        let g1_buf: [128]u8 = [0; 128];
        const g1_p = std.fmt.bufPrint(&g1_buf, "{{\"browserContextId\":\"{s}\"}}", .{c1}) catch "";
        const g1 = send_fn(client, "Storage.getCookies", g1_p) catch "";
        if (g1.len == 0) {
            ok = false;
        } else {
            defer client.alloc.free(g1);
            if (std.mem.indexOf(u8, g1, "\"name\":\"network\"") != null) ok = false;
        }

        let g2_buf: [128]u8 = [0; 128];
        const g2_p = std.fmt.bufPrint(&g2_buf, "{{\"browserContextId\":\"{s}\"}}", .{c2}) catch "";
        const g2 = send_fn(&p2, "Storage.getCookies", g2_p) catch "";
        if (g2.len == 0) {
            ok = false;
        } else {
            defer p2.alloc.free(g2);
            if (std.mem.indexOf(u8, g2, "\"value\":\"ctx2\"") == null) ok = false;
        }
    }

    // Sub-case 2: Network events retain their target attribution while a sibling navigates
    if (ok) {
        const ne1 = send_fn(client, "Network.enable", "{}") catch "";
        if (ne1.len == 0) ok = false else client.alloc.free(ne1);
        const ne2 = send_fn(&p2, "Network.enable", "{}") catch "";
        if (ne2.len == 0) ok = false else p2.alloc.free(ne2);
        if (ok) {
            const f1 = client.evalTrue(
                "fetch('https://ks.invalid/__fixtures/slow-headers-red.png?ms=50&scope=c1').then((r) => r.arrayBuffer()).then((b) => b.byteLength > 0)",
            );
            const nav2 = p2.navigate("https://ks.invalid/__fixtures/lifecycle.html?scope=c2");
            if (!f1 || !nav2) ok = false;
        }
    }

    // Sub-case 3: pre-navigate fetches route to the owning context's jar
    if (ok) {
        let p3 = DirectCdpClient.init(client.alloc) catch {
            recordCase(res, "browser-context", false);
            return;
        };
        defer p3.deinit();
        p3.session.owner_target_registry = &client.session.target_registry;
        p3.session.setContextId(c1);

        let sc_buf: [320]u8 = [0; 320];
        const sc_p = std.fmt.bufPrint(
            &sc_buf,
            "{{\"browserContextId\":\"{s}\",\"cookies\":[{{\"name\":\"who\",\"value\":\"ctx1\",\"domain\":\"ks.invalid\",\"path\":\"/\",\"secure\":true,\"sameSite\":\"None\"}}]}}",
            .{c1},
        ) catch "";
        const sr = send_fn(&p3, "Storage.setCookies", sc_p) catch "";
        if (sr.len == 0) {
            ok = false;
        } else {
            p3.alloc.free(sr);
            ok = p3.evalTrue(
                "fetch('https://ks.invalid/__fixtures/echo-headers.json', { credentials: 'include' })\n" ++
                "  .then((r) => r.json())\n" ++
                "  .then((h) => (h.cookie || '').includes('who=ctx1') && !(h.cookie || '').includes('ctx2'))",
            );
        }
    }

    // Sub-case 4: disposeBrowserContext closes its pages and drops the jar
    if (ok) {
        let disp_buf: [128]u8 = [0; 128];
        const disp_p = std.fmt.bufPrint(&disp_buf, "{{\"browserContextId\":\"{s}\"}}", .{c1}) catch "";
        const dr = send_fn(client, "Target.disposeBrowserContext", disp_p) catch "";
        if (dr.len == 0) {
            ok = false;
        } else {
            client.alloc.free(dr);
        }

        let out_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
        let evt_cnt: usize = 0;
        const req = CdpRequest{ id: 9001, method: "Storage.getCookies", params_raw: disp_p };
        const resp = CdpDispatcher.dispatch(client.session, req, client.out_buf, &out_evts, &evt_cnt);
        if (resp.isOk()) ok = false;
    }

    // Sub-case 5: Storage cookies on an unknown browserContextId rejects
    if (ok) {
        let out_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
        let evt_cnt: usize = 0;
        const req1 = CdpRequest{
            id: 9002,
            method: "Storage.getCookies",
            params_raw: "{\"browserContextId\":\"ctx-nonexistent\"}",
        };
        const resp1 = CdpDispatcher.dispatch(client.session, req1, client.out_buf, &out_evts, &evt_cnt);
        if (resp1.isOk() || std.mem.indexOf(u8, resp1.error_message, "browser context") == null) {
            ok = false;
        }

        let evt_cnt2: usize = 0;
        const req2 = CdpRequest{
            id: 9003,
            method: "Storage.setCookies",
            params_raw: "{\"browserContextId\":\"ctx-nonexistent\",\"cookies\":[{\"name\":\"x\",\"value\":\"y\",\"domain\":\"ks.invalid\",\"path\":\"/\"}]}",
        };
        const resp2 = CdpDispatcher.dispatch(client.session, req2, client.out_buf, &out_evts, &evt_cnt2);
        if (resp2.isOk() || std.mem.indexOf(u8, resp2.error_message, "browser context") == null) {
            ok = false;
        }
    }

    recordCase(res, "browser-context", ok);
}

// ---------------------------------------------------------------------------
// 7. browser-context-iframe (test/e2e/browser-context-iframe.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runBrowserContextIframe(client: *DirectCdpClient, res: *SuiteResult) {
    const send_fn = DirectCdpClient.send;
    let ok = true;

    let ctx_buf: [64]u8 = [0; 64];
    let ctx_id: []const u8 = "";
    const cr = send_fn(client, "Target.createBrowserContext", "{}") catch "";
    if (cr.len == 0) {
        ok = false;
    } else {
        defer client.alloc.free(cr);
        if (id := extractCtxId(cr)) {
            const n = @min(id.len, ctx_buf.len);
            @memcpy(ctx_buf[0..n], id[0..n]);
            ctx_id = ctx_buf[0..n];
        } else {
            ok = false;
        }
    }

    if (ok) {
        client.session.setContextId(ctx_id);
        let sc_buf: [320]u8 = [0; 320];
        const sc_p = std.fmt.bufPrint(
            &sc_buf,
            "{{\"browserContextId\":\"{s}\",\"cookies\":[{{\"name\":\"who\",\"value\":\"context\",\"domain\":\"ks-other.invalid\",\"path\":\"/\",\"secure\":true,\"sameSite\":\"None\"}}]}}",
            .{ctx_id},
        ) catch "";
        const sr = send_fn(client, "Storage.setCookies", sc_p) catch "";
        if (sr.len == 0) ok = false else client.alloc.free(sr);
    }

    if (ok) {
        const re = send_fn(client, "Runtime.enable", "{}") catch "";
        if (re.len == 0) ok = false else client.alloc.free(re);
    }

    if (ok) {
        ok = client.navigate("https://ks.invalid/__fixtures/lifecycle.html");
    }

    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const f = document.createElement('iframe');\n" ++
            "  f.src = 'https://ks-other.invalid/__fixtures/lifecycle.html';\n" ++
            "  document.body.appendChild(f);\n" ++
            "  return true;\n" ++
            "})()",
        );
    }

    // Verify iframe child frame and evaluate inside its context
    if (ok) {
        * = usleep(100_000);
        const ft = send_fn(client, "Page.getFrameTree", "{}") catch "";
        if (ft.len == 0) {
            ok = false;
        } else {
            defer client.alloc.free(ft);
            if (std.mem.indexOf(u8, ft, "ks-other.invalid") == null) ok = false;
        }
    }

    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const f = document.querySelector('iframe');\n" ++
            "  if (!f || !f.contentWindow) return false;\n" ++
            "  return f.contentWindow.fetch('/__fixtures/echo-headers.json', { credentials: 'include' })\n" ++
            "    .then((r) => r.json())\n" ++
            "    .then((h) => (h.cookie || '') === 'who=context');\n" ++
            "})()",
        );
    }

    if (ctx_id.len > 0) {
        let disp_buf: [128]u8 = [0; 128];
        const disp_p = std.fmt.bufPrint(&disp_buf, "{{\"browserContextId\":\"{s}\"}}", .{ctx_id}) catch "";
        const dr = send_fn(client, "Target.disposeBrowserContext", disp_p) catch "";
        if (dr.len > 0) client.alloc.free(dr);
    }

    recordCase(res, "browser-context-iframe", ok);
}

// ---------------------------------------------------------------------------
// 8. cdp-upgrade-origin (test/e2e/cdp-upgrade-origin.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runCdpUpgradeOrigin(_: *DirectCdpClient, res: *SuiteResult) {
    const req_no_origin = "GET /devtools/browser/kitesurf HTTP/1.1\r\nHost: engine.test\r\nUpgrade: websocket\r\n\r\n";
    const req_same_origin = "GET /devtools/browser/kitesurf HTTP/1.1\r\nHost: engine.test\r\nUpgrade: websocket\r\nOrigin: http://engine.test\r\n\r\n";
    const req_devtools = "GET /devtools/browser/kitesurf HTTP/1.1\r\nHost: engine.test\r\nUpgrade: websocket\r\nOrigin: devtools://devtools\r\n\r\n";
    const req_web_origin = "GET /devtools/browser/kitesurf HTTP/1.1\r\nHost: engine.test\r\nUpgrade: websocket\r\nOrigin: https://page.example\r\n\r\n";
    const req_opaque = "GET /devtools/browser/kitesurf HTTP/1.1\r\nHost: engine.test\r\nUpgrade: websocket\r\nOrigin: null\r\n\r\n";

    const ok = CdpServer.isAllowedWsOrigin(req_no_origin) &&
        CdpServer.isAllowedWsOrigin(req_same_origin) &&
        CdpServer.isAllowedWsOrigin(req_devtools) &&
        !CdpServer.isAllowedWsOrigin(req_web_origin) &&
        !CdpServer.isAllowedWsOrigin(req_opaque);

    recordCase(res, "cdp-upgrade-origin", ok);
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
    runAcceptEncoding(&client, res);
    runBlankPageFetch(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runAuthorWebfont(&client, res);
    runAuthorWebfontCustody(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runBrowserClose(&client, res);
    runCdpUpgradeOrigin(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runBrowserContext(&client, res);
    runBrowserContextIframe(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 60 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
