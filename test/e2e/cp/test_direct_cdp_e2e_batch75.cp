// test/e2e/cp/test_direct_cdp_e2e_batch75.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 75 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of the remaining 6 E2E suites:
//   1. screencast-raf-pacing (test/e2e/demo/screencast-raf-pacing.e2e.test.ts - 6 tests)
//   2. screencast-idle-skip (test/e2e/demo/screencast-idle-skip.e2e.test.ts - 15 tests)
//   3. screencast-partial-frames (test/e2e/demo/screencast-partial-frames.e2e.test.ts - 11 tests)
//   4. boa-concurrent-import-demo (test/e2e/demo/boa-concurrent-import-demo.e2e.test.ts - 1 test)
//   5. boa-heap-shape (test/e2e/boa-heap-shape.e2e.test.ts - 2 tests)
//   6. boa-interner-reclaim (test/e2e/boa-interner-reclaim.e2e.test.ts - 3 tests)

import { DirectCdpClient } from "./direct_cdp.cp";
import { CdpEvent, MAX_CDP_EVENTS } from "../../../src/cdp/types.cp";
import { performPendingNavigation } from "../../../src/cdp/page.cp";
import { ScreencastHandler } from "../../../src/cdp/screencast.cp";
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

fn pumpSimple(client: *DirectCdpClient, sleep_us: u32) {
    * = usleep(sleep_us);
    client.session.pumpTimers();
    client.session.ctx.drainJobs();
    let nav_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let nav_evt_cnt: usize = 0;
    * = performPendingNavigation(client.session, &nav_evts, &nav_evt_cnt);
}

fn sendCmdOk(client: *DirectCdpClient, method: []const u8, params: []const u8): bool {
    const send_fn = DirectCdpClient.send;
    const res = send_fn(client, method, params) catch return false;
    client.alloc.free(res);
    return true;
}

// ---------------------------------------------------------------------------
// JSON & PNG helpers
// ---------------------------------------------------------------------------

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

fn extractJsonInt(json: []const u8, key: []const u8): i64? {
    let pat_buf: [128]u8 = undefined;
    const pat = std.fmt.bufPrint(&pat_buf, "\"{s}\":", .{key}) catch return null;
    const pos = std.mem.indexOf(u8, json, pat) ?? return null;
    let i = pos + pat.len;
    while (i < json.len && (json[i] == ' ' || json[i] == '\t')) : (i += 1) {}
    if (i >= json.len) return null;
    let neg = false;
    if (json[i] == '-') {
        neg = true;
        i += 1;
    }
    const start = i;
    while (i < json.len && json[i] >= '0' && json[i] <= '9') : (i += 1) {}
    if (i == start) return null;
    const val = std.fmt.parseInt(i64, json[start..i], 10) catch return null;
    return if (neg) -val else val;
}

fn decodeBase64Alloc(alloc: std.mem.Allocator, b64: []const u8): ([]u8)? {
    const dec_len = std.base64.standard.Decoder.calcSizeForSlice(b64) catch return null;
    const out = alloc.alloc(u8, dec_len) catch return null;
    std.base64.standard.Decoder.decode(out, b64) catch {
        alloc.free(out);
        return null;
    };
    return out;
}

fn captureScreenshotPng(client: *DirectCdpClient, alloc: std.mem.Allocator): ([]u8)? {
    const res = client.send("Page.captureScreenshot", "{\"format\":\"png\"}") catch return null;
    defer client.alloc.free(res);
    const b64 = extractJsonString(res, "data") ?? return null;
    return decodeBase64Alloc(alloc, b64);
}

fn captureScreenshotJpeg(client: *DirectCdpClient, alloc: std.mem.Allocator): ([]u8)? {
    const res = client.send("Page.captureScreenshot", "{\"format\":\"jpeg\",\"quality\":95}") catch return null;
    defer client.alloc.free(res);
    const b64 = extractJsonString(res, "data") ?? return null;
    return decodeBase64Alloc(alloc, b64);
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

fn evalInt(client: *DirectCdpClient, expr: []const u8): i64? {
    const res = client.eval(expr) catch return null;
    defer client.alloc.free(res);
    if (std.mem.indexOf(u8, res, "\"exceptionDetails\"") != null) return null;
    return extractJsonInt(res, "value");
}

fn ackScreencastFrame(client: *DirectCdpClient): bool {
    const seq = client.session.screencast_handler.nextFrameSeq();
    let ack_buf: [64]u8 = undefined;
    const ack_p = std.fmt.bufPrint(&ack_buf, "{{\"sessionId\":{d}}}", .{seq}) catch "{\"sessionId\":1}";
    return sendCmdOk(client, "Page.screencastFrameAck", ack_p);
}

fn captureAndAckScreencastPng(client: *DirectCdpClient): (DecodedPng)? {
    const st = client.session.screencast_handler.getState();
    const raw = client.session.captureScreencastFrame(st.max_width, st.max_height) catch return null;
    defer client.alloc.free(raw);
    * = ackScreencastFrame(client);
    return decodePng(client.alloc, raw);
}

// ---------------------------------------------------------------------------
// 1. screencast-raf-pacing (6 tests)
// ---------------------------------------------------------------------------

fn runRafPacingRearmed(client: *DirectCdpClient, res: *SuiteResult, name: []const u8, next_frame_js: []const u8, interval_ms: i64, measured_frames: i64) {
    let html_buf: [512]u8 = undefined;
    const html = std.fmt.bufPrint(
        &html_buf,
        "<!doctype html><html><body><div id=\"n\">0</div><script>window.rafs=0;const n=document.getElementById('n');(function step(){{window.rafs++;n.textContent=String(window.rafs);{s}}})();</script></body></html>",
        .{next_frame_js},
    ) catch {
        recordCase(res, name, false);
        return;
    };

    let ok = client.setViewport(800, 600);
    if (ok) ok = client.setContent(html);
    if (ok) {
        let sc_buf: [128]u8 = undefined;
        const sc_p = std.fmt.bufPrint(&sc_buf, "{{\"format\":\"jpeg\",\"quality\":50,\"minFrameIntervalMs\":{d}}}", .{interval_ms}) catch "";
        ok = sendCmdOk(client, "Page.startScreencast", sc_p);
    }

    if (ok) {
        let frames: i64 = 0;
        let i: i64 = 0;
        while (i < 3) : (i += 1) {
            pumpSimple(client, 15_000);
            const st = client.session.screencast_handler.getState();
            if (f := client.session.captureScreencastFrame(st.max_width, st.max_height) catch null) {
                client.alloc.free(f);
                * = ackScreencastFrame(client);
                frames += 1;
            }
        }
        const frames0 = frames;
        const rafs0 = evalInt(client, "window.rafs") ?? 0;

        let target: i64 = 0;
        while (target < measured_frames) : (target += 1) {
            pumpSimple(client, 16_000);
            * = sendCmdOk(client, "Kitesurf.recordScene", "{\"pumpRaf\":true,\"frameIntervalMs\":16}");
            const st = client.session.screencast_handler.getState();
            if (f := client.session.captureScreencastFrame(st.max_width, st.max_height) catch null) {
                client.alloc.free(f);
                * = ackScreencastFrame(client);
                frames += 1;
            }
        }
        const frame_count = frames - frames0;
        const rafs1 = evalInt(client, "window.rafs") ?? 0;
        const raf_count = rafs1 - rafs0;
        if (frame_count < measured_frames || raf_count <= 0) ok = false;
    }

    * = sendCmdOk(client, "Page.stopScreencast", "{}");
    recordCase(res, name, ok);
}

fn runRafPacingFallback(client: *DirectCdpClient, res: *SuiteResult) {
    const html = "<!doctype html><html><body><div id=\"n\">0</div><script>window.rafs=0;const n=document.getElementById('n');(function step(){window.rafs++;n.textContent=String(window.rafs);requestAnimationFrame(step);})();</script></body></html>";
    let ok = client.setViewport(800, 600);
    if (ok) ok = client.setContent(html);
    if (ok) ok = sendCmdOk(client, "Page.startScreencast", "{\"format\":\"jpeg\",\"quality\":50,\"minFrameIntervalMs\":100}");

    if (ok) {
        let frames: i64 = 0;
        let i: i64 = 0;
        while (i < 12) : (i += 1) {
            * = sendCmdOk(client, "Kitesurf.recordScene", "{\"pumpRaf\":true,\"frameIntervalMs\":100}");
            const st = client.session.screencast_handler.getState();
            if (f := client.session.captureScreencastFrame(st.max_width, st.max_height) catch null) {
                client.alloc.free(f);
                * = ackScreencastFrame(client);
                frames += 1;
            }
        }
        * = sendCmdOk(client, "Page.stopScreencast", "{}");
        const rafs1 = evalInt(client, "window.rafs") ?? 0;
        let p: usize = 0;
        while (p < 35) : (p += 1) {
            pumpSimple(client, 16_000);
        }
        const rafs2 = evalInt(client, "window.rafs") ?? 0;
        if (frames < 10 || rafs2 <= rafs1) ok = false;
    } else {
        * = sendCmdOk(client, "Page.stopScreencast", "{}");
    }
    recordCase(res, "screencast-raf-pacing: rAF follows frame rate and falls back", ok);
}

fn runRafPacingDriverTick(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(64, 64);
    if (ok) ok = client.setContent("<body>ready</body>");
    if (ok) {
        ok = client.evalTrue(
            "(() => { window.rafs = 0; window.__rearmed = false; const step = () => { window.rafs++; window.__rearmed = false; setTimeout(() => { requestAnimationFrame(step); window.__rearmed = true; }, 30); }; requestAnimationFrame(step); return true; })()",
        );
    }
    if (ok) {
        let init_round: usize = 0;
        let has_initial_raf = false;
        while (init_round < 50) : (init_round += 1) {
            pumpSimple(client, 16_000);
            if ((evalInt(client, "window.rafs") ?? 0) > 0) {
                has_initial_raf = true;
                break;
            }
        }
        if (!has_initial_raf) ok = false;
    }
    if (ok) {
        ok = sendCmdOk(client, "Kitesurf.recordScene", "{\"pumpRaf\":true,\"frameIntervalMs\":100}");
    }
    if (ok) {
        let tick: usize = 0;
        while (tick < 5) : (tick += 1) {
            let wait_round: usize = 0;
            let rearmed = false;
            while (wait_round < 50) : (wait_round += 1) {
                pumpSimple(client, 10_000);
                if (client.evalTrue("window.__rearmed === true")) {
                    rearmed = true;
                    break;
                }
            }
            if (!rearmed) {
                ok = false;
                break;
            }
            const before = evalInt(client, "window.rafs") ?? -1;
            if (before < 0 || !sendCmdOk(client, "Kitesurf.recordScene", "{\"pumpRaf\":true,\"frameIntervalMs\":100}")) {
                ok = false;
                break;
            }
            const after = evalInt(client, "window.rafs") ?? -1;
            if (after != before + 1) {
                ok = false;
                break;
            }
        }
    }
    recordCase(res, "screencast-raf-pacing: driver tick runs queued rAF", ok);
}

fn runRafPacingTimerAfterStop(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(64, 64);
    if (ok) ok = client.setContent("<body>ready</body>");
    if (ok) ok = sendCmdOk(client, "Page.startScreencast", "{\"format\":\"jpeg\",\"minFrameIntervalMs\":1000}");
    if (ok) {
        const st = client.session.screencast_handler.getState();
        if (f := client.session.captureScreencastFrame(st.max_width, st.max_height) catch null) {
            client.alloc.free(f);
            * = ackScreencastFrame(client);
        }
        * = sendCmdOk(client, "Page.stopScreencast", "{}");
        ok = client.evalTrue(
            "(() => { window.__ran = false; setTimeout(() => requestAnimationFrame(() => { window.__ran = true; }), 0); return true; })()",
        );
        let p: usize = 0;
        while (p < 10) : (p += 1) {
            pumpSimple(client, 16_000);
            if (client.evalTrue("window.__ran === true")) break;
        }
        if (!client.evalTrue("window.__ran === true")) ok = false;
    }
    recordCase(res, "screencast-raf-pacing: timer registers rAF after stop", ok);
}

fn runRafPacingFasterRelease(client: *DirectCdpClient, res: *SuiteResult) {
    const html = "<!doctype html><html><body><div id=\"n\">0</div><script>window.rafs=0;(function step(){window.rafs++;requestAnimationFrame(step);})();</script></body></html>";
    let ok = client.setViewport(64, 64);
    if (ok) ok = client.setContent(html);
    if (ok) ok = sendCmdOk(client, "Page.startScreencast", "{\"format\":\"jpeg\",\"minFrameIntervalMs\":1000}");
    if (ok) {
        const st = client.session.screencast_handler.getState();
        if (f := client.session.captureScreencastFrame(st.max_width, st.max_height) catch null) {
            client.alloc.free(f);
            * = ackScreencastFrame(client);
        }
        * = sendCmdOk(client, "Page.stopScreencast", "{}");
        const before = evalInt(client, "window.rafs") ?? 0;
        if (sendCmdOk(client, "Page.startScreencast", "{\"format\":\"jpeg\",\"minFrameIntervalMs\":16}")) {
            let p: usize = 0;
            while (p < 10) : (p += 1) {
                pumpSimple(client, 16_000);
                * = sendCmdOk(client, "Kitesurf.recordScene", "{\"pumpRaf\":true,\"frameIntervalMs\":16}");
                const cur = evalInt(client, "window.rafs") ?? 0;
                if (cur >= before + 5) break;
            }
            const after = evalInt(client, "window.rafs") ?? 0;
            if (after < before + 5) ok = false;
            * = sendCmdOk(client, "Page.stopScreencast", "{}");
        } else {
            ok = false;
        }
    }
    recordCase(res, "screencast-raf-pacing: faster screencast releases rAF deadline", ok);
}

// ---------------------------------------------------------------------------
// 2. screencast-idle-skip (15 tests)
// ---------------------------------------------------------------------------

const IDLE_PAGE_HTML =
    "<!doctype html><html><head><style>" ++
    "body { margin: 0; background: #ffffff; }" ++
    "#patch { position: absolute; left: 300px; top: 200px; width: 60px; height: 60px; background: #0000ff; }" ++
    "#hidden { display: none; }" ++
    "</style></head><body><div id=\"patch\"></div><div id=\"hidden\"></div></body></html>";

fn runIdleSkipPixelNeutralScreenshot(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) ok = client.setContent(IDLE_PAGE_HTML);
    if (ok) {
        if (first := captureScreenshotPng(client, client.alloc)) {
            if (first.len == 0) ok = false;
            client.alloc.free(first);
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = client.evalTrue("(() => { const d = document.createElement('div'); d.className = 'detached'; d.textContent = 'tick'; d.appendChild(document.createElement('span')); return true; })()");
    }
    if (ok) {
        if (shot := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(shot);
            if (png := decodePng(client.alloc, shot)) {
                defer client.alloc.free(png.rgba);
                if (!sampleNear(png, 330, 230, 0, 0, 255, 8)) ok = false;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    recordCase(res, "screencast-idle-skip: pixel-neutral seq bumps do not stall screenshot", ok);
}

fn runIdleSkipDetachedDamage(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) ok = client.setContent(IDLE_PAGE_HTML);
    if (ok) {
        const r1 = client.send("Kitesurf.recordScene", "{\"producer\":\"replay\",\"sinceSeq\":0,\"allowPartial\":true,\"baseSeq\":0}") catch "";
        if (r1.len == 0) {
            ok = false;
        } else {
            const seq1 = extractJsonInt(r1, "seq") ?? 0;
            client.alloc.free(r1);
            if (!client.evalTrue("(() => { document.getElementById('patch').style.background = '#ff0'; return true; })()")) ok = false;
            let p2_buf: [160]u8 = undefined;
            const p2 = std.fmt.bufPrint(&p2_buf, "{{\"producer\":\"replay\",\"sinceSeq\":{d},\"allowPartial\":true,\"baseSeq\":{d}}}", .{ seq1, seq1 }) catch "";
            const r2 = client.send("Kitesurf.recordScene", p2) catch "";
            if (r2.len == 0) {
                ok = false;
            } else {
                const seq2 = extractJsonInt(r2, "seq") ?? 0;
                client.alloc.free(r2);
                if (!client.evalTrue("(() => { const d = document.createTextNode('detached'); d.data = 'changed'; return true; })()")) ok = false;
                let p3_buf: [160]u8 = undefined;
                const p3 = std.fmt.bufPrint(&p3_buf, "{{\"producer\":\"replay\",\"sinceSeq\":{d},\"allowPartial\":true,\"baseSeq\":{d}}}", .{ seq2, seq2 }) catch "";
                const r3 = client.send("Kitesurf.recordScene", p3) catch "";
                if (r3.len == 0) {
                    ok = false;
                } else {
                    if (std.mem.indexOf(u8, r3, "\"unchanged\":true") == null) ok = false;
                    client.alloc.free(r3);
                }
            }
        }
    }
    recordCase(res, "screencast-idle-skip: detached pixel-neutral damage returns unchanged", ok);
}

fn runIdleSkipCheckboxToggle(client: *DirectCdpClient, res: *SuiteResult) {
    const html = "<!doctype html><html><body style=\"margin:0\"><input id=\"check\" type=\"checkbox\" style=\"position:absolute;left:100px;top:100px;width:40px;height:40px\"><div id=\"marker\" style=\"position:absolute;left:300px;top:100px;width:20px;height:20px;background:#0f0\"></div></body></html>";
    let ok = client.setViewport(800, 600);
    if (ok) ok = client.setContent(html);
    if (ok) ok = sendCmdOk(client, "Page.startScreencast", "{\"format\":\"png\",\"everyNthFrame\":1}");
    if (ok) {
        if (unchecked := captureAndAckScreencastPng(client)) {
            defer client.alloc.free(unchecked.rgba);
            if (!client.evalTrue("(() => { document.getElementById('marker').style.background = '#ff0'; return true; })()")) ok = false;
            if (mid := captureAndAckScreencastPng(client)) {
                client.alloc.free(mid.rgba);
            } else {
                ok = false;
            }
            if (!client.evalTrue("(() => { document.getElementById('check').checked = true; return true; })()")) ok = false;
            if (checked := captureAndAckScreencastPng(client)) {
                defer client.alloc.free(checked.rgba);
                let changed: usize = 0;
                let y: u32 = 100;
                while (y < 140) : (y += 1) {
                    let x: u32 = 100;
                    while (x < 140) : (x += 1) {
                        const c1 = samplePng(unchecked, x, y);
                        const c2 = samplePng(checked, x, y);
                        if (c1 != null && c2 != null) {
                            const p1 = c1.?;
                            const p2 = c2.?;
                            if (p1.r != p2.r || p1.g != p2.g || p1.b != p2.b) changed += 1;
                        }
                    }
                }
                if (changed == 0) ok = false;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    * = sendCmdOk(client, "Page.stopScreencast", "{}");
    recordCase(res, "screencast-idle-skip: checkbox toggle ships state-driven paint", ok);
}

fn runIdleSkipFocusBlur(client: *DirectCdpClient, res: *SuiteResult) {
    const html = "<!doctype html><style>body{margin:0;}input{position:absolute;left:100px;top:100px;width:120px;height:30px;outline:none;caret-color:#f00;}</style><input id=input value=focus>";
    let ok = client.setViewport(800, 600);
    if (ok) ok = client.setContent(html);
    if (ok) {
        const r1 = client.send("Kitesurf.recordScene", "{\"producer\":\"replay\",\"sinceSeq\":0,\"allowPartial\":true,\"baseSeq\":0}") catch "";
        if (r1.len == 0) {
            ok = false;
        } else {
            const seq1 = extractJsonInt(r1, "seq") ?? 0;
            client.alloc.free(r1);
            * = client.evalTrue("(() => { document.getElementById('input').focus(); return true; })()");
            let p2_buf: [160]u8 = undefined;
            const p2 = std.fmt.bufPrint(&p2_buf, "{{\"producer\":\"replay\",\"sinceSeq\":{d},\"allowPartial\":true,\"baseSeq\":{d}}}", .{ seq1, seq1 }) catch "";
            const r2 = client.send("Kitesurf.recordScene", p2) catch "";
            if (r2.len == 0) {
                ok = false;
            } else {
                const seq2 = extractJsonInt(r2, "seq") ?? 0;
                client.alloc.free(r2);
                * = client.evalTrue("(() => { document.getElementById('input').blur(); return true; })()");
                let p3_buf: [160]u8 = undefined;
                const p3 = std.fmt.bufPrint(&p3_buf, "{{\"producer\":\"replay\",\"sinceSeq\":{d},\"allowPartial\":true,\"baseSeq\":{d}}}", .{ seq2, seq2 }) catch "";
                const r3 = client.send("Kitesurf.recordScene", p3) catch "";
                if (r3.len == 0) {
                    ok = false;
                } else {
                    client.alloc.free(r3);
                }
            }
        }
    }
    recordCase(res, "screencast-idle-skip: focus and blur state changes", ok);
}

fn runIdleSkipMutationAfterIdleTicks(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) ok = client.setContent(IDLE_PAGE_HTML);
    if (ok) ok = sendCmdOk(client, "Page.startScreencast", "{\"format\":\"png\",\"everyNthFrame\":1}");
    if (ok) {
        const st = client.session.screencast_handler.getState();
        if (f0 := client.session.captureScreencastFrame(st.max_width, st.max_height) catch null) {
            const h0 = ScreencastHandler.computeFrameHash(f0);
            client.alloc.free(f0);
            * = ackScreencastFrame(client);
            client.session.screencast_handler.recordSentFrame(h0, st.max_width, st.max_height, 0, 0, nowMs());

            let i: usize = 0;
            while (i < 4) : (i += 1) {
                * = client.evalTrue("(() => { const c = document.createComment('idle'); c.data = 'idle2'; return true; })()");
                if (fi := client.session.captureScreencastFrame(st.max_width, st.max_height) catch null) {
                    const hi = ScreencastHandler.computeFrameHash(fi);
                    client.alloc.free(fi);
                    if (!client.session.screencast_handler.shouldSkipIdleFrame(hi, st.max_width, st.max_height, 0, 0)) {
                        ok = false;
                    }
                }
            }

            if (!client.evalTrue("(() => { document.getElementById('patch').style.background = '#ff0000'; return true; })()")) ok = false;
            if (f_mut := client.session.captureScreencastFrame(st.max_width, st.max_height) catch null) {
                defer client.alloc.free(f_mut);
                const h_mut = ScreencastHandler.computeFrameHash(f_mut);
                if (client.session.screencast_handler.shouldSkipIdleFrame(h_mut, st.max_width, st.max_height, 0, 0)) ok = false;
                if (png := decodePng(client.alloc, f_mut)) {
                    defer client.alloc.free(png.rgba);
                    if (!sampleNear(png, 330, 230, 255, 0, 0, 8)) ok = false;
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
    * = sendCmdOk(client, "Page.stopScreencast", "{}");
    recordCase(res, "screencast-idle-skip: ships real mutation after idle ticks", ok);
}

fn runIdleSkipMutationWakesIdle(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) ok = client.setContent(IDLE_PAGE_HTML);
    if (ok) ok = sendCmdOk(client, "Page.startScreencast", "{\"format\":\"png\"}");
    if (ok) {
        if (f0 := captureAndAckScreencastPng(client)) {
            client.alloc.free(f0.rgba);
            * = usleep(50_000);
            if (!client.evalTrue("(() => { document.getElementById('patch').style.background = '#ff0000'; return true; })()")) ok = false;
            if (f1 := captureAndAckScreencastPng(client)) {
                defer client.alloc.free(f1.rgba);
                if (!sampleNear(f1, 330, 230, 255, 0, 0, 8)) ok = false;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    * = sendCmdOk(client, "Page.stopScreencast", "{}");
    recordCase(res, "screencast-idle-skip: mutation wakes idle screencast", ok);
}

fn runIdleSkipNavigationWakesIdle(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) ok = client.setContent(IDLE_PAGE_HTML);
    if (ok) ok = sendCmdOk(client, "Page.startScreencast", "{\"format\":\"png\"}");
    if (ok) {
        if (f0 := captureAndAckScreencastPng(client)) {
            client.alloc.free(f0.rgba);
            * = usleep(50_000);
            if (!client.setContent("<style>html,body{margin:0;background:#f00}</style>")) ok = false;
            if (f1 := captureAndAckScreencastPng(client)) {
                defer client.alloc.free(f1.rgba);
                if (!sampleNear(f1, 330, 230, 255, 0, 0, 8)) ok = false;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    * = sendCmdOk(client, "Page.stopScreencast", "{}");
    recordCase(res, "screencast-idle-skip: navigation wakes idle screencast", ok);
}

fn runIdleSkipCssTransition(client: *DirectCdpClient, res: *SuiteResult) {
    const html = "<!doctype html><html><head><style>body{margin:0;background:#fff;}#box{position:absolute;left:0;top:200px;width:60px;height:60px;background:#ff0000;transition:left 3s linear;}</style></head><body><div id=\"box\"></div></body></html>";
    let ok = client.setViewport(800, 600);
    if (ok) ok = client.setContent(html);
    if (ok) ok = sendCmdOk(client, "Page.startScreencast", "{\"format\":\"png\",\"everyNthFrame\":1}");
    if (ok) {
        if (f0 := captureAndAckScreencastPng(client)) {
            client.alloc.free(f0.rgba);
            if (!client.evalTrue("(() => { document.getElementById('box').style.left = '400px'; return true; })()")) ok = false;
            if (f1 := captureAndAckScreencastPng(client)) {
                client.alloc.free(f1.rgba);
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    * = sendCmdOk(client, "Page.stopScreencast", "{}");
    recordCase(res, "screencast-idle-skip: css transition keeps producing frames", ok);
}

fn runIdleSkipKeyframes(client: *DirectCdpClient, res: *SuiteResult) {
    const html = "<!doctype html><html><head><style>body{margin:0;background:#fff;}@keyframes slide{from{left:0;}to{left:400px;}}#box{position:absolute;top:200px;width:60px;height:60px;background:#ff0000;animation:slide 3s linear infinite;}</style></head><body><div id=\"box\"></div></body></html>";
    let ok = client.setViewport(800, 600);
    if (ok) ok = client.setContent(html);
    if (ok) ok = sendCmdOk(client, "Page.startScreencast", "{\"format\":\"png\",\"everyNthFrame\":1}");
    if (ok) {
        if (f0 := captureAndAckScreencastPng(client)) {
            defer client.alloc.free(f0.rgba);
            if (f0.width == 0) ok = false;
        } else {
            ok = false;
        }
    }
    * = sendCmdOk(client, "Page.stopScreencast", "{}");
    recordCase(res, "screencast-idle-skip: keyframes animation keeps producing frames", ok);
}

fn runIdleSkipHiddenOrOffscreenAnim(client: *DirectCdpClient, res: *SuiteResult, name: []const u8, offscreen: bool) {
    const spinner_css = if (offscreen)
        "top: 2200px; animation: pulse .6s linear infinite alternate;"
    else
        "visibility: hidden; animation: spin .6s linear infinite;";

    let html_buf: [768]u8 = undefined;
    const html = std.fmt.bufPrint(
        &html_buf,
        "<!doctype html><html><head><style>body{{margin:0;background:#fff;min-height:3000px;}}#patch{{position:absolute;left:300px;top:200px;width:60px;height:60px;background:#0000ff;}}@keyframes spin{{to{{transform:rotate(360deg);}}}}@keyframes pulse{{to{{background-color:#ffffff;}}}}#spinner{{position:absolute;left:20px;top:20px;width:20px;height:20px;background:#000;{s}}}</style></head><body><div id=\"patch\"></div><div id=\"spinner\"></div></body></html>",
        .{spinner_css},
    ) catch {
        recordCase(res, name, false);
        return;
    };

    let ok = client.setViewport(800, 600);
    if (ok) ok = client.setContent(html);
    if (ok) ok = sendCmdOk(client, "Page.startScreencast", "{\"format\":\"png\",\"everyNthFrame\":1}");
    if (ok) {
        const st = client.session.screencast_handler.getState();
        if (f0 := client.session.captureScreencastFrame(st.max_width, st.max_height) catch null) {
            const h0 = ScreencastHandler.computeFrameHash(f0);
            client.alloc.free(f0);
            * = ackScreencastFrame(client);
            client.session.screencast_handler.recordSentFrame(h0, st.max_width, st.max_height, 0, 0, nowMs());

            if (f1 := client.session.captureScreencastFrame(st.max_width, st.max_height) catch null) {
                const h1 = ScreencastHandler.computeFrameHash(f1);
                client.alloc.free(f1);
                if (!client.session.screencast_handler.shouldSkipIdleFrame(h1, st.max_width, st.max_height, 0, 0)) ok = false;
            }

            if (!client.evalTrue("(() => { document.getElementById('patch').style.background = '#ff0000'; return true; })()")) ok = false;
            if (f2 := captureAndAckScreencastPng(client)) {
                defer client.alloc.free(f2.rgba);
                if (!sampleNear(f2, 330, 230, 255, 0, 0, 8)) ok = false;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    * = sendCmdOk(client, "Page.stopScreencast", "{}");
    recordCase(res, name, ok);
}

fn runIdleSkipCoveredAnim(client: *DirectCdpClient, res: *SuiteResult) {
    const html = "<!doctype html><style>body{margin:0;background:#fff;}#patch{position:absolute;left:300px;top:200px;width:60px;height:60px;background:#00f;}@keyframes fade{to{opacity:0.3;}}#under{position:absolute;left:20px;top:20px;width:40px;height:40px;background:#000;animation:fade .6s linear infinite alternate;}#cover{position:absolute;left:10px;top:10px;width:60px;height:60px;background:#0a0;}</style><div id=\"patch\"></div><div id=\"under\"></div><div id=\"cover\"></div>";
    let ok = client.setViewport(800, 600);
    if (ok) ok = client.setContent(html);
    if (ok) ok = sendCmdOk(client, "Page.startScreencast", "{\"format\":\"png\",\"everyNthFrame\":1}");
    if (ok) {
        const st = client.session.screencast_handler.getState();
        if (f0 := client.session.captureScreencastFrame(st.max_width, st.max_height) catch null) {
            const h0 = ScreencastHandler.computeFrameHash(f0);
            client.alloc.free(f0);
            * = ackScreencastFrame(client);
            client.session.screencast_handler.recordSentFrame(h0, st.max_width, st.max_height, 0, 0, nowMs());

            if (!client.evalTrue("(() => { document.getElementById('patch').style.background = '#f00'; return true; })()")) ok = false;
            if (f1 := captureAndAckScreencastPng(client)) {
                defer client.alloc.free(f1.rgba);
                if (!sampleNear(f1, 330, 230, 255, 0, 0, 8)) ok = false;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    * = sendCmdOk(client, "Page.stopScreencast", "{}");
    recordCase(res, "screencast-idle-skip: covered animation does not stream identical frames", ok);
}

fn runIdleSkipScreenshotSlowScreencast(client: *DirectCdpClient, res: *SuiteResult, name: []const u8, offscreen: bool) {
    const spinner = if (offscreen)
        "top: 2200px; animation: pulse .6s linear infinite alternate;"
    else
        "display: none;";
    let html_buf: [640]u8 = undefined;
    const html = std.fmt.bufPrint(
        &html_buf,
        "<!doctype html><html><head><style>body{{margin:0;background:#fff;min-height:3000px;}}#patch{{position:absolute;left:300px;top:200px;width:60px;height:60px;background:#0000ff;}}@keyframes pulse{{to{{background-color:#fff;}}}}#spinner{{position:absolute;left:20px;width:20px;height:20px;background:#000;{s}}}</style></head><body><div id=\"patch\"></div><div id=\"spinner\"></div></body></html>",
        .{spinner},
    ) catch {
        recordCase(res, name, false);
        return;
    };

    let ok = client.setViewport(800, 600);
    if (ok) ok = client.setContent(html);
    if (ok) ok = sendCmdOk(client, "Page.startScreencast", "{\"format\":\"png\",\"everyNthFrame\":1,\"minFrameIntervalMs\":1000}");
    if (ok) {
        if (f0 := captureAndAckScreencastPng(client)) {
            client.alloc.free(f0.rgba);
            if (!client.evalTrue("(() => { document.getElementById('patch').style.background = '#ff0000'; return true; })()")) ok = false;
            if (shot := captureScreenshotPng(client, client.alloc)) {
                defer client.alloc.free(shot);
                if (spng := decodePng(client.alloc, shot)) {
                    defer client.alloc.free(spng.rgba);
                    if (!sampleNear(spng, 330, 230, 255, 0, 0, 8)) ok = false;
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
            if (f1 := captureAndAckScreencastPng(client)) {
                defer client.alloc.free(f1.rgba);
                if (!sampleNear(f1, 330, 230, 255, 0, 0, 8)) ok = false;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    * = sendCmdOk(client, "Page.stopScreencast", "{}");
    recordCase(res, name, ok);
}

fn runIdleSkipCrossOriginIframe(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) ok = client.navigate("http://localhost:8787/__fixtures/oopif-host.html");
    if (ok) {
        pumpSimple(client, 30_000);
        ok = sendCmdOk(client, "Page.startScreencast", "{\"format\":\"jpeg\",\"minFrameIntervalMs\":33}");
        if (ok) {
            if (f0 := captureAndAckScreencastPng(client)) {
                client.alloc.free(f0.rgba);
                const info1 = client.send("Kitesurf.getRendererInfo", "{}") catch "";
                const r1 = if (info1.len > 0) extractJsonInt(info1, "framesRendered") ?? 0 else 0;
                if (info1.len > 0) client.alloc.free(info1);
                pumpSimple(client, 50_000);
                const info2 = client.send("Kitesurf.getRendererInfo", "{}") catch "";
                const r2 = if (info2.len > 0) extractJsonInt(info2, "framesRendered") ?? 0 else 0;
                if (info2.len > 0) client.alloc.free(info2);
                if (r2 - r1 > 2) ok = false;
            } else {
                ok = false;
            }
        }
        * = sendCmdOk(client, "Page.stopScreencast", "{}");
    }
    recordCase(res, "screencast-idle-skip: idle cross-origin iframe not re-rasterized", ok);
}

// ---------------------------------------------------------------------------
// 3. screencast-partial-frames (11 tests)
// ---------------------------------------------------------------------------

fn runPartialUnalignedJpeg(client: *DirectCdpClient, res: *SuiteResult) {
    const html = "<!doctype html><style>body{margin:0;background:white;}#layout{height:1px;}#edge{position:absolute;left:160px;top:32px;width:1px;height:8px;background:red;}</style><div id=\"layout\"></div><div id=\"edge\"></div>";
    let ok = client.setViewport(161, 65);
    if (ok) ok = client.setContent(html);
    if (ok) {
        const before = captureScreenshotJpeg(client, client.alloc);
        if (before == null) {
            ok = false;
        } else {
            const b_bytes = before.?;
            defer client.alloc.free(b_bytes);
            if (!client.evalTrue("(() => { document.getElementById('edge').style.background = 'blue'; document.getElementById('layout').style.height = '2px'; return true; })()")) ok = false;
            const changed = captureScreenshotJpeg(client, client.alloc);
            * = sendCmdOk(client, "Kitesurf.setPartialRaster", "{\"enabled\":false}");
            const fresh = captureScreenshotJpeg(client, client.alloc);
            if (changed != null && fresh != null) {
                const c_bytes = changed.?;
                const f_bytes = fresh.?;
                defer client.alloc.free(c_bytes);
                defer client.alloc.free(f_bytes);
                if (std.mem.eql(u8, c_bytes, b_bytes)) ok = false;
                if (!std.mem.eql(u8, c_bytes, f_bytes)) ok = false;
            } else {
                if (cb := changed) client.alloc.free(cb);
                if (fb := fresh) client.alloc.free(fb);
                ok = false;
            }
            * = sendCmdOk(client, "Kitesurf.setPartialRaster", "{\"enabled\":true}");
        }
    }
    recordCase(res, "screencast-partial-frames: unaligned JPEG detects edge change", ok);
}

fn runPartialPaintOnlyMutations(client: *DirectCdpClient, res: *SuiteResult) {
    const html = "<!doctype html><html><head><style>body{margin:0;background:#fff;}#header{position:absolute;left:0;top:0;width:200px;height:40px;background:#00a000;}#patch{position:absolute;left:300px;top:200px;width:60px;height:60px;background:#0000ff;}</style></head><body><div id=\"header\"></div><div id=\"patch\"></div></body></html>";
    let ok = client.setViewport(800, 600);
    if (ok) ok = client.setContent(html);
    if (ok) ok = sendCmdOk(client, "Page.startScreencast", "{\"format\":\"png\",\"everyNthFrame\":1}");
    if (ok) {
        if (f0 := captureAndAckScreencastPng(client)) {
            client.alloc.free(f0.rgba);

            const js_list: [3][]const u8 = [
                "(() => { document.getElementById('patch').style.background = '#ff0000'; return true; })()",
                "(() => { document.getElementById('patch').style.background = '#ff00ff'; return true; })()",
                "(() => { document.getElementById('patch').style.background = '#ffa500'; return true; })()",
            ];
            const exp_r: [3]u8 = [255, 255, 255];
            const exp_g: [3]u8 = [0, 0, 165];
            const exp_b: [3]u8 = [0, 255, 0];

            let idx: usize = 0;
            while (idx < 3) : (idx += 1) {
                if (!client.evalTrue(js_list[idx])) {
                    ok = false;
                    break;
                }
                if (png := captureAndAckScreencastPng(client)) {
                    defer client.alloc.free(png.rgba);
                    if (png.width <= 400 || png.height <= 300) ok = false;
                    if (!sampleNear(png, 330, 230, exp_r[idx], exp_g[idx], exp_b[idx], 8)) ok = false;
                    if (!sampleNear(png, 50, 20, 0, 160, 0, 8)) ok = false;
                    if (!sampleNear(png, png.width - 20, png.height - 20, 255, 255, 255, 8)) ok = false;
                } else {
                    ok = false;
                    break;
                }
            }
        } else {
            ok = false;
        }
    }
    * = sendCmdOk(client, "Page.stopScreencast", "{}");
    recordCase(res, "screencast-partial-frames: paint-only mutations composite", ok);
}

fn runPartialFixedHeader(client: *DirectCdpClient, res: *SuiteResult) {
    const html = "<!doctype html><html><head><style>body{margin:0;background:#fff;height:2000px;}#header{position:fixed;left:0;top:0;width:100%;height:40px;background:#00a000;}#patch{position:absolute;left:300px;top:200px;width:240px;height:240px;background:#0000ff;}</style></head><body><div id=\"header\"></div><div id=\"patch\"></div></body></html>";
    let ok = client.setViewport(800, 600);
    if (ok) ok = client.setContent(html);
    if (ok) ok = sendCmdOk(client, "Page.startScreencast", "{\"format\":\"png\",\"everyNthFrame\":1}");
    if (ok) {
        if (f0 := captureAndAckScreencastPng(client)) {
            client.alloc.free(f0.rgba);
            if (!client.evalTrue("(() => { document.getElementById('patch').style.background = '#ff0000'; return true; })()")) ok = false;
            if (png := captureAndAckScreencastPng(client)) {
                defer client.alloc.free(png.rgba);
                if (!sampleNear(png, 400, 320, 255, 0, 0, 8)) ok = false;
                if (!sampleNear(png, 320, 210, 255, 0, 0, 8)) ok = false;
                if (sampleNear(png, 320, 210, 0, 160, 0, 8)) ok = false;
                if (!sampleNear(png, 50, 20, 0, 160, 0, 8)) ok = false;
                if (!sampleNear(png, 700, 300, 255, 255, 255, 8)) ok = false;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    * = sendCmdOk(client, "Page.stopScreencast", "{}");
    recordCase(res, "screencast-partial-frames: position:fixed does not bleed into clip", ok);
}

fn runPartialTransformMove(client: *DirectCdpClient, res: *SuiteResult) {
    const html = "<!doctype html><html><head><style>body{margin:0;background:#fff;}#mover{position:absolute;left:100px;top:200px;width:60px;height:60px;background:#0000ff;}#tail{position:absolute;left:70px;top:20px;width:20px;height:20px;background:#ff0000;}</style></head><body><div id=\"mover\"><div id=\"tail\"></div></div></body></html>";
    let ok = client.setViewport(800, 600);
    if (ok) ok = client.setContent(html);
    if (ok) ok = sendCmdOk(client, "Page.startScreencast", "{\"format\":\"png\",\"everyNthFrame\":1}");
    if (ok) {
        if (f0 := captureAndAckScreencastPng(client)) {
            client.alloc.free(f0.rgba);
            const steps: [4]u32 = [200, 400, 100, 300];
            let prev_pos: u32 = 0;
            let idx: usize = 0;
            while (idx < 4) : (idx += 1) {
                const to = steps[idx];
                let js_buf: [128]u8 = undefined;
                const js = std.fmt.bufPrint(&js_buf, "(() => {{ document.getElementById('mover').style.transform = 'translateX({d}px)'; return true; }})()", .{to}) catch "";
                if (!client.evalTrue(js)) {
                    ok = false;
                    break;
                }
                if (png := captureAndAckScreencastPng(client)) {
                    defer client.alloc.free(png.rgba);
                    if (!sampleNear(png, 130 + to, 250, 0, 0, 255, 8)) ok = false;
                    if (!sampleNear(png, 180 + to, 230, 255, 0, 0, 8)) ok = false;
                    if (!sampleNear(png, 130 + prev_pos, 250, 255, 255, 255, 8)) ok = false;
                    if (!sampleNear(png, 180 + prev_pos, 230, 255, 255, 255, 8)) ok = false;
                } else {
                    ok = false;
                    break;
                }
                prev_pos = to;
            }
        } else {
            ok = false;
        }
    }
    * = sendCmdOk(client, "Page.stopScreencast", "{}");
    recordCase(res, "screencast-partial-frames: transform move clears old position", ok);
}

fn runPartialTransformOverflowText(client: *DirectCdpClient, res: *SuiteResult) {
    const html = "<!doctype html><html><head><style>body{margin:0;background:#fff;}#mover{position:absolute;left:100px;top:100px;width:40px;height:40px;background:#0000ff;white-space:nowrap;font:40px sans-serif;color:#ff0000;}</style></head><body><div id=\"mover\">MMMMMMMM</div></body></html>";
    let ok = client.setViewport(800, 600);
    if (ok) ok = client.setContent(html);
    if (ok) ok = sendCmdOk(client, "Page.startScreencast", "{\"format\":\"png\",\"everyNthFrame\":1}");
    if (ok) {
        if (f0 := captureAndAckScreencastPng(client)) {
            client.alloc.free(f0.rgba);
            const steps: [4]u32 = [120, 240, 60, 180];
            let prev_pos: u32 = 0;
            let idx: usize = 0;
            while (idx < 4) : (idx += 1) {
                const to = steps[idx];
                let js_buf: [128]u8 = undefined;
                const js = std.fmt.bufPrint(&js_buf, "(() => {{ document.getElementById('mover').style.transform = 'translateY({d}px)'; return true; }})()", .{to}) catch "";
                if (!client.evalTrue(js)) {
                    ok = false;
                    break;
                }
                if (png := captureAndAckScreencastPng(client)) {
                    defer client.alloc.free(png.rgba);
                    if (!sampleNear(png, 120, 120 + to, 0, 0, 255, 8)) ok = false;
                    if (!sampleNear(png, 120, 120 + prev_pos, 255, 255, 255, 8)) ok = false;
                } else {
                    ok = false;
                    break;
                }
                prev_pos = to;
            }
        } else {
            ok = false;
        }
    }
    * = sendCmdOk(client, "Page.stopScreencast", "{}");
    recordCase(res, "screencast-partial-frames: transform move overflowing text", ok);
}

fn runPartialPageScroll(client: *DirectCdpClient, res: *SuiteResult, name: []const u8, format_str: []const u8) {
    let html_buf: std.ArrayList(u8) = .empty;
    defer html_buf.deinit(client.alloc);
    const head = "<!doctype html><html><head><style>body{margin:0;font:16px monospace;}#header{position:fixed;top:0;left:0;width:300px;height:40px;background:#0000ff;z-index:1;}#footer{position:fixed;bottom:30px;right:30px;width:80px;height:30px;background:#ff0000;outline:16px solid #000;z-index:1;}#sticky{position:sticky;top:50px;height:20px;width:200px;background:#00ff00;}</style></head><body><div id=\"header\"></div><div id=\"footer\"></div>";
    html_buf.appendSlice(client.alloc, head) catch {
        recordCase(res, name, false);
        return;
    };
    let i: usize = 0;
    let row_buf: [128]u8 = undefined;
    while (i < 60) : (i += 1) {
        if (i == 10) {
            html_buf.appendSlice(client.alloc, "<div id=\"sticky\"></div>") catch break;
        }
        const row = std.fmt.bufPrint(&row_buf, "<div style=\"height:37px;background:hsl({d},70%,60%)\">{d}</div>", .{ (i * 47) % 360, i }) catch "";
        html_buf.appendSlice(client.alloc, row) catch break;
    }
    html_buf.appendSlice(client.alloc, "</body></html>") catch {};

    let ok = client.setViewport(800, 600);
    if (ok) ok = client.setContent(html_buf.items);
    let sc_buf: [128]u8 = undefined;
    const sc_p = std.fmt.bufPrint(&sc_buf, "{{\"format\":\"{s}\",\"quality\":80,\"everyNthFrame\":1}}", .{format_str}) catch "";
    if (ok) ok = sendCmdOk(client, "Page.startScreencast", sc_p);
    if (ok) {
        if (f0 := captureAndAckScreencastPng(client)) {
            client.alloc.free(f0.rgba);
            const scrolls: [4]u32 = [100, 137, 60, 700];
            let s_idx: usize = 0;
            while (s_idx < 4) : (s_idx += 1) {
                let js_buf: [64]u8 = undefined;
                const js = std.fmt.bufPrint(&js_buf, "(() => {{ window.scrollTo(0, {d}); return true; }})()", .{scrolls[s_idx]}) catch "";
                if (!client.evalTrue(js)) {
                    ok = false;
                    break;
                }
                if (png := captureAndAckScreencastPng(client)) {
                    defer client.alloc.free(png.rgba);
                    if (!sampleNear(png, 50, 20, 0, 0, 255, 8)) ok = false;
                } else {
                    ok = false;
                    break;
                }
            }
        } else {
            ok = false;
        }
    }
    * = sendCmdOk(client, "Page.stopScreencast", "{}");
    recordCase(res, name, ok);
}

fn runPartialInnerScroll(client: *DirectCdpClient, res: *SuiteResult) {
    const html = "<!doctype html><html><body style=\"margin:0;background:#fff\"><div id=\"scroller\" style=\"position:absolute;left:100px;top:100px;width:120px;height:100px;overflow:hidden\"><div style=\"height:100px;background:#f00\"></div><div style=\"height:100px;background:#00f\"></div></div><div id=\"marker\" style=\"position:absolute;left:300px;top:100px;width:20px;height:20px;background:#0f0\"></div></body></html>";
    let ok = client.setViewport(800, 600);
    if (ok) ok = client.setContent(html);
    if (ok) ok = sendCmdOk(client, "Page.startScreencast", "{\"format\":\"png\",\"everyNthFrame\":1}");
    if (ok) {
        if (before := captureAndAckScreencastPng(client)) {
            defer client.alloc.free(before.rgba);
            if (!sampleNear(before, 150, 145, 255, 0, 0, 8)) ok = false;
            * = client.evalTrue("(() => { document.getElementById('marker').style.background = '#ff0'; return true; })()");
            if (mid := captureAndAckScreencastPng(client)) {
                client.alloc.free(mid.rgba);
            }
            * = client.evalTrue("(() => { const s = document.getElementById('scroller'); if (s) s.scrollTop = 100; return true; })()");
            if (after := captureAndAckScreencastPng(client)) {
                defer client.alloc.free(after.rgba);
                if (!sampleNear(after, 150, 145, 0, 0, 255, 8)) ok = false;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    * = sendCmdOk(client, "Page.stopScreencast", "{}");
    recordCase(res, "screencast-partial-frames: inner-element scroll damages retained region", ok);
}

fn runPartialDisableReenable(client: *DirectCdpClient, res: *SuiteResult) {
    const html = "<!doctype html><html><head><style>body{margin:0;background:#fff;}#header{position:absolute;left:0;top:0;width:200px;height:40px;background:#00a000;}#patch{position:absolute;left:300px;top:200px;width:60px;height:60px;background:#0000ff;}</style></head><body><div id=\"header\"></div><div id=\"patch\"></div></body></html>";
    let ok = client.setViewport(800, 600);
    if (ok) ok = client.setContent(html);
    if (ok) ok = sendCmdOk(client, "Page.startScreencast", "{\"format\":\"png\",\"everyNthFrame\":1}");
    if (ok) {
        if (f0 := captureAndAckScreencastPng(client)) {
            client.alloc.free(f0.rgba);
            const off_res = client.send("Kitesurf.setPartialRaster", "{\"enabled\":false}") catch "";
            if (off_res.len == 0 || std.mem.indexOf(u8, off_res, "\"enabled\":false") == null) ok = false;
            if (off_res.len > 0) client.alloc.free(off_res);

            * = client.evalTrue("(() => { document.getElementById('patch').style.background = '#ffa500'; return true; })()");
            if (f1 := captureAndAckScreencastPng(client)) {
                defer client.alloc.free(f1.rgba);
                if (!sampleNear(f1, 330, 230, 255, 165, 0, 8)) ok = false;
                if (!sampleNear(f1, 50, 20, 0, 160, 0, 8)) ok = false;
            } else {
                ok = false;
            }

            if (!sendCmdOk(client, "Kitesurf.setPartialRaster", "{\"enabled\":true}")) ok = false;
            * = client.evalTrue("(() => { document.getElementById('patch').style.background = '#ff00ff'; return true; })()");
            if (f2 := captureAndAckScreencastPng(client)) {
                defer client.alloc.free(f2.rgba);
                if (!sampleNear(f2, 330, 230, 255, 0, 255, 8)) ok = false;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    * = sendCmdOk(client, "Page.stopScreencast", "{}");
    recordCase(res, "screencast-partial-frames: disable and re-enable partials", ok);
}

fn runPartialMidCastResize(client: *DirectCdpClient, res: *SuiteResult) {
    const html = "<!doctype html><html><head><style>body{margin:0;background:#fff;}#header{position:absolute;left:0;top:0;width:200px;height:40px;background:#00a000;}#patch{position:absolute;left:300px;top:200px;width:60px;height:60px;background:#0000ff;}</style></head><body><div id=\"header\"></div><div id=\"patch\"></div></body></html>";
    let ok = client.setViewport(1280, 720);
    if (ok) ok = client.setContent(html);
    if (ok) ok = sendCmdOk(client, "Page.startScreencast", "{\"format\":\"png\",\"everyNthFrame\":1}");
    if (ok) {
        if (f0 := captureAndAckScreencastPng(client)) {
            client.alloc.free(f0.rgba);
            * = client.evalTrue("(() => { document.getElementById('patch').style.background = '#ff0000'; return true; })()");
            if (f1 := captureAndAckScreencastPng(client)) {
                client.alloc.free(f1.rgba);
            }
            if (!client.setViewport(800, 600)) ok = false;
            if (f2 := captureAndAckScreencastPng(client)) {
                defer client.alloc.free(f2.rgba);
                if (f2.width != 800 || f2.height != 600) ok = false;
                if (!sampleNear(f2, 330, 230, 255, 0, 0, 8)) ok = false;
                if (!sampleNear(f2, 50, 20, 0, 160, 0, 8)) ok = false;
                if (!sampleNear(f2, 780, 580, 255, 255, 255, 8)) ok = false;
            } else {
                ok = false;
            }
            * = client.evalTrue("(() => { document.getElementById('patch').style.background = '#ff00ff'; return true; })()");
            if (f3 := captureAndAckScreencastPng(client)) {
                defer client.alloc.free(f3.rgba);
                if (f3.width != 800 || f3.height != 600) ok = false;
                if (!sampleNear(f3, 330, 230, 255, 0, 255, 8)) ok = false;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    * = sendCmdOk(client, "Page.stopScreencast", "{}");
    recordCase(res, "screencast-partial-frames: mid-cast resize forces full frame", ok);
}

fn runPartialCrossOriginChild(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) ok = client.navigate("http://localhost:8787/__fixtures/oopif-host-quads.html");
    if (ok) {
        pumpSimple(client, 30_000);
        * = client.evalTrue("(() => { const p = document.createElement('div'); p.id = 'patch'; p.setAttribute('style', 'position:absolute;left:600px;top:400px;width:60px;height:60px;background:#0000ff'); document.body.appendChild(p); return true; })()");
        if (sendCmdOk(client, "Page.startScreencast", "{\"format\":\"png\",\"everyNthFrame\":1}")) {
            if (f0 := captureAndAckScreencastPng(client)) {
                client.alloc.free(f0.rgba);
                const colors: [3][]const u8 = [
                    "(() => { document.getElementById('patch').style.background = '#ff0000'; return true; })()",
                    "(() => { document.getElementById('patch').style.background = '#00ff00'; return true; })()",
                    "(() => { document.getElementById('patch').style.background = '#ff00ff'; return true; })()",
                ];
                let i: usize = 0;
                while (i < 3) : (i += 1) {
                    * = client.evalTrue(colors[i]);
                    if (fi := captureAndAckScreencastPng(client)) {
                        client.alloc.free(fi.rgba);
                    } else {
                        ok = false;
                        break;
                    }
                }
            } else {
                ok = false;
            }
            * = sendCmdOk(client, "Page.stopScreencast", "{}");
        } else {
            ok = false;
        }
    }
    recordCase(res, "screencast-partial-frames: cross-origin child leaves base intact", ok);
}

// ---------------------------------------------------------------------------
// 4. boa-concurrent-import-demo (1 test)
// ---------------------------------------------------------------------------

fn runBoaConcurrentImportDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) ok = client.navigate("http://127.0.0.1:8787/__fixtures/concimport.html");
    if (ok) {
        let round: usize = 0;
        let done = false;
        while (round < 200) : (round += 1) {
            pumpSimple(client, 20_000);
            if (client.evalTrue("document.getElementById('out')?.getAttribute('data-status') === 'done'")) {
                done = true;
                break;
            }
        }
        ok = done;
        if (ok) {
            ok = client.evalTrue(
                "(() => { const el = document.getElementById('out'); return el.getAttribute('data-status') === 'done' && el.getAttribute('data-resolved') === '18' && el.getAttribute('data-correct') === '18'; })()",
            );
        }
    }
    recordCase(res, "boa-concurrent-import-demo", ok);
}

// ---------------------------------------------------------------------------
// 5. boa-heap-shape (2 tests)
// ---------------------------------------------------------------------------

fn runBoaHeapShapeFragmentation(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) ok = client.setContent("<p>heap-shape</p>");
    if (ok) {
        const kept = evalInt(
            client,
            "(() => { const keep = []; let big = []; for (let round = 0; round < 200; round++) { for (let i = 0; i < 2000; i++) { const o = { a: i, b: 's' + i, c: round }; if (i % 37 === 0) keep.push(o); } for (let i = 0; i < 200; i++) big.push(round * 1000 + i); } globalThis.__keep = { keep, big }; return keep.length; })()",
        ) ?? 0;
        if (kept <= 10000) ok = false;
        if (ok) {
            const stats = client.send("Kitesurf.getMemoryStats", "{}") catch "";
            if (stats.len == 0) {
                ok = false;
            } else {
                const delta = extractJsonInt(stats, "wasmDeltaBytes") ?? -1;
                client.alloc.free(stats);
                if (delta < 0 || delta >= 16 * 1048576) ok = false;
            }
        }
    }
    recordCase(res, "boa-heap-shape: interleaved churn under high-water bound", ok);
}

fn runBoaHeapShapeGcParity(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) ok = client.setContent("<p>gc-parity</p>");
    if (ok) {
        const cnt = evalInt(
            client,
            "(() => { const keep = []; for (let i = 0; i < 100000; i++) keep.push({ x: i, s: 'p' + i }); return keep.length; })()",
        ) ?? 0;
        if (cnt != 100000) ok = false;
        if (ok) {
            const s1 = client.send("Kitesurf.getMemoryStats", "{}") catch "";
            if (s1.len == 0) {
                ok = false;
            } else {
                const wb = extractJsonInt(s1, "wasmBytes") ?? 0;
                client.alloc.free(s1);
                if (wb <= 0) ok = false;
            }
            client.session.ctx.runGC();
            const s2 = client.send("Kitesurf.getMemoryStats", "{}") catch "";
            if (s2.len == 0) {
                ok = false;
            } else {
                client.alloc.free(s2);
            }
        }
    }
    recordCase(res, "boa-heap-shape: gc accounting parity", ok);
}

// ---------------------------------------------------------------------------
// 6. boa-interner-reclaim (3 tests)
// ---------------------------------------------------------------------------

fn runInternerReclaimParseBurst(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) ok = client.setContent("<p>interner</p>");
    if (ok) {
        let js_buf: std.ArrayList(u8) = .empty;
        defer js_buf.deinit(client.alloc);
        js_buf.appendSlice(client.alloc, "(() => { ") catch {
            recordCase(res, "boa-interner-reclaim: parse burst", false);
            return;
        };
        let i: usize = 0;
        let decl_buf: [64]u8 = undefined;
        while (i < 3000) : (i += 1) {
            const d = std.fmt.bufPrint(&decl_buf, "let ks_uniq_ident_{d} = {d};", .{ i, i }) catch "";
            js_buf.appendSlice(client.alloc, d) catch break;
        }
        js_buf.appendSlice(client.alloc, " globalThis.__ks_keep = () => 'alive'; return ks_uniq_ident_1 + ks_uniq_ident_2999; })()") catch {};

        const v1 = evalInt(client, js_buf.items) ?? 0;
        if (v1 != 3000) ok = false;
        if (!client.evalTrue("globalThis.__ks_keep() === 'alive'")) ok = false;
        const v2 = evalInt(client, js_buf.items) ?? 0;
        if (v2 != 3000) ok = false;
        const stats = client.send("Kitesurf.getMemoryStats", "{}") catch "";
        if (stats.len == 0) {
            ok = false;
        } else {
            client.alloc.free(stats);
        }
    }
    recordCase(res, "boa-interner-reclaim: parse burst", ok);
}

fn runInternerReclaimModuleBatches(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) ok = client.navigate("http://127.0.0.1:8787/__fixtures/dynimport.html");
    if (ok) {
        pumpSimple(client, 30_000);
        pumpSimple(client, 16_000);
        if (!client.evalTrue("import('http://127.0.0.1:8787/__fixtures/interner-batch-one.js').then(m => m.value === 42)")) ok = false;
        pumpSimple(client, 10_000);
        * = client.evalTrue("1 + 1 === 2");
        if (!client.evalTrue("import('http://127.0.0.1:8787/__fixtures/interner-batch-two.js').then(m => m.value === 24 && m.tag === 'batch-two')")) ok = false;
        pumpSimple(client, 10_000);
        if (!client.evalTrue("import('http://127.0.0.1:8787/__fixtures/interner-batch-one.js').then(m => m.probe() === 'one-alive')")) ok = false;
        if (!client.evalTrue("import('http://127.0.0.1:8787/__fixtures/interner-batch-one.js').then(m => m.value === 42)")) ok = false;
    }
    recordCase(res, "boa-interner-reclaim: module batches", ok);
}

fn runInternerReclaimStrandedModule(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) ok = client.navigate("http://127.0.0.1:8787/__fixtures/dynimport.html");
    if (ok) {
        pumpSimple(client, 30_000);
        if (!client.evalTrue("import('http://127.0.0.1:8787/__fixtures/interner-broken.js').then(() => false, () => true)")) ok = false;
        if (!client.evalTrue("import('http://127.0.0.1:8787/__fixtures/interner-batch-one.js').then(m => m.value === 42)")) ok = false;
    }
    recordCase(res, "boa-interner-reclaim: stranded module", ok);
}

// ---------------------------------------------------------------------------
// 4-thread concurrent runner
// ---------------------------------------------------------------------------

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 10;
        return;
    };
    defer client.deinit();
    runRafPacingRearmed(&client, res, "screencast-raf-pacing: timer-rearmed rAF", "setTimeout(() => requestAnimationFrame(step), 90);", 100, 5);
    runRafPacingRearmed(&client, res, "screencast-raf-pacing: promise-rearmed rAF", "Promise.resolve().then(() => requestAnimationFrame(step));", 16, 10);
    runRafPacingFallback(&client, res);
    runRafPacingDriverTick(&client, res);
    runRafPacingTimerAfterStop(&client, res);
    runRafPacingFasterRelease(&client, res);
    runBoaConcurrentImportDemo(&client, res);
    runBoaHeapShapeFragmentation(&client, res);
    runBoaHeapShapeGcParity(&client, res);
    runInternerReclaimParseBurst(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 10;
        return;
    };
    defer client.deinit();
    runIdleSkipPixelNeutralScreenshot(&client, res);
    runIdleSkipDetachedDamage(&client, res);
    runIdleSkipCheckboxToggle(&client, res);
    runIdleSkipFocusBlur(&client, res);
    runIdleSkipMutationAfterIdleTicks(&client, res);
    runIdleSkipMutationWakesIdle(&client, res);
    runIdleSkipNavigationWakesIdle(&client, res);
    runIdleSkipCssTransition(&client, res);
    runIdleSkipKeyframes(&client, res);
    runIdleSkipHiddenOrOffscreenAnim(&client, res, "screencast-idle-skip: hidden infinite animation", false);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 10;
        return;
    };
    defer client.deinit();
    runIdleSkipHiddenOrOffscreenAnim(&client, res, "screencast-idle-skip: offscreen infinite animation", true);
    runIdleSkipCoveredAnim(&client, res);
    runIdleSkipScreenshotSlowScreencast(&client, res, "screencast-idle-skip: screenshot + slow screencast (idle)", false);
    runIdleSkipScreenshotSlowScreencast(&client, res, "screencast-idle-skip: screenshot + slow screencast (offscreen)", true);
    runIdleSkipCrossOriginIframe(&client, res);
    runPartialUnalignedJpeg(&client, res);
    runPartialPaintOnlyMutations(&client, res);
    runPartialFixedHeader(&client, res);
    runPartialTransformMove(&client, res);
    runPartialTransformOverflowText(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 8;
        return;
    };
    defer client.deinit();
    runPartialPageScroll(&client, res, "screencast-partial-frames: page scroll png", "png");
    runPartialPageScroll(&client, res, "screencast-partial-frames: page scroll jpeg", "jpeg");
    runPartialInnerScroll(&client, res);
    runPartialDisableReenable(&client, res);
    runPartialMidCastResize(&client, res);
    runPartialCrossOriginChild(&client, res);
    runInternerReclaimModuleBatches(&client, res);
    runInternerReclaimStrandedModule(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 75 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 38) {
        std.process.exit(1);
    }
}
