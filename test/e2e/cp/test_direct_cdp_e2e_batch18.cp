// test/e2e/cp/test_direct_cdp_e2e_batch18.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 18 (4-thread concurrent, 32MB stack)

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
    const start = i;
    if (json[i] == '-') i += 1;
    while (i < json.len && json[i] >= '0' && json[i] <= '9') : (i += 1) {}
    if (i == start) return null;
    return std.fmt.parseInt(i64, json[start..i], 10) catch null;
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

fn captureClippedScreenshotPng(client: *DirectCdpClient, alloc: std.mem.Allocator, x: u32, y: u32, w: u32, h: u32): ([]u8)? {
    let buf: [256]u8 = undefined;
    const params = std.fmt.bufPrint(
        &buf,
        "{{\"format\":\"png\",\"clip\":{{\"x\":{d},\"y\":{d},\"width\":{d},\"height\":{d},\"scale\":1}}}}",
        .{ x, y, w, h },
    ) catch return null;
    const res = client.send("Page.captureScreenshot", params) catch return null;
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

fn queryNodeId(client: *DirectCdpClient, root_id: i64, selector: []const u8): (i64)? {
    let buf: [256]u8 = undefined;
    const params = std.fmt.bufPrint(&buf, "{{\"nodeId\":{d},\"selector\":\"{s}\"}}", .{ root_id, selector }) catch return null;
    const res = client.send("DOM.querySelector", params) catch return null;
    defer client.alloc.free(res);
    return extractJsonInt(res, "nodeId");
}

// 1. canvas-context-interface
fn runCanvasContextInterface(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<canvas id=c width=4 height=4></canvas>" ++
        "<script>" ++
        "  (function () {" ++
        "    var canvas = document.getElementById('c');" ++
        "    var ctx = canvas.getContext('2d');" ++
        "    CanvasRenderingContext2D.prototype.__ksPatched = function () { return this.canvas.id; };" ++
        "    ctx.fillStyle = '#ff0000';" ++
        "    ctx.fillRect(0, 0, 4, 4);" ++
        "    var illegal = null;" ++
        "    try { CanvasRenderingContext2D.prototype.fillRect.call({}, 0, 0, 1, 1); }" ++
        "    catch (e) { illegal = e.constructor.name; }" ++
        "    var constructed = null;" ++
        "    try { new CanvasRenderingContext2D(); } catch (e) { constructed = e.constructor.name; }" ++
        "    globalThis.__ctxReport = JSON.stringify({" ++
        "      isInstance: ctx instanceof CanvasRenderingContext2D," ++
        "      sameContext: canvas.getContext('2d') === ctx," ++
        "      canvasBack: ctx.canvas === canvas," ++
        "      ownOnPrototype: Object.prototype.hasOwnProperty.call(CanvasRenderingContext2D.prototype, 'fillRect')," ++
        "      notOwnOnInstance: !Object.prototype.hasOwnProperty.call(ctx, 'fillRect')," ++
        "      patchReaches: ctx.__ksPatched()," ++
        "      fillStyle: ctx.fillStyle," ++
        "      pixel: Array.from(ctx.getImageData(1, 1, 1, 1).data)," ++
        "      illegal: illegal," ++
        "      constructed: constructed" ++
        "    });" ++
        "  })();" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "if (!globalThis.__ctxReport) return false;" ++
            "const r = JSON.parse(globalThis.__ctxReport);" ++
            "return r.isInstance === true &&" ++
            "  r.sameContext === true &&" ++
            "  r.canvasBack === true &&" ++
            "  r.ownOnPrototype === true &&" ++
            "  r.notOwnOnInstance === true &&" ++
            "  r.patchReaches === 'c' &&" ++
            "  r.fillStyle === '#ff0000' &&" ++
            "  JSON.stringify(r.pixel) === '[255,0,0,255]' &&" ++
            "  r.illegal === 'TypeError' &&" ++
            "  r.constructed === 'TypeError';" ++
            "})()",
        );
    }
    recordCase(res, "canvas-context-interface", ok);
}

// 2. canvas-image-data-bigint
fn runCanvasImageDataBigint(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<canvas id=c width=4 height=4></canvas>" ++
        "<script>" ++
        "  (function () {" ++
        "    var ctx = document.getElementById('c').getContext('2d');" ++
        "    function outcome(fn) {" ++
        "      try { fn(); return 'accepted'; }" ++
        "      catch (e) { return e instanceof TypeError ? 'TypeError' : String(e); }" ++
        "    }" ++
        "    globalThis.__bigintReport = JSON.stringify({" ++
        "      create: outcome(function () { ctx.createImageData(BigInt(1), 1); })," ++
        "      put: outcome(function () {" ++
        "        ctx.putImageData({ width: BigInt(1), height: 1, data: new Uint8ClampedArray(4) }, 0, 0);" ++
        "      })," ++
        "      number: outcome(function () { ctx.createImageData(1, 1); })" ++
        "    });" ++
        "  })();" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "if (!globalThis.__bigintReport) return false;" ++
            "const r = JSON.parse(globalThis.__bigintReport);" ++
            "return r.create === 'TypeError' && r.put === 'TypeError' && r.number === 'accepted';" ++
            "})()",
        );
    }
    recordCase(res, "canvas-image-data-bigint", ok);
}

// 3. canvas-raw-renderer
fn runCanvasRawRenderer(client: *DirectCdpClient, res: *SuiteResult) {
    const alloc = client.alloc;
    let ok = client.setViewport(64, 64);
    if (ok) {
        ok = client.setContent(
            "<!doctype html><style>body{margin:0}canvas{display:block}</style>" ++
            "<canvas width=64 height=64></canvas><script>" ++
            "const ctx = document.querySelector('canvas').getContext('2d');" ++
            "ctx.fillStyle = '#ff0000'; ctx.fillRect(0, 0, 64, 64);" ++
            "ctx.fillStyle = '#0000ff'; ctx.fillRect(32, 0, 32, 64);" ++
            "</script>",
        );
    }

    if (ok) {
        if (full_png_bytes := captureScreenshotPng(client, alloc)) {
            defer alloc.free(full_png_bytes);
            if (full := decodePng(alloc, full_png_bytes)) {
                defer alloc.free(full.rgba);
                const p1 = (16 * 64 + 16) * 4;
                const p2 = (16 * 64 + 48) * 4;
                ok = full.width == 64 && full.height == 64 &&
                    full.rgba[p1] == 255 && full.rgba[p1 + 1] == 0 && full.rgba[p1 + 2] == 0 && full.rgba[p1 + 3] == 255 &&
                    full.rgba[p2] == 0 && full.rgba[p2 + 1] == 0 && full.rgba[p2 + 2] == 255 && full.rgba[p2 + 3] == 255;

                if (ok) {
                    const rec1 = client.send("Kitesurf.recordScene", "{\"inlineResources\":true}") catch null;
                    if (r1 := rec1) {
                        defer alloc.free(r1);
                        const scene1 = extractJsonString(r1, "sceneB64") orelse "";
                        const batch1 = extractJsonString(r1, "resourceBatchB64") orelse "";
                        if (scene1.len > 0 && batch1.len > 0) {
                            if (clip_bytes := captureClippedScreenshotPng(client, alloc, 32, 0, 32, 32)) {
                                defer alloc.free(clip_bytes);
                                if (clipped := decodePng(alloc, clip_bytes)) {
                                    defer alloc.free(clipped.rgba);
                                    const cp = (16 * 32 + 16) * 4;
                                    ok = clipped.width == 32 && clipped.height == 32 &&
                                        clipped.rgba[cp] == 0 && clipped.rgba[cp + 1] == 0 && clipped.rgba[cp + 2] == 255 && clipped.rgba[cp + 3] == 255;
                                } else {
                                    ok = false;
                                }
                            } else {
                                ok = false;
                            }

                            if (ok) {
                                const rec2 = client.send("Kitesurf.recordScene", "{\"inlineResources\":true}") catch null;
                                if (r2 := rec2) {
                                    defer alloc.free(r2);
                                    const scene2 = extractJsonString(r2, "sceneB64") orelse "";
                                    const batch2 = extractJsonString(r2, "resourceBatchB64") orelse "";
                                    ok = std.mem.eql(u8, scene1, scene2) && std.mem.eql(u8, batch1, batch2);
                                } else {
                                    ok = false;
                                }
                            }

                            if (ok) {
                                if (after_bytes := captureScreenshotPng(client, alloc)) {
                                    defer alloc.free(after_bytes);
                                    if (after := decodePng(alloc, after_bytes)) {
                                        defer alloc.free(after.rgba);
                                        ok = std.mem.eql(u8, after.rgba, full.rgba);
                                    } else {
                                        ok = false;
                                    }
                                } else {
                                    ok = false;
                                }
                            }
                        } else {
                            ok = false;
                        }
                    } else {
                        ok = false;
                    }
                }
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    recordCase(res, "canvas-raw-renderer", ok);
}

// 4. canvas-text-upgrade
fn runCanvasTextUpgrade(client: *DirectCdpClient, res: *SuiteResult) {
    const alloc = client.alloc;
    let ok = client.setViewport(600, 300);
    if (ok) {
        ok = client.setContent(
            "<style>body { margin: 0; background: #fff }</style>" ++
            "<script>" ++
            "  var c = document.createElement('canvas');" ++
            "  c.id = 'c';" ++
            "  c.width = 400;" ++
            "  c.height = 100;" ++
            "  document.body.appendChild(c);" ++
            "  var ctx = c.getContext('2d');" ++
            "  ctx.fillStyle = '#f00';" ++
            "  ctx.font = '32px sans-serif';" ++
            "  ctx.fillText('Canvas Text', 10, 60);" ++
            "  setTimeout(function () { document.title = 'DRAWN'; }, 300);" ++
            "</script>",
        );
    }

    if (ok) {
        let drawn = false;
        let polls: usize = 0;
        while (polls < 400) : (polls += 1) {
            if (client.evalTrue("document.title === 'DRAWN'")) {
                drawn = true;
                break;
            }
            * = usleep(50_000);
        }
        ok = drawn;
    }

    if (ok) {
        * = usleep(500_000);
        if (png_bytes := captureScreenshotPng(client, alloc)) {
            defer alloc.free(png_bytes);
            if (png := decodePng(alloc, png_bytes)) {
                defer alloc.free(png.rgba);
                let found = false;
                let min_x: u32 = png.width;
                let min_y: u32 = png.height;
                let max_x: u32 = 0;
                let max_y: u32 = 0;
                let y: u32 = 0;
                const y_limit: u32 = if (png.height < 100) png.height else 100;
                while (y < y_limit) : (y += 1) {
                    let x: u32 = 0;
                    while (x < png.width) : (x += 1) {
                        const px = (@as(usize, y) * @as(usize, png.width) + @as(usize, x)) * 4;
                        const r = png.rgba[px];
                        const g = png.rgba[px + 1];
                        const b = png.rgba[px + 2];
                        if (r > 150 && g < 100 && b < 100) {
                            found = true;
                            if (x < min_x) min_x = x;
                            if (y < min_y) min_y = y;
                            if (x > max_x) max_x = x;
                            if (y > max_y) max_y = y;
                        }
                    }
                }
                if (found) {
                    const bw = max_x - min_x + 1;
                    const bh = max_y - min_y + 1;
                    ok = bw > 60 && bw < 300 && bh > 10 && bh < 60;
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
    recordCase(res, "canvas-text-upgrade", ok);
}

// 5. cdp-envelope
fn dispatchRawEnvelope(client: *DirectCdpClient, raw_json: []const u8): bool {
    let out_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let evt_cnt: usize = 0;
    const req = CdpRequest.parse(raw_json);
    const resp = CdpDispatcher.dispatch(client.session, req, client.out_buf, &out_evts, &evt_cnt);
    return resp.isOk();
}

fn runCdpEnvelope(client: *DirectCdpClient, res: *SuiteResult) {
    let out_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let evt_cnt: usize = 0;

    // Case 1: string id -> -32600 Invalid Request, echoes raw_id "abc"
    const req1 = CdpRequest.parse("{\"id\":\"abc\",\"method\":\"Browser.getVersion\"}");
    const resp1 = CdpDispatcher.dispatch(client.session, req1, client.out_buf, &out_evts, &evt_cnt);
    let ok = !resp1.isOk() && resp1.error_code == -32600 &&
        std.mem.eql(u8, resp1.error_message, "Invalid Request") &&
        std.mem.eql(u8, resp1.raw_id, "abc");

    // Case 2: numeric sessionId -> -32600 Invalid Request, echoes id 1
    if (ok) {
        const req2 = CdpRequest.parse("{\"id\":1,\"method\":\"Browser.getVersion\",\"sessionId\":7}");
        const resp2 = CdpDispatcher.dispatch(client.session, req2, client.out_buf, &out_evts, &evt_cnt);
        ok = !resp2.isOk() && resp2.error_code == -32600 &&
            std.mem.eql(u8, resp2.error_message, "Invalid Request") &&
            resp2.id == 1;
    }

    // Case 3: string params -> -32600 Invalid Request, echoes id 2
    if (ok) {
        const req3 = CdpRequest.parse("{\"id\":2,\"method\":\"Browser.getVersion\",\"params\":\"x\"}");
        const resp3 = CdpDispatcher.dispatch(client.session, req3, client.out_buf, &out_evts, &evt_cnt);
        ok = !resp3.isOk() && resp3.error_code == -32600 &&
            std.mem.eql(u8, resp3.error_message, "Invalid Request") &&
            resp3.id == 2;
    }

    // Case 4: JSON array [1, 2] -> -32600 Invalid Request, id 0
    if (ok) {
        const req4 = CdpRequest.parse("[1, 2]");
        const resp4 = CdpDispatcher.dispatch(client.session, req4, client.out_buf, &out_evts, &evt_cnt);
        ok = !resp4.isOk() && resp4.error_code == -32600 &&
            std.mem.eql(u8, resp4.error_message, "Invalid Request") &&
            resp4.id == 0;
    }

    // Case 5: malformed JSON "{" -> -32700 Parse error, id 0
    if (ok) {
        const req5 = CdpRequest.parse("{");
        const resp5 = CdpDispatcher.dispatch(client.session, req5, client.out_buf, &out_evts, &evt_cnt);
        ok = !resp5.isOk() && resp5.error_code == -32700 && resp5.id == 0;
    }

    // Case 6: null params and null sessionId -> valid Browser.getVersion with product
    if (ok) {
        const req6 = CdpRequest.parse("{\"id\":3,\"method\":\"Browser.getVersion\",\"params\":null,\"sessionId\":null}");
        const resp6 = CdpDispatcher.dispatch(client.session, req6, client.out_buf, &out_evts, &evt_cnt);
        ok = resp6.isOk() && resp6.id == 3 &&
            std.mem.indexOf(u8, resp6.result_json, "\"product\"") != null;
    }

    // Case 7: Kitesurf.setOutboundFilters rejects non-string filter entry
    if (ok) {
        const f1 = client.send("Kitesurf.setOutboundFilters", "{\"allowRequestPattern\":[\"^https://a/\",null]}") catch null;
        if (r1 := f1) {
            defer client.alloc.free(r1);
            ok = std.mem.indexOf(u8, r1, "\"ok\":false") != null &&
                std.mem.indexOf(u8, r1, "allowRequestPattern must be an array of strings") != null;
        } else {
            ok = false;
        }
    }

    // Case 8: Kitesurf.setOutboundFilters accepts valid string array
    if (ok) {
        const f2 = client.send("Kitesurf.setOutboundFilters", "{\"allowRequestPattern\":[\"^https://a/\"]}") catch null;
        if (r2 := f2) {
            defer client.alloc.free(r2);
            ok = std.mem.indexOf(u8, r2, "\"ok\":true") != null;
        } else {
            ok = false;
        }
    }

    recordCase(res, "cdp-envelope", ok);
}

// 6. cdp-scroll-into-view
fn runCdpScrollIntoView(client: *DirectCdpClient, res: *SuiteResult) {
    const page_html = "<button id=top>Top</button><div style=\"height:3000px\"></div><button id=far>Far</button><div style=\"height:3000px\"></div>";
    let ok = client.setContent(page_html);

    // Subtest 1: DOM.scrollIntoViewIfNeeded centres an off-screen node and leaves a visible one where it is
    if (ok) {
        const doc_res = client.send("DOM.getDocument", "{\"depth\":-1}") catch null;
        if (dr := doc_res) {
            defer client.alloc.free(dr);
            if (root_id := extractJsonInt(dr, "nodeId")) {
                if (top_id := queryNodeId(client, root_id, "#top")) {
                    let buf: [128]u8 = undefined;
                    const p_top = std.fmt.bufPrint(&buf, "{{\"nodeId\":{d}}}", .{top_id}) catch "";
                    const s1 = client.send("DOM.scrollIntoViewIfNeeded", p_top) catch null;
                    if (sr1 := s1) {
                        client.alloc.free(sr1);
                        ok = client.evalTrue("window.scrollY === 0");
                    } else {
                        ok = false;
                    }
                } else {
                    ok = false;
                }

                if (ok) {
                    if (far_id := queryNodeId(client, root_id, "#far")) {
                        let buf: [128]u8 = undefined;
                        const p_far = std.fmt.bufPrint(&buf, "{{\"nodeId\":{d}}}", .{far_id}) catch "";
                        const s2 = client.send("DOM.scrollIntoViewIfNeeded", p_far) catch null;
                        if (sr2 := s2) {
                            client.alloc.free(sr2);
                            ok = client.evalTrue(
                                "(function(){" ++
                                "const el = document.getElementById('far');" ++
                                "if (!el) return false;" ++
                                "const r = el.getBoundingClientRect();" ++
                                "const vp = window.innerHeight;" ++
                                "return window.scrollY > 0 && r.top >= 0 && r.bottom <= vp && Math.abs((r.top + r.bottom) / 2 - vp / 2) < vp / 4;" ++
                                "})()",
                            );
                        } else {
                            ok = false;
                        }
                    } else {
                        ok = false;
                    }
                }

                if (ok) {
                    // Invalid nodeId 987654 must reject/fail
                    const bad = client.send("DOM.scrollIntoViewIfNeeded", "{\"nodeId\":987654}") catch null;
                    if (b := bad) {
                        client.alloc.free(b);
                        ok = false;
                    }
                }
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    // Subtest 2: Element.scrollIntoView brings a node below the fold into the viewport
    if (ok) {
        ok = client.setContent(page_html);
        if (ok) {
            ok = client.evalTrue(
                "(function(){" ++
                "const far = document.getElementById('far');" ++
                "if (!far) return false;" ++
                "const r0 = far.getBoundingClientRect();" ++
                "if (r0.top < window.innerHeight && r0.bottom > 0) return false;" ++
                "far.scrollIntoView();" ++
                "const r1 = far.getBoundingClientRect();" ++
                "return r1.top < window.innerHeight && r1.bottom > 0;" ++
                "})()",
            );
        }
    }

    // Subtest 3: DOM.scrollIntoViewIfNeeded scrolls a node its scroll container hides, though the window would show it
    if (ok) {
        ok = client.setContent(
            "<div id=box style=\"height:200px;overflow:auto\"><div style=\"height:400px\"></div><button id=inner>Inner</button></div>",
        );
        if (ok) {
            ok = client.evalTrue(
                "(function(){" ++
                "const box = document.getElementById('box');" ++
                "const inner = document.getElementById('inner');" ++
                "if (!box || !inner) return false;" ++
                "const b = box.getBoundingClientRect();" ++
                "const r = inner.getBoundingClientRect();" ++
                "const inBox = r.top >= b.top && r.bottom <= b.top + box.clientHeight;" ++
                "const inWindow = r.top >= 0 && r.bottom <= window.innerHeight;" ++
                "return box.scrollTop === 0 && !inBox && inWindow;" ++
                "})()",
            );
        }
        if (ok) {
            const doc_res = client.send("DOM.getDocument", "{\"depth\":-1}") catch null;
            if (dr := doc_res) {
                defer client.alloc.free(dr);
                if (root_id := extractJsonInt(dr, "nodeId")) {
                    if (inner_id := queryNodeId(client, root_id, "#inner")) {
                        let buf: [128]u8 = undefined;
                        const p_inner = std.fmt.bufPrint(&buf, "{{\"nodeId\":{d}}}", .{inner_id}) catch "";
                        const s3 = client.send("DOM.scrollIntoViewIfNeeded", p_inner) catch null;
                        if (sr3 := s3) {
                            client.alloc.free(sr3);
                            ok = client.evalTrue(
                                "(function(){" ++
                                "const box = document.getElementById('box');" ++
                                "const inner = document.getElementById('inner');" ++
                                "if (!box || !inner) return false;" ++
                                "const b = box.getBoundingClientRect();" ++
                                "const r = inner.getBoundingClientRect();" ++
                                "const inBox = r.top >= b.top && r.bottom <= b.top + box.clientHeight;" ++
                                "return box.scrollTop > 0 && inBox && r.top < window.innerHeight && r.bottom > 0;" ++
                                "})()",
                            );
                        } else {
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

    recordCase(res, "cdp-scroll-into-view", ok);
}

// 7. checkbox-remove-attribute-ns
fn runCheckboxRemoveAttributeNs(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<input id=\"dirty\" type=\"checkbox\" checked><input id=\"clean\" type=\"checkbox\" checked>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const dirty = document.querySelector('#dirty');" ++
            "const clean = document.querySelector('#clean');" ++
            "if (!dirty || !clean) return false;" ++
            "dirty.checked = true;" ++
            "dirty.removeAttributeNS(null, 'checked');" ++
            "clean.removeAttributeNS(null, 'checked');" ++
            "return dirty.checked === true &&" ++
            "  dirty.matches(':checked') === true &&" ++
            "  clean.checked === false &&" ++
            "  clean.matches(':checked') === false;" ++
            "})()",
        );
    }
    recordCase(res, "checkbox-remove-attribute-ns", ok);
}

// 8. children-options-sameobject
fn runChildrenOptionsSameobject(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<!doctype html><title>t</title>" ++
        "<ul id=u><li>a</li>text<li>b</li></ul>" ++
        "<select id=s><option>A</option><optgroup><option>B</option></optgroup></select>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const u = document.getElementById('u');" ++
            "const s = document.getElementById('s');" ++
            "if (!u || !(s instanceof HTMLSelectElement)) return false;" ++
            "const kids = u.children;" ++
            "const opts = s.options;" ++
            "const beforeOk = kids.length === 2 && opts.length === 2 && s.length === 2;" ++
            "const li = document.createElement('li');" ++
            "li.textContent = 'c';" ++
            "u.appendChild(li);" ++
            "const firstChild = u.firstElementChild;" ++
            "if (!firstChild) return false;" ++
            "firstChild.remove();" ++
            "const group = s.querySelector('optgroup');" ++
            "if (!group) return false;" ++
            "group.appendChild(document.createElement('option'));" ++
            "const same = u.children === kids && s.options === opts;" ++
            "const afterKids = Array.from(kids, (e) => e.textContent);" ++
            "return same && beforeOk &&" ++
            "  JSON.stringify(afterKids) === '[\"b\",\"c\"]' &&" ++
            "  u.firstElementChild?.textContent === 'b' &&" ++
            "  u.childElementCount === 2 &&" ++
            "  opts.length === 3 &&" ++
            "  s.length === 3;" ++
            "})()",
        );
    }
    recordCase(res, "children-options-sameobject", ok);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runCanvasContextInterface(&client, res);
    runCanvasImageDataBigint(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runCanvasRawRenderer(&client, res);
    runCanvasTextUpgrade(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runCdpEnvelope(&client, res);
    runCdpScrollIntoView(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runCheckboxRemoveAttributeNs(&client, res);
    runChildrenOptionsSameobject(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 18 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
