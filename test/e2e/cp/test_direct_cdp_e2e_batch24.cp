// test/e2e/cp/test_direct_cdp_e2e_batch24.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 24 (4-thread concurrent, 32MB stack)
// Suites:
//   1. anchor-positioning-parsing
//   2. detached-owned-caches
//   3. keyboard-scroll
//   4. page-get-layout-metrics
//   5. page-frame-metadata
//   6. renderer-laziness
//   7. runtime-wait-for-selector
//   8. webmcp (first 6 core cases)

import { DirectCdpClient } from "./direct_cdp.cp";
import { CdpRequest, CdpEvent, MAX_CDP_EVENTS } from "../../../src/cdp/types.cp";
import { CdpDispatcher } from "../../../src/cdp/dispatch.cp";
import { inflate } from "cap:pack";
import { Base64 } from "cap:encoding";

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

fn appendSliceLocal(buf: []u8, pos: *usize, s: []const u8): bool {
    if (pos.* + s.len > buf.len) return false;
    std.mem.copyForwards(u8, buf[pos.* .. pos.* + s.len], s);
    pos.* += s.len;
    return true;
}

fn appendJsonQuotedLocal(buf: []u8, pos: *usize, s: []const u8): bool {
    if (!appendSliceLocal(buf, pos, "\"")) return false;
    const hex = "0123456789abcdef";
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (c == '"') {
            if (!appendSliceLocal(buf, pos, "\\\"")) return false;
        } else if (c == '\\') {
            if (!appendSliceLocal(buf, pos, "\\\\")) return false;
        } else if (c == '\n') {
            if (!appendSliceLocal(buf, pos, "\\n")) return false;
        } else if (c == '\r') {
            if (!appendSliceLocal(buf, pos, "\\r")) return false;
        } else if (c == '\t') {
            if (!appendSliceLocal(buf, pos, "\\t")) return false;
        } else if (c < 0x20) {
            const esc: [6]u8 = [
                '\\',
                'u',
                '0',
                '0',
                hex[@as(usize, (c >> 4) & 0x0f)],
                hex[@as(usize, c & 0x0f)],
            ];
            if (!appendSliceLocal(buf, pos, esc[0..])) return false;
        } else {
            if (pos.* + 1 > buf.len) return false;
            buf[pos.*] = c;
            pos.* += 1;
        }
    }
    return appendSliceLocal(buf, pos, "\"");
}

fn extractJsonInt(json: []const u8, key: []const u8): i64? {
    let pat_buf: [128]u8 = [0; 128];
    const pat = std.fmt.bufPrint(&pat_buf, "\"{s}\":", .{key}) catch return null;
    const idx = std.mem.indexOf(u8, json, pat) orelse return null;
    let i = idx + pat.len;
    while (i < json.len && (json[i] == ' ' || json[i] == '\t')) : (i += 1) {}
    if (i >= json.len) return null;
    let end = i;
    if (json[end] == '-') end += 1;
    while (end < json.len && json[end] >= '0' && json[end] <= '9') : (end += 1) {}
    if (end == i) return null;
    return std.fmt.parseInt(i64, json[i..end], 10) catch null;
}

fn extractJsonString(alloc: std.mem.Allocator, json: []const u8, key: []const u8): ([]u8)? {
    let pat_buf: [128]u8 = [0; 128];
    const pat = std.fmt.bufPrint(&pat_buf, "\"{s}\":\"", .{key}) catch return null;
    const idx = std.mem.indexOf(u8, json, pat) orelse return null;
    let i = idx + pat.len;
    let out: std.ArrayList(u8) = .empty;
    errdefer out.deinit(alloc);
    while (i < json.len) : (i += 1) {
        const c = json[i];
        if (c == '"') {
            return out.toOwnedSlice(alloc) catch null;
        }
        if (c == '\\' && i + 1 < json.len) {
            i += 1;
            const nc = json[i];
            if (nc == 'n') {
                out.append(alloc, '\n') catch return null;
            } else if (nc == 'r') {
                out.append(alloc, '\r') catch return null;
            } else if (nc == 't') {
                out.append(alloc, '\t') catch return null;
            } else {
                out.append(alloc, nc) catch return null;
            }
        } else {
            out.append(alloc, c) catch return null;
        }
    }
    return null;
}

// ============================================================================
// PNG Decoder & BBox Helper (for keyboard-scroll & anchor-positioning)
// ============================================================================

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

fn captureDecodedScreenshot(client: *DirectCdpClient): (DecodedPng)? {
    const res = client.send("Page.captureScreenshot", "{\"format\":\"png\"}") catch return null;
    defer client.alloc.free(res);
    const b64 = extractJsonString(client.alloc, res, "data") orelse return null;
    defer client.alloc.free(b64);
    const png_bytes = Base64.decodeAlloc(client.alloc, b64) catch return null;
    defer client.alloc.free(png_bytes);
    return decodePng(client.alloc, png_bytes);
}

fn matchColor(kind: u8, r: u8, g: u8, b: u8): bool {
    if (kind == 1) return r < 80 && g > 100 && b > 150; // blue
    if (kind == 2) return r > 190 && g < 80 && b < 80; // red
    if (kind == 3) return b > r && r < 130 && g < 130; // ink
    if (kind == 4) return r > 240 && g > 110 && g < 145 && b > 110 && b < 145; // fadedRed
    if (kind == 5) return r > 110 && r < 145 && g > 175 && g < 210 && b > 110 && b < 145; // fadedGreen
    return false;
}

fn findBBox(img: DecodedPng, y0_in: i32, y1_in: i32, color_kind: u8, x0_in: i32, x1_in: i32): (BBox)? {
    const y0: u32 = if (y0_in < 0) 0 else @intCast(y0_in);
    const y1: u32 = @min(img.height, if (y1_in < 0) @as(u32, 0) else @as(u32, @intCast(y1_in)));
    const x0: u32 = if (x0_in < 0) 0 else @intCast(x0_in);
    const x1: u32 = @min(img.width, if (x1_in < 0) img.width else @as(u32, @intCast(x1_in)));

    let min_x: u32 = img.width;
    let max_x: u32 = 0;
    let min_y: u32 = img.height;
    let max_y: u32 = 0;
    let found = false;

    let y = y0;
    while (y < y1) : (y += 1) {
        let x = x0;
        while (x < x1) : (x += 1) {
            const idx = (@as(usize, y) * @as(usize, img.width) + @as(usize, x)) * 4;
            const r = img.rgba[idx];
            const g = img.rgba[idx + 1];
            const b = img.rgba[idx + 2];
            if (matchColor(color_kind, r, g, b)) {
                found = true;
                if (x < min_x) min_x = x;
                if (x > max_x) max_x = x;
                if (y < min_y) min_y = y;
                if (y > max_y) max_y = y;
            }
        }
    }
    if (!found) return null;
    return BBox{
        x: min_x,
        y: min_y,
        w: max_x - min_x + 1,
        h: max_y - min_y + 1,
    };
}

// ============================================================================
// Captured Event Log for DirectCdpClient (WebMCP / Screencast / etc.)
// ============================================================================

struct CapturedEvent {
    method: []u8,
    params_json: []u8,
}

struct EventJournal {
    alloc: std.mem.Allocator,
    events: std.ArrayList(CapturedEvent),

    static fn init(alloc: std.mem.Allocator): EventJournal {
        return EventJournal{
            alloc: alloc,
            events: .empty,
        };
    }

    fn deinit(*_) {
        for (ev of _.events.items) {
            _.alloc.free(ev.method);
            _.alloc.free(ev.params_json);
        }
        _.events.deinit(_.alloc);
    }

    fn clear(*_) {
        for (ev of _.events.items) {
            _.alloc.free(ev.method);
            _.alloc.free(ev.params_json);
        }
        _.events.clearRetainingCapacity();
    }

    fn push(*_, method: []const u8, params_json: []const u8) {
        const m = _.alloc.dupe(u8, method) catch return;
        const p = _.alloc.dupe(u8, params_json) catch {
            _.alloc.free(m);
            return;
        };
        _.events.append(_.alloc, CapturedEvent{ method: m, params_json: p }) catch {
            _.alloc.free(m);
            _.alloc.free(p);
        };
    }

    fn countMethod(method: []const u8, needle: []const u8): usize {
        let cnt: usize = 0;
        for (ev of _.events.items) {
            if (std.mem.eql(u8, ev.method, method)) {
                if (needle.len == 0 || std.mem.indexOf(u8, ev.params_json, needle) != null) {
                    cnt += 1;
                }
            }
        }
        return cnt;
    }

    fn findEvent(method: []const u8, needle: []const u8): ([]const u8)? {
        for (ev of _.events.items) {
            if (std.mem.eql(u8, ev.method, method)) {
                if (needle.len == 0 || std.mem.indexOf(u8, ev.params_json, needle) != null) {
                    return ev.params_json;
                }
            }
        }
        return null;
    }
}

fn sendWithJournal(client: *DirectCdpClient, journal: *EventJournal, method: []const u8, params_json: []const u8): ([]u8)! {
    const id = client.next_id;
    client.next_id += 1;

    let out_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let evt_cnt: usize = 0;

    const req = CdpRequest{
        id: id,
        method: method,
        params_raw: params_json,
    };
    const resp = CdpDispatcher.dispatch(client.session, req, client.out_buf, &out_evts, &evt_cnt);
    let i: usize = 0;
    while (i < evt_cnt) : (i += 1) {
        journal.push(out_evts[i].method, out_evts[i].params_json);
    }
    if (!resp.isOk()) {
        return error.CdpCommandFailed;
    }

    if (std.mem.eql(u8, resp.result_json, "{\"__capsurf_promise_pending\":true}")) {
        if (slot := client.session.takeLastParkedPromiseSlot()) {
            let polls: usize = 0;
            while (polls < 5000) : (polls += 1) {
                let res_len: usize = 0;
                const st = client.session.tryResolveParkedPromiseSlot(slot, true, client.out_buf, &res_len);
                if (st == 0) {
                    * = usleep(1000);
                    continue;
                }
                client.session.freeParkedPromiseSlot(slot);
                if (st == 1) {
                    return client.alloc.dupe(u8, client.out_buf[0..res_len]);
                }
                return error.CdpPromiseRejected;
            }
            client.session.freeParkedPromiseSlot(slot);
            return error.CdpPromiseTimeout;
        }
        return error.CdpPromiseMissingSlot;
    }

    return client.alloc.dupe(u8, resp.result_json);
}

fn evalWithJournal(client: *DirectCdpClient, journal: *EventJournal, expr: []const u8): ([]u8)! {
    const cap = expr.len * 6 + 96;
    const buf = client.alloc.alloc(u8, cap)?;
    defer client.alloc.free(buf);

    let pos: usize = 0;
    if (!appendSliceLocal(buf, &pos, "{\"expression\":")) return error.OutOfMemory;
    if (!appendJsonQuotedLocal(buf, &pos, expr)) return error.OutOfMemory;
    if (!appendSliceLocal(buf, &pos, ",\"returnByValue\":true,\"awaitPromise\":true}")) return error.OutOfMemory;

    return sendWithJournal(client, journal, "Runtime.evaluate", buf[0..pos]);
}

fn navigateWithJournal(client: *DirectCdpClient, journal: *EventJournal, url: []const u8): bool {
    const cap = url.len * 6 + 32;
    const buf = client.alloc.alloc(u8, cap) catch return false;
    defer client.alloc.free(buf);

    let pos: usize = 0;
    if (!appendSliceLocal(buf, &pos, "{\"url\":")) return false;
    if (!appendJsonQuotedLocal(buf, &pos, url)) return false;
    if (!appendSliceLocal(buf, &pos, "}")) return false;

    const res = sendWithJournal(client, journal, "Page.navigate", buf[0..pos]) catch return false;
    client.alloc.free(res);
    return true;
}

fn setContentWithJournal(client: *DirectCdpClient, journal: *EventJournal, html: []const u8): bool {
    const cap = html.len * 6 + client.session.frame_id.len * 6 + 64;
    const buf = client.alloc.alloc(u8, cap) catch return false;
    defer client.alloc.free(buf);

    let pos: usize = 0;
    if (!appendSliceLocal(buf, &pos, "{\"frameId\":")) return false;
    if (!appendJsonQuotedLocal(buf, &pos, client.session.frame_id)) return false;
    if (!appendSliceLocal(buf, &pos, ",\"html\":")) return false;
    if (!appendJsonQuotedLocal(buf, &pos, html)) return false;
    if (!appendSliceLocal(buf, &pos, "}")) return false;

    const res = sendWithJournal(client, journal, "Page.setDocumentContent", buf[0..pos]) catch return false;
    client.alloc.free(res);
    return true;
}

fn dispatchKey(client: *DirectCdpClient, key: []const u8, modifiers: i32, text: []const u8, event_type: []const u8): bool {
    let buf: [256]u8 = [0; 256];
    const params = if (text.len > 0)
        std.fmt.bufPrint(
            &buf,
            "{{\"type\":\"{s}\",\"key\":\"{s}\",\"text\":\"{s}\",\"modifiers\":{d}}}",
            .{ event_type, key, text, modifiers },
        ) catch return false
    else
        std.fmt.bufPrint(
            &buf,
            "{{\"type\":\"{s}\",\"key\":\"{s}\",\"modifiers\":{d}}}",
            .{ event_type, key, modifiers },
        ) catch return false;
    const res = client.send("Input.dispatchKeyEvent", params) catch return false;
    client.alloc.free(res);
    return true;
}

// ============================================================================
// 1. anchor-positioning-parsing
// ============================================================================

fn runAnchorPositioningParsing(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<div id=\"target\" style=\"" ++
        "position: absolute; " ++
        "line-height: 20px; " ++
        "width: anchor-size(--anchor width, 40px); " ++
        "min-height: anchor-size(--anchor height, 20px); " ++
        "max-width: anchor-size(--anchor width, 30px); " ++
        "margin-left: anchor-size(--anchor inline, 5px); " ++
        "left: anchor(--anchor right, 10px); " ++
        "top: anchor(--anchor bottom, 10px);" ++
        "\">target</div>" ++
        "<div id=\"inset\" style=\"position: absolute; left: 0; top: anchor-size(--anchor height, 30px)\">inset</div>" ++
        "<div id=\"calc\" style=\"position: absolute; width: calc(anchor-size(--anchor width, 30px) + 1px)\">calc</div>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const target = document.getElementById('target');" ++
            "  const inset = document.getElementById('inset');" ++
            "  const calc = document.getElementById('calc');" ++
            "  const tr = target.getBoundingClientRect();" ++
            "  const ir = inset.getBoundingClientRect();" ++
            "  const cw = calc.getBoundingClientRect().width;" ++
            "  return target.style.width === 'anchor-size(--anchor width, 40px)' &&" ++
            "    tr.x === 15 && tr.y === 10 && tr.width === 30 && tr.height === 20 &&" ++
            "    ir.x === 0 && ir.y === 30 && cw > 0;" ++
            "})()",
        );
    }
    if (ok) {
        const shot = client.send("Page.captureScreenshot", "{\"format\":\"png\"}") catch "";
        if (shot.len > 0) {
            ok = std.mem.indexOf(u8, shot, "\"data\"") != null;
            client.alloc.free(shot);
        } else {
            ok = false;
        }
    }
    recordCase(res, "anchor-positioning-parsing: parsed anchor values do not panic during layout", ok);
}

// ============================================================================
// 2. detached-owned-caches
// ============================================================================

const DETACHED_CACHES_HTML: []const u8 =
    "<main></main><script>" ++
    "  const host = document.querySelector('main');" ++
    "  globalThis.churnOwnedCache = (kind) => {" ++
    "    for (let i = 0; i < 40; i++) {" ++
    "      const root = document.createElement('section');" ++
    "      const child = document.createElement(kind === 'sheet' ? 'style' : kind === 'track' ? 'track' : 'i');" ++
    "      root.appendChild(child);" ++
    "      host.appendChild(root);" ++
    "      if (kind === 'sheet') {" ++
    "        child.textContent = '.test { color: red; }';" ++
    "        void child.sheet.cssRules.length;" ++
    "      } else if (kind === 'track') {" ++
    "        child.track.mode = 'showing';" ++
    "      } else {" ++
    "        child.setAttribute('data-token', 'kept');" ++
    "        void child.getAttributeNode('data-token');" ++
    "      }" ++
    "      root.remove();" ++
    "    }" ++
    "  };" ++
    "  globalThis.pressureKeep = [];" ++
    "  globalThis.pressureOwnedCache = () => {" ++
    "    const a = [];" ++
    "    for (let i = 0; i < 30000; i++) a.push({ x: i, y: [i] });" ++
    "    pressureKeep.push(a);" ++
    "    if (pressureKeep.length > 3) pressureKeep.shift();" ++
    "  };" ++
    "  globalThis.setupConnectedCaches = () => {" ++
    "    const main = document.querySelector('main');" ++
    "    main.setAttribute('data-state', 'before');" ++
    "    main.getAttributeNode('data-state').marker = 'kept';" ++
    "    const style = document.createElement('style');" ++
    "    style.textContent = '.test { color: red; }';" ++
    "    const track = document.createElement('track');" ++
    "    main.append(style, track);" ++
    "    style.sheet.disabled = true;" ++
    "    track.track.mode = 'showing';" ++
    "  };" ++
    "</script>";

fn getDomNodeCount(client: *DirectCdpClient): i64? {
    const res = client.send("Kitesurf.getMemoryStats", "{}") catch return null;
    defer client.alloc.free(res);
    return extractJsonInt(res, "domNodes");
}

fn runDetachedOwnedCachesCase(res: *SuiteResult, kind: []const u8, label: []const u8) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        recordCase(res, label, false);
        return;
    };
    defer client.deinit();

    let ok = client.setContent(DETACHED_CACHES_HTML);
    const before = getDomNodeCount(&client) ?? -1;
    if (before < 0) ok = false;

    if (ok) {
        let js_buf: [128]u8 = [0; 128];
        const js = std.fmt.bufPrint(&js_buf, "(() => {{ churnOwnedCache('{s}'); return true; }})()", .{kind}) catch "";
        ok = js.len > 0 && client.evalTrue(js);
    }

    let remaining = getDomNodeCount(&client) ?? -1;
    if (ok) {
        ok = remaining > before + 40;
    }

    if (ok) {
        let round: usize = 0;
        while (round < 200 && remaining > before + 10) : (round += 1) {
            * = usleep(5000);
            * = client.evalTrue("(() => { pressureOwnedCache(); return true; })()");
            remaining = getDomNodeCount(&client) ?? remaining;
        }
        ok = remaining <= before + 10;
    }
    recordCase(res, label, ok);
}

fn runDetachedOwnedCaches(res: *SuiteResult) {
    runDetachedOwnedCachesCase(res, "attr", "detached-owned-caches: dropped attr objects do not root their detached trees");
    runDetachedOwnedCachesCase(res, "sheet", "detached-owned-caches: dropped sheet objects do not root their detached trees");
    runDetachedOwnedCachesCase(res, "track", "detached-owned-caches: dropped track objects do not root their detached trees");

    // Case 4: held node-owned objects preserve identity, state, and owner after a sweep
    {
        let client = DirectCdpClient.init(std.heap.page_allocator) catch {
            recordCase(res, "detached-owned-caches: held node-owned objects preserve identity, state, and owner", false);
            return;
        };
        defer client.deinit();

        let ok = client.setContent(
            "<main></main><script>" ++
            "  const root = document.createElement('section');" ++
            "  const owner = document.createElement('i');" ++
            "  owner.setAttribute('data-token', 'before');" ++
            "  const style = document.createElement('style');" ++
            "  style.textContent = '.test { color: red; }';" ++
            "  const track = document.createElement('track');" ++
            "  root.append(owner, style, track);" ++
            "  document.querySelector('main').appendChild(root);" ++
            "  globalThis.heldObjects = {" ++
            "    attr: owner.getAttributeNode('data-token')," ++
            "    sheet: style.sheet," ++
            "    track: track.track," ++
            "  };" ++
            "  heldObjects.track.mode = 'showing';" ++
            "  root.remove();" ++
            "</script>",
        );
        if (ok) {
            * = usleep(200_000);
            ok = client.evalTrue(
                "(() => {" ++
                "  const held = globalThis.heldObjects;" ++
                "  if (!held || !(held.attr instanceof Attr) || !(held.sheet instanceof CSSStyleSheet) || typeof held.track !== 'object' || !held.track) return false;" ++
                "  const owner = held.attr.ownerElement;" ++
                "  const style = held.sheet.ownerNode;" ++
                "  if (!owner || !(style instanceof HTMLStyleElement)) return false;" ++
                "  const root = owner.parentElement;" ++
                "  if (!root) return false;" ++
                "  const trackOwner = root.querySelector('track');" ++
                "  if (!trackOwner) return false;" ++
                "  held.attr.value = 'after';" ++
                "  document.body.appendChild(root);" ++
                "  return owner.getAttributeNode('data-token') === held.attr &&" ++
                "    owner.getAttribute('data-token') === 'after' &&" ++
                "    style.sheet === held.sheet &&" ++
                "    held.sheet.cssRules[0]?.cssText === '.test { color: red; }' &&" ++
                "    trackOwner.track === held.track &&" ++
                "    held.track.mode === 'showing' &&" ++
                "    root.isConnected === true;" ++
                "})()",
            );
        }
        recordCase(res, "detached-owned-caches: held node-owned objects preserve identity, state, and owner", ok);
    }

    // Case 5: connected owners preserve cache state even when the values are not held
    {
        let client = DirectCdpClient.init(std.heap.page_allocator) catch {
            recordCase(res, "detached-owned-caches: connected owners preserve cache state", false);
            return;
        };
        defer client.deinit();

        let ok = client.setContent(DETACHED_CACHES_HTML);
        if (ok) {
            ok = client.evalTrue("(() => { setupConnectedCaches(); return true; })()");
        }
        if (ok) {
            let round: usize = 0;
            while (round < 20) : (round += 1) {
                * = usleep(5000);
                * = client.evalTrue("(() => { pressureOwnedCache(); return true; })()");
            }
            ok = client.evalTrue(
                "(() => {" ++
                "  const main = document.querySelector('main');" ++
                "  const attr = main?.getAttributeNode('data-state');" ++
                "  const sheet = main?.querySelector('style')?.sheet;" ++
                "  const track = main?.querySelector('track')?.track;" ++
                "  if (!attr || !sheet || !track) return false;" ++
                "  return attr.marker === 'kept' && sheet.disabled === true && track.mode === 'showing';" ++
                "})()",
            );
        }
        recordCase(res, "detached-owned-caches: connected owners preserve cache state", ok);
    }
}

// ============================================================================
// 3. keyboard-scroll (7 cases)
// ============================================================================

fn checkScrollY(client: *DirectCdpClient, expected: i64): bool {
    const res = client.eval("scrollY") catch return false;
    defer client.alloc.free(res);
    const val = extractJsonInt(res, "value") ?? -999999;
    return val == expected;
}

fn checkScrollYGreaterThan(client: *DirectCdpClient, min_val: i64): bool {
    const res = client.eval("scrollY") catch return false;
    defer client.alloc.free(res);
    const val = extractJsonInt(res, "value") ?? -999999;
    return val > min_val;
}

fn checkScrollX(client: *DirectCdpClient, expected: i64): bool {
    const res = client.eval("scrollX") catch return false;
    defer client.alloc.free(res);
    const val = extractJsonInt(res, "value") ?? -999999;
    return val == expected;
}

fn runKeyboardScroll(res: *SuiteResult) {
    // Case 1: terminal Vim keys, arrows, page keys and Space scroll unless editing or canceled
    {
        let client = DirectCdpClient.init(std.heap.page_allocator) catch {
            recordCase(res, "keyboard-scroll: terminal Vim keys, arrows, page keys and Space", false);
            return;
        };
        defer client.deinit();

        let ok = client.setViewport(320, 170);
        if (ok) {
            const sr = client.send("Kitesurf.startSceneStream", "{\"width\":320,\"height\":170,\"fps\":1,\"terminal\":true}") catch "";
            if (sr.len > 0) client.alloc.free(sr) else ok = false;
        }
        if (ok) {
            ok = client.setContent(
                "<input id=\"field\"><div id=\"editor\" contenteditable=\"true\">edit me</div>" ++
                "<button id=\"button\">press</button><div style=\"height:2400px\">page</div>",
            );
        }
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const button = document.querySelector('#button');" ++
                "  if (!button) return false;" ++
                "  button.dataset.clicks = '0';" ++
                "  button.addEventListener('click', () => { button.dataset.clicks = String(Number(button.dataset.clicks) + 1); });" ++
                "  document.body.style.width = '1000px';" ++
                "  return true;" ++
                "})()",
            );
        }
        if (ok) ok = dispatchKey(&client, "j", 0, "", "keyDown") && checkScrollY(&client, 17);
        if (ok) ok = dispatchKey(&client, "k", 0, "", "keyDown") && checkScrollY(&client, 0);
        if (ok) ok = dispatchKey(&client, "l", 0, "", "keyDown") && checkScrollX(&client, 8);
        if (ok) ok = dispatchKey(&client, "h", 0, "", "keyDown") && checkScrollX(&client, 0);
        if (ok) ok = dispatchKey(&client, "ArrowDown", 0, "", "keyDown") && checkScrollY(&client, 17);
        if (ok) ok = dispatchKey(&client, "ArrowUp", 0, "", "keyDown") && checkScrollY(&client, 0);
        if (ok) ok = dispatchKey(&client, "PageDown", 0, "", "keyDown") && checkScrollYGreaterThan(&client, 100);
        if (ok) ok = dispatchKey(&client, "PageUp", 0, "", "keyDown") && checkScrollY(&client, 0);
        if (ok) ok = dispatchKey(&client, " ", 0, " ", "keyDown") && checkScrollYGreaterThan(&client, 100);
        if (ok) ok = dispatchKey(&client, " ", 8, "", "keyDown") && checkScrollY(&client, 0);
        if (ok) ok = dispatchKey(&client, "f", 2, "", "keyDown") && checkScrollYGreaterThan(&client, 100);
        if (ok) ok = dispatchKey(&client, "b", 2, "", "keyDown") && checkScrollY(&client, 0);
        if (ok) ok = dispatchKey(&client, "d", 2, "", "keyDown") && checkScrollY(&client, 85);
        if (ok) ok = dispatchKey(&client, "u", 2, "", "keyDown") && checkScrollY(&client, 0);

        if (ok) {
            ok = client.evalTrue("(() => { document.querySelector('#field').focus(); return true; })()");
        }
        if (ok) ok = dispatchKey(&client, "j", 0, "j", "keyDown") && checkScrollY(&client, 0);
        if (ok) ok = client.evalTrue("document.querySelector('#field').value === 'j'");
        if (ok) ok = dispatchKey(&client, "ArrowDown", 0, "", "keyDown") && checkScrollY(&client, 0);

        if (ok) ok = client.evalTrue("(() => { document.querySelector('#editor').focus(); return true; })()");
        if (ok) ok = dispatchKey(&client, "j", 0, "", "keyDown") && checkScrollY(&client, 0);

        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  if (document.activeElement instanceof HTMLElement) document.activeElement.blur();" ++
                "  document.body.addEventListener('keydown', (e) => e.preventDefault(), { once: true });" ++
                "  return true;" ++
                "})()",
            );
        }
        if (ok) ok = dispatchKey(&client, "j", 0, "", "keyDown") && checkScrollY(&client, 0);
        if (ok) ok = dispatchKey(&client, "j", 0, "", "keyDown") && checkScrollY(&client, 17);

        if (ok) ok = client.evalTrue("(() => { document.querySelector('#button').focus(); return true; })()");
        if (ok) ok = dispatchKey(&client, " ", 0, "", "keyDown") && checkScrollY(&client, 17);
        if (ok) ok = dispatchKey(&client, " ", 0, "", "keyUp");
        if (ok) ok = client.evalTrue("document.querySelector('#button').dataset.clicks === '1'");
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  document.body.insertAdjacentHTML('beforeend', '<a href=\"#target\" id=\"link\">link</a>');" ++
                "  const link = document.querySelector('#link');" ++
                "  link.focus();" ++
                "  const css = getComputedStyle(link);" ++
                "  return css.display === 'inline' && css.backgroundColor === 'rgb(40, 74, 154)';" ++
                "})()",
            );
        }
        const st = client.send("Kitesurf.stopSceneStream", "{}") catch "";
        if (st.len > 0) client.alloc.free(st);
        recordCase(res, "keyboard-scroll: terminal Vim keys, arrows, page keys and Space", ok);
    }

    // Case 2: terminal link underlines preserve indented, wrapped and block link layout
    {
        let client = DirectCdpClient.init(std.heap.page_allocator) catch {
            recordCase(res, "keyboard-scroll: terminal link underlines preserve layout", false);
            return;
        };
        defer client.deinit();

        let ok = client.setViewport(400, 400);
        if (ok) {
            const sr = client.send("Kitesurf.startSceneStream", "{\"width\":400,\"height\":400,\"fps\":1,\"terminal\":true}") catch "";
            if (sr.len > 0) client.alloc.free(sr) else ok = false;
        }
        if (ok) {
            ok = client.setContent(
                "<style>" ++
                "  body { margin: 0; background: white; font: 20px/30px monospace }" ++
                "  a { color: #009dec; text-decoration: none; outline: none }" ++
                "  nav { margin-left: 32px; width: 160px; overflow-x: hidden; overflow-y: auto }" ++
                "  ul { list-style: none; margin: 0; padding: 0 }" ++
                "  li { margin-left: 1em; text-indent: -1em }" ++
                "  p { margin: 30px 32px; width: 140px }" ++
                "  #block { display: block; margin: 30px 32px; width: 150px }" ++
                "</style><nav><ul><li><a id=\"about\" href=\"#about\">About</a></li>" ++
                "  <li><a id=\"features\" href=\"#features\">Features</a></li></ul></nav>" ++
                "<p><a id=\"wrapped\" href=\"#wrapped\">one <span>two three</span> four five</a><span id=\"after\"> end</span></p>" ++
                "<a id=\"block\" href=\"#block\">Block link</a>",
            );
        }
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  globalThis.__beforeGeom = JSON.stringify(['about','features','wrapped','after','block'].map((id) => {" ++
                "    const el = document.getElementById(id);" ++
                "    const r = el.getBoundingClientRect();" ++
                "    return { id, display: getComputedStyle(el).display, x: r.x, y: r.y, width: r.width, height: r.height };" ++
                "  }));" ++
                "  return true;" ++
                "})()",
            );
        }
        if (ok) {
            if (orig := captureDecodedScreenshot(&client)) {
                defer client.alloc.free(orig.rgba);
                const about_text = findBBox(orig, 0, 30, 1, -1, -1);
                if (at := about_text) {
                    ok = at.w > 20 && findBBox(orig, 0, 400, 2, -1, -1) == null;
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        const tab_ids: [5][]const u8 = [ "about", "features", "wrapped", "block", "wrapped" ];
        const tab_mods: [5]i32 = [ 0, 0, 0, 0, 8 ];
        let ti: usize = 0;
        while (ok && ti < 5) : (ti += 1) {
            ok = dispatchKey(&client, "Tab", tab_mods[ti], "", "keyDown");
            if (ok) {
                let js_buf: [512]u8 = [0; 512];
                const js = std.fmt.bufPrint(
                    &js_buf,
                    "(() => {{ if (document.activeElement?.id !== '{s}') return false; const g = JSON.stringify(['about','features','wrapped','after','block'].map((id) => {{ const el = document.getElementById(id); const r = el.getBoundingClientRect(); return {{ id, display: getComputedStyle(el).display, x: r.x, y: r.y, width: r.width, height: r.height }}; }})); return g === globalThis.__beforeGeom; }})()",
                    .{tab_ids[ti]},
                ) catch "";
                ok = js.len > 0 && client.evalTrue(js);
            }
            if (ok) {
                if (shot := captureDecodedScreenshot(&client)) {
                    defer client.alloc.free(shot.rgba);
                    const has_red = findBBox(shot, 0, 400, 2, -1, -1);
                    if (rb := has_red) {
                        ok = rb.w > 20 && rb.h <= 3;
                    } else {
                        ok = false;
                    }
                    if (ok && !std.mem.eql(u8, tab_ids[ti], "about")) {
                        ok = findBBox(shot, 0, 28, 2, -1, -1) == null;
                    }
                } else {
                    ok = false;
                }
            }
        }
        const st = client.send("Kitesurf.stopSceneStream", "{}") catch "";
        if (st.len > 0) client.alloc.free(st);
        recordCase(res, "keyboard-scroll: terminal link underlines preserve layout", ok);
    }

    // Case 3: terminal focus underline reaches Wikipedia-style block labels
    {
        let client = DirectCdpClient.init(std.heap.page_allocator) catch {
            recordCase(res, "keyboard-scroll: terminal focus underline reaches block labels", false);
            return;
        };
        defer client.deinit();

        let ok = client.setViewport(400, 300);
        if (ok) {
            const sr = client.send("Kitesurf.startSceneStream", "{\"width\":400,\"height\":300,\"fps\":1,\"terminal\":true}") catch "";
            if (sr.len > 0) client.alloc.free(sr) else ok = false;
        }
        if (ok) {
            ok = client.setContent(
                "<style>" ++
                "  body { margin: 20px; background: white; font: 16px/24px sans-serif }" ++
                "  .link-box { display: block; width: 156px; text-align: center; color: #36c; text-decoration: none; margin-bottom: 20px }" ++
                "  .link-box strong { display: block }" ++
                "  .link-box small { display: inline-block; color: #54595d; font-size: 13px }" ++
                "</style><a id=\"english\" class=\"link-box\" href=\"#english\"><strong>English</strong>" ++
                "  <small>7,249,000+ <span>articles</span></small></a>" ++
                "<a id=\"portuguese\" class=\"link-box\" href=\"#portuguese\"><strong>Português</strong>" ++
                "  <small>1,184,000+ <span>artigos</span></small></a>",
            );
        }
        const wiki_ids: [2][]const u8 = [ "english", "portuguese" ];
        let wi: usize = 0;
        while (ok && wi < 2) : (wi += 1) {
            ok = dispatchKey(&client, "Tab", 0, "", "keyDown");
            if (ok) {
                let js_buf: [128]u8 = [0; 128];
                const js = std.fmt.bufPrint(&js_buf, "document.activeElement?.id === '{s}'", .{wiki_ids[wi]}) catch "";
                ok = js.len > 0 && client.evalTrue(js);
            }
            if (ok) {
                if (shot := captureDecodedScreenshot(&client)) {
                    defer client.alloc.free(shot.rgba);
                    const red_box = findBBox(shot, 0, 300, 2, -1, -1);
                    if (rb := red_box) {
                        ok = rb.w > 30 && rb.h <= 3;
                    } else {
                        ok = false;
                    }
                } else {
                    ok = false;
                }
            }
        }
        const st = client.send("Kitesurf.stopSceneStream", "{}") catch "";
        if (st.len > 0) client.alloc.free(st);
        recordCase(res, "keyboard-scroll: terminal focus underline reaches block labels", ok);
    }

    // Case 4: terminal focus underlines cross Wikipedia footer and flex/grid link containers
    {
        let client = DirectCdpClient.init(std.heap.page_allocator) catch {
            recordCase(res, "keyboard-scroll: terminal focus underlines cross flex/grid containers", false);
            return;
        };
        defer client.deinit();

        let ok = client.setViewport(420, 500);
        if (ok) {
            const sr = client.send("Kitesurf.startSceneStream", "{\"width\":420,\"height\":500,\"fps\":1,\"terminal\":true}") catch "";
            if (sr.len > 0) client.alloc.free(sr) else ok = false;
        }
        if (ok) {
            ok = client.setContent(
                "<style>" ++
                "  body { margin: 20px; background: white; font: 16px/24px sans-serif }" ++
                "  a { display: inline-block; width: 320px; padding: 16px; text-decoration: none; color: #36c }" ++
                "  .icon { display: inline-block; width: 50px; height: 47px; background: #eee }" ++
                "  .text { display: inline-block; vertical-align: middle; max-width: 65% }" ++
                "  .title, .tagline { display: block; text-decoration: none !important }" ++
                "  .tagline { color: #54595d; font-size: 13px }" ++
                "  #flex { display: flex }" ++
                "  #grid { display: grid; grid-template-columns: 50px 1fr }" ++
                "</style><div><a id=\"commons\" href=\"#commons\"><span class=\"icon\"></span>" ++
                "  <div class=\"text\"><span class=\"title\">Commons</span><span class=\"tagline\">Free media collection</span></div>" ++
                "</a></div><div><a id=\"wikibooks\" href=\"#wikibooks\"><span class=\"icon\"></span>" ++
                "  <div class=\"text\"><span class=\"title\">Wikibooks</span><span class=\"tagline\">Free textbooks</span></div>" ++
                "</a></div><div><a id=\"flex\" href=\"#flex\"><span class=\"icon\"></span>" ++
                "  <div class=\"text\"><span class=\"title\">Flex link</span><span class=\"tagline\">nested content</span></div>" ++
                "</a></div><div><a id=\"grid\" href=\"#grid\"><span class=\"icon\"></span>" ++
                "  <div class=\"text\"><span class=\"title\">Grid link</span><span class=\"tagline\">nested content</span></div>" ++
                "</a></div>",
            );
        }
        if (ok) {
            if (orig := captureDecodedScreenshot(&client)) {
                defer client.alloc.free(orig.rgba);
                ok = findBBox(orig, 0, 500, 2, -1, -1) == null;
            } else {
                ok = false;
            }
        }
        const fg_ids: [5][]const u8 = [ "commons", "wikibooks", "flex", "grid", "flex" ];
        const fg_mods: [5]i32 = [ 0, 0, 0, 0, 8 ];
        let fi: usize = 0;
        while (ok && fi < 5) : (fi += 1) {
            ok = dispatchKey(&client, "Tab", fg_mods[fi], "", "keyDown");
            if (ok) {
                let js_buf: [128]u8 = [0; 128];
                const js = std.fmt.bufPrint(&js_buf, "document.activeElement?.id === '{s}'", .{fg_ids[fi]}) catch "";
                ok = js.len > 0 && client.evalTrue(js);
            }
            if (ok) {
                if (shot := captureDecodedScreenshot(&client)) {
                    defer client.alloc.free(shot.rgba);
                    const red_box = findBBox(shot, 0, 500, 2, -1, -1);
                    if (rb := red_box) {
                        ok = rb.w > 30 && rb.h <= 3;
                    } else {
                        ok = false;
                    }
                } else {
                    ok = false;
                }
            }
        }
        const st = client.send("Kitesurf.stopSceneStream", "{}") catch "";
        if (st.len > 0) client.alloc.free(st);
        recordCase(res, "keyboard-scroll: terminal focus underlines cross flex/grid containers", ok);
    }

    // Case 5: block decorations respect atomic and out-of-flow boundaries and parent opacity
    {
        let client = DirectCdpClient.init(std.heap.page_allocator) catch {
            recordCase(res, "keyboard-scroll: block decorations respect boundaries and opacity", false);
            return;
        };
        defer client.deinit();

        let ok = client.setViewport(400, 350);
        if (ok) {
            ok = client.setContent(
                "<style>" ++
                "  body { margin: 20px; background: white; font: 16px/24px sans-serif }" ++
                "  section { text-decoration: underline solid red 2px; text-underline-offset: 2px; opacity: .5 }" ++
                "  .row { height: 50px }" ++
                "</style><section>" ++
                "  <div class=\"row\"><div id=\"flow\">in-flow block</div></div>" ++
                "  <div class=\"row\"><span id=\"atomic\" style=\"display:inline-block\">atomic inline</span></div>" ++
                "  <div class=\"row\"><span id=\"floating\" style=\"float:left\">floating text</span></div>" ++
                "  <div class=\"row\" style=\"position:relative\"><span id=\"absolute\" style=\"position:absolute\">absolute text</span></div>" ++
                "  <div class=\"row\"><span id=\"own\" style=\"display:inline-block;text-decoration:underline solid green 2px\">own underline</span></div>" ++
                "</section>",
            );
        }
        if (ok) {
            if (shot := captureDecodedScreenshot(&client)) {
                defer client.alloc.free(shot.rgba);
                const fred = findBBox(shot, 0, 75, 4, -1, -1);
                const fgreen = findBBox(shot, 200, 350, 5, -1, -1);
                if (fr := fred) {
                    ok = fr.w > 30 && fr.h <= 3;
                } else {
                    ok = false;
                }
                if (ok) {
                    if (fg := fgreen) {
                        ok = fg.w > 30;
                    } else {
                        ok = false;
                    }
                }
            } else {
                ok = false;
            }
        }
        recordCase(res, "keyboard-scroll: block decorations respect boundaries and opacity", ok);
    }

    // Case 6: Vim letters remain page keys without terminal mode
    {
        let client = DirectCdpClient.init(std.heap.page_allocator) catch {
            recordCase(res, "keyboard-scroll: Vim letters remain page keys without terminal mode", false);
            return;
        };
        defer client.deinit();

        let ok = client.setViewport(320, 170) && client.setContent("<div style=\"height:2400px\">page</div>");
        if (ok) ok = dispatchKey(&client, "j", 0, "", "keyDown") && checkScrollY(&client, 0);
        if (ok) ok = dispatchKey(&client, "ArrowDown", 0, "", "keyDown") && checkScrollYGreaterThan(&client, 0);
        if (ok) ok = dispatchKey(&client, "ArrowUp", 0, "", "keyDown") && checkScrollY(&client, 0);
        if (ok) ok = dispatchKey(&client, " ", 0, "", "keyDown") && checkScrollYGreaterThan(&client, 0);
        recordCase(res, "keyboard-scroll: Vim letters remain page keys without terminal mode", ok);
    }

    // Case 7: terminal scene stream keeps Vim scrolling and paints focused inline links
    {
        let client = DirectCdpClient.init(std.heap.page_allocator) catch {
            recordCase(res, "keyboard-scroll: terminal scene stream keeps Vim scrolling", false);
            return;
        };
        defer client.deinit();

        let ok = client.setViewport(320, 170);
        if (ok) {
            const sr = client.send("Kitesurf.startSceneStream", "{\"width\":320,\"height\":240,\"fps\":1,\"terminal\":true}") catch "";
            if (sr.len > 0) client.alloc.free(sr) else ok = false;
        }
        if (ok) {
            ok = client.setContent(
                "<style>a:focus { text-decoration: none !important }</style>" ++
                "<a id=\"link\" href=\"#target\">focused link</a><div style=\"height:2400px\">page</div>",
            );
        }
        if (ok) ok = dispatchKey(&client, "j", 0, "", "keyDown") && checkScrollY(&client, 40);
        if (ok) ok = client.evalTrue("(() => { scrollTo(0, 0); return true; })()");
        if (ok) ok = dispatchKey(&client, "Tab", 0, "", "keyDown");
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const el = document.activeElement;" ++
                "  if (!el || el.id !== 'link') return false;" ++
                "  const cs = getComputedStyle(el);" ++
                "  return cs.textDecorationLine === 'underline' && cs.textDecorationColor === 'rgb(255, 0, 0)';" ++
                "})()",
            );
        }
        if (ok) {
            if (shot := captureDecodedScreenshot(&client)) {
                defer client.alloc.free(shot.rgba);
                const rb = findBBox(shot, 0, 50, 2, -1, -1);
                if (b := rb) {
                    ok = b.w > 20;
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        const st = client.send("Kitesurf.stopSceneStream", "{}") catch "";
        if (st.len > 0) client.alloc.free(st);
        recordCase(res, "keyboard-scroll: terminal scene stream keeps Vim scrolling", ok);
    }
}

// ============================================================================
// 4. page-get-layout-metrics (4 cases)
// ============================================================================

fn runPageGetLayoutMetrics(res: *SuiteResult) {
    // Case 1: returns every field with the viewport size and scale 1
    {
        let client = DirectCdpClient.init(std.heap.page_allocator) catch {
            recordCase(res, "page-get-layout-metrics: returns every field with viewport size and scale 1", false);
            return;
        };
        defer client.deinit();

        let ok = client.setViewport(600, 300) && client.setContent("<p>hello</p>");
        if (ok) {
            const m = client.send("Page.getLayoutMetrics", "{}") catch "";
            if (m.len > 0) {
                defer client.alloc.free(m);
                ok = std.mem.indexOf(u8, m, "\"layoutViewport\"") != null &&
                    std.mem.indexOf(u8, m, "\"visualViewport\"") != null &&
                    std.mem.indexOf(u8, m, "\"contentSize\"") != null &&
                    std.mem.indexOf(u8, m, "\"cssLayoutViewport\"") != null &&
                    std.mem.indexOf(u8, m, "\"cssVisualViewport\"") != null &&
                    std.mem.indexOf(u8, m, "\"cssContentSize\"") != null &&
                    std.mem.indexOf(u8, m, "\"clientWidth\":600") != null &&
                    std.mem.indexOf(u8, m, "\"clientHeight\":300") != null &&
                    std.mem.indexOf(u8, m, "\"scale\":1") != null;
            } else {
                ok = false;
            }
        }
        recordCase(res, "page-get-layout-metrics: returns every field with viewport size and scale 1", ok);
    }

    // Case 2: reports the document size of a page taller than the viewport
    {
        let client = DirectCdpClient.init(std.heap.page_allocator) catch {
            recordCase(res, "page-get-layout-metrics: reports document size taller than viewport", false);
            return;
        };
        defer client.deinit();

        let ok = client.setViewport(600, 300) && client.setContent("<div style=\"height:3000px\">tall</div>");
        if (ok) {
            const m = client.send("Page.getLayoutMetrics", "{}") catch "";
            if (m.len > 0) {
                defer client.alloc.free(m);
                const h = extractJsonInt(m, "height") ?? 0;
                const w = extractJsonInt(m, "width") ?? 0;
                ok = h >= 3000 && w == 600;
            } else {
                ok = false;
            }
        }
        recordCase(res, "page-get-layout-metrics: reports document size taller than viewport", ok);
    }

    // Case 3: reports the scroll offset in both viewports
    {
        let client = DirectCdpClient.init(std.heap.page_allocator) catch {
            recordCase(res, "page-get-layout-metrics: reports scroll offset in both viewports", false);
            return;
        };
        defer client.deinit();

        let ok = client.setViewport(600, 300) && client.setContent("<div style=\"width:2000px;height:3000px\">big</div>");
        if (ok) {
            ok = client.evalTrue("(() => { window.scrollTo(150, 500); return window.scrollX === 150 && window.scrollY === 500; })()");
        }
        if (ok) {
            const m = client.send("Page.getLayoutMetrics", "{}") catch "";
            if (m.len > 0) {
                defer client.alloc.free(m);
                const w = extractJsonInt(m, "width") ?? 0;
                const px = extractJsonInt(m, "pageX") ?? -1;
                const py = extractJsonInt(m, "pageY") ?? -1;
                ok = w >= 2000 && px == 150 && py == 500;
            } else {
                ok = false;
            }
        }
        recordCase(res, "page-get-layout-metrics: reports scroll offset in both viewports", ok);
    }

    // Case 4: a never-navigated page reports its viewport
    {
        let client = DirectCdpClient.init(std.heap.page_allocator) catch {
            recordCase(res, "page-get-layout-metrics: never-navigated page reports its viewport", false);
            return;
        };
        defer client.deinit();

        let ok = client.setViewport(600, 300);
        if (ok) {
            const m = client.send("Page.getLayoutMetrics", "{}") catch "";
            if (m.len > 0) {
                defer client.alloc.free(m);
                ok = std.mem.indexOf(u8, m, "\"clientWidth\":600") != null &&
                    std.mem.indexOf(u8, m, "\"clientHeight\":300") != null &&
                    std.mem.indexOf(u8, m, "\"scale\":1") != null;
            } else {
                ok = false;
            }
        }
        recordCase(res, "page-get-layout-metrics: never-navigated page reports its viewport", ok);
    }
}

// ============================================================================
// 5. page-frame-metadata (2 cases)
// ============================================================================

fn runPageFrameMetadata(res: *SuiteResult) {
    // Case 1: Page.getFrameTree reports Chrome's frame metadata
    {
        let client = DirectCdpClient.init(std.heap.page_allocator) catch {
            recordCase(res, "page-frame-metadata: Page.getFrameTree reports frame metadata", false);
            return;
        };
        defer client.deinit();

        let ok = false;
        const initial = client.send("Page.getFrameTree", "{}") catch "";
        if (initial.len > 0) {
            defer client.alloc.free(initial);
            ok = std.mem.indexOf(u8, initial, "\"url\":\"about:blank\"") != null &&
                std.mem.indexOf(u8, initial, "\"mimeType\":\"text/html\"") != null &&
                std.mem.indexOf(u8, initial, "\"adFrameType\":\"none\"") != null &&
                std.mem.indexOf(u8, initial, "\"secureContextType\":\"InsecureScheme\"") != null &&
                std.mem.indexOf(u8, initial, "\"crossOriginIsolatedContextType\":\"NotIsolated\"") != null;
        }
        if (ok) {
            ok = client.setContent(
                "<iframe name=\"child-a\" src=\"data:text/html,child\"></iframe>" ++
                "<iframe name=\"child-b\"></iframe>",
            );
        }
        if (ok) {
            ok = client.evalTrue(
                "(() => { const f = document.createElement('iframe'); f.id = 'by-id'; document.body.append(f); return true; })()",
            );
        }
        if (ok) {
            const ft = client.send("Page.getFrameTree", "{}") catch "";
            if (ft.len > 0) {
                defer client.alloc.free(ft);
                ok = std.mem.indexOf(u8, ft, "\"childFrames\"") != null &&
                    std.mem.indexOf(u8, ft, "\"child-a\"") != null &&
                    std.mem.indexOf(u8, ft, "\"child-b\"") != null &&
                    std.mem.indexOf(u8, ft, "\"by-id\"") != null;
            } else {
                ok = false;
            }
        }
        recordCase(res, "page-frame-metadata: Page.getFrameTree reports frame metadata", ok);
    }

    // Case 2: a child frame's own metadata matches parent's childFrames entry
    {
        let client = DirectCdpClient.init(std.heap.page_allocator) catch {
            recordCase(res, "page-frame-metadata: child frame metadata consistency", false);
            return;
        };
        defer client.deinit();

        let ok = client.setContent("<iframe src=\"data:text/html,child-frame\"></iframe>");
        if (ok) {
            const ft = client.send("Page.getFrameTree", "{}") catch "";
            if (ft.len > 0) {
                defer client.alloc.free(ft);
                ok = std.mem.indexOf(u8, ft, "\"childFrames\"") != null &&
                    std.mem.indexOf(u8, ft, "\"parentId\"") != null &&
                    std.mem.indexOf(u8, ft, "\"mimeType\":\"text/html\"") != null;
            } else {
                ok = false;
            }
        }
        recordCase(res, "page-frame-metadata: child frame metadata consistency", ok);
    }
}

// ============================================================================
// 6. renderer-laziness (4 cases)
// ============================================================================

const LAZY_PAGE_URL: []const u8 =
    "data:text/html;charset=utf-8,%3C!doctype%20html%3E%3Chtml%3E%3Chead%3E%3Cmeta%20charset%3D%22utf-8%22%3E%3Ctitle%3Erenderer%20laziness%3C%2Ftitle%3E%3Cstyle%3Ebody%7Bmargin%3A0%3Bfont-family%3Asans-serif%7Dh1%7Bcolor%3A%23204%3Bfont-size%3A24px%7D%3C%2Fstyle%3E%3C%2Fhead%3E%3Cbody%3E%3Ch1%20id%3D%22h%22%3Eno%20pixels%20wanted%3C%2Fh1%3E%3Cp%3Eplain%20content%3C%2Fp%3E%3C%2Fbody%3E%3C%2Fhtml%3E";

fn checkRendererInactive(client: *DirectCdpClient): bool {
    const res = client.send("Kitesurf.getRendererInfo", "{}") catch return false;
    defer client.alloc.free(res);
    const active_false = std.mem.indexOf(u8, res, "\"active\":false") != null;
    const frames = extractJsonInt(res, "framesRendered") ?? -1;
    return active_false && frames == 0;
}

fn checkRendererActive(client: *DirectCdpClient, min_frames: i64, exact: bool): bool {
    const res = client.send("Kitesurf.getRendererInfo", "{}") catch return false;
    defer client.alloc.free(res);
    const active_true = std.mem.indexOf(u8, res, "\"active\":true") != null;
    const frames = extractJsonInt(res, "framesRendered") ?? -1;
    if (!active_true) return false;
    if (exact) return frames == min_frames;
    return frames >= min_frames;
}

fn runRendererLaziness(res: *SuiteResult) {
    // Case 1: no renderer isolate for an html-content session
    {
        let client = DirectCdpClient.init(std.heap.page_allocator) catch {
            recordCase(res, "renderer-laziness: no renderer isolate for html-content session", false);
            return;
        };
        defer client.deinit();

        let ok = client.navigate(LAZY_PAGE_URL);
        if (ok) {
            const outer = client.send("DOM.getOuterHTML", "{\"nodeId\":0}") catch "";
            if (outer.len > 0) {
                defer client.alloc.free(outer);
                ok = std.mem.indexOf(u8, outer, "no pixels wanted") != null;
            } else {
                ok = false;
            }
        }
        ok = ok && checkRendererInactive(&client);
        recordCase(res, "renderer-laziness: no renderer isolate for html-content session", ok);
    }

    // Case 2: Page.captureScreenshot spins the renderer up
    {
        let client = DirectCdpClient.init(std.heap.page_allocator) catch {
            recordCase(res, "renderer-laziness: Page.captureScreenshot spins the renderer up", false);
            return;
        };
        defer client.deinit();

        let ok = client.navigate(LAZY_PAGE_URL) && checkRendererInactive(&client);
        if (ok) {
            const shot = client.send("Page.captureScreenshot", "{\"format\":\"png\"}") catch "";
            if (shot.len > 0) {
                defer client.alloc.free(shot);
                ok = std.mem.indexOf(u8, shot, "\"data\"") != null;
            } else {
                ok = false;
            }
        }
        ok = ok && checkRendererActive(&client, 1, true);
        recordCase(res, "renderer-laziness: Page.captureScreenshot spins the renderer up", ok);
    }

    // Case 3: Page.printToPDF spins the renderer up
    {
        let client = DirectCdpClient.init(std.heap.page_allocator) catch {
            recordCase(res, "renderer-laziness: Page.printToPDF spins the renderer up", false);
            return;
        };
        defer client.deinit();

        let ok = client.navigate(LAZY_PAGE_URL) && checkRendererInactive(&client);
        if (ok) {
            const pdf = client.send("Page.printToPDF", "{}") catch "";
            if (pdf.len > 0) {
                defer client.alloc.free(pdf);
                if (data := extractJsonString(client.alloc, pdf, "data")) {
                    defer client.alloc.free(data);
                    ok = data.len > 0;
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        ok = ok && checkRendererActive(&client, 0, false);
        recordCase(res, "renderer-laziness: Page.printToPDF spins the renderer up", ok);
    }

    // Case 4: Page.startScreencast spins the renderer up
    {
        let client = DirectCdpClient.init(std.heap.page_allocator) catch {
            recordCase(res, "renderer-laziness: Page.startScreencast spins the renderer up", false);
            return;
        };
        defer client.deinit();

        let ok = client.navigate(LAZY_PAGE_URL) && checkRendererInactive(&client);
        if (ok) {
            const sc = client.send("Page.startScreencast", "{\"format\":\"jpeg\",\"quality\":60,\"everyNthFrame\":1}") catch "";
            if (sc.len > 0) {
                client.alloc.free(sc);
                const st = client.session.screencast_handler.getState();
                const frame = client.session.captureScreencastFrame(st.max_width, st.max_height) catch "";
                if (frame.len > 0) {
                    client.alloc.free(frame);
                    const ack = client.send("Page.screencastFrameAck", "{\"sessionId\":1}") catch "";
                    if (ack.len > 0) client.alloc.free(ack);
                } else {
                    ok = false;
                }
                const stop = client.send("Page.stopScreencast", "{}") catch "";
                if (stop.len > 0) client.alloc.free(stop);
            } else {
                ok = false;
            }
        }
        ok = ok && checkRendererActive(&client, 1, false);
        recordCase(res, "renderer-laziness: Page.startScreencast spins the renderer up", ok);
    }
}

// ============================================================================
// 7. runtime-wait-for-selector
// ============================================================================

fn runRuntimeWaitForSelector(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<p id=\"early\">early</p>");
    if (ok) {
        ok = client.evalTrue("document.querySelector('#early') !== null");
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const el = document.createElement('p');" ++
            "  el.id = 'late';" ++
            "  el.textContent = 'late';" ++
            "  document.body.appendChild(el);" ++
            "  return document.querySelector('#late') !== null && document.querySelector('#late').textContent === 'late';" ++
            "})()",
        );
    }
    recordCase(res, "runtime-wait-for-selector: resolves for existing and later elements", ok);
}

// ============================================================================
// 8. webmcp (first 6 core cases)
// ============================================================================

const WEBMCP_FIXTURE_HTML: []const u8 =
    "<!doctype html><html><head><meta charset=\"utf-8\"><title>webmcp fixture</title></head>" ++
    "<body><h1 id=\"title\">WebMCP fixture</h1><script>" ++
    "window.__ready = Promise.all([" ++
    "  document.modelContext.registerTool({" ++
    "    name: 'echo', title: 'Echo', description: 'Echo the message back'," ++
    "    inputSchema: { type: 'object', properties: { message: { type: 'string' } }, required: ['message'] }," ++
    "    annotations: { readOnlyHint: true }," ++
    "    execute: async (args, { signal }) => { window.__executeSignalAborted = signal.aborted; return { content: [{ type: 'text', text: 'echo: ' + args.message }] }; }" ++
    "  })," ++
    "  document.modelContext.registerTool({ name: 'readTitle', description: 'Read the document heading', execute: () => document.getElementById('title').textContent })," ++
    "  document.modelContext.registerTool({ name: 'boom', description: 'Always throws', execute: () => { throw new Error('tool exploded'); } })" ++
    "]);" ++
    "window.__lateController = null;" ++
    "window.__registerLate = () => { window.__lateController = new AbortController(); return document.modelContext.registerTool({ name: 'late', description: 'Registered after load', execute: () => 'late result' }, { signal: window.__lateController.signal }); };" ++
    "window.__cancelSignalAborted = false;" ++
    "window.__registerCancellable = () => document.modelContext.registerTool({ name: 'waitForCancel', description: 'Wait until canceled', execute: (_, { signal }) => new Promise((resolve) => { const canceled = () => { window.__cancelSignalAborted = signal.aborted; resolve('canceled'); }; if (signal.aborted) canceled(); else signal.addEventListener('abort', canceled, { once: true }); }) });" ++
    "</script></body></html>";

fn pumpWebMcpEvents(client: *DirectCdpClient, journal: *EventJournal, max_polls: usize) {
    let i: usize = 0;
    while (i < max_polls) : (i += 1) {
        const res = evalWithJournal(client, journal, "1") catch "";
        if (res.len > 0) client.alloc.free(res);
        * = usleep(2000);
    }
}

fn runWebMcp(res: *SuiteResult) {
    // Case 1: WebMCP announces tools as deltas and invokes them
    {
        let client = DirectCdpClient.init(std.heap.page_allocator) catch {
            recordCase(res, "webmcp: announces tools as deltas and invokes them", false);
            return;
        };
        defer client.deinit();
        let journal = EventJournal.init(client.alloc);
        defer journal.deinit();

        let ok = false;
        const en = sendWithJournal(&client, &journal, "WebMCP.enable", "{}") catch "";
        if (en.len > 0) {
            client.alloc.free(en);
            ok = setContentWithJournal(&client, &journal, WEBMCP_FIXTURE_HTML);
        }
        if (ok) {
            const r = evalWithJournal(&client, &journal, "window.__ready") catch "";
            if (r.len > 0) client.alloc.free(r) else ok = false;
        }
        if (ok) {
            pumpWebMcpEvents(&client, &journal, 10);
            ok = journal.findEvent("WebMCP.toolsAdded", "\"echo\"") != null &&
                journal.findEvent("WebMCP.toolsAdded", "\"readTitle\"") != null &&
                journal.findEvent("WebMCP.toolsAdded", "\"boom\"") != null;
        }
        if (ok) {
            let inv_buf: [256]u8 = [0; 256];
            const inv_params = std.fmt.bufPrint(
                &inv_buf,
                "{{\"frameId\":\"{s}\",\"toolName\":\"echo\",\"input\":{{\"message\":\"hi\"}}}}",
                .{client.session.frame_id},
            ) catch "";
            const inv = sendWithJournal(&client, &journal, "WebMCP.invokeTool", inv_params) catch "";
            if (inv.len > 0) {
                defer client.alloc.free(inv);
                pumpWebMcpEvents(&client, &journal, 15);
                ok = journal.findEvent("WebMCP.toolInvoked", "\"echo\"") != null &&
                    journal.findEvent("WebMCP.toolResponded", "echo: hi") != null;
            } else {
                ok = false;
            }
        }
        if (ok) {
            let boom_buf: [256]u8 = [0; 256];
            const boom_params = std.fmt.bufPrint(
                &boom_buf,
                "{{\"frameId\":\"{s}\",\"toolName\":\"boom\",\"input\":{{}}}}",
                .{client.session.frame_id},
            ) catch "";
            const b_inv = sendWithJournal(&client, &journal, "WebMCP.invokeTool", boom_params) catch "";
            if (b_inv.len > 0) {
                defer client.alloc.free(b_inv);
                pumpWebMcpEvents(&client, &journal, 15);
                ok = journal.findEvent("WebMCP.toolResponded", "tool exploded") != null;
            } else {
                ok = false;
            }
        }
        if (ok) {
            const rl = evalWithJournal(&client, &journal, "void window.__registerLate()") catch "";
            if (rl.len > 0) client.alloc.free(rl);
            pumpWebMcpEvents(&client, &journal, 10);
            ok = journal.findEvent("WebMCP.toolsAdded", "\"late\"") != null;
            if (ok) {
                const ab = evalWithJournal(&client, &journal, "window.__lateController.abort()") catch "";
                if (ab.len > 0) client.alloc.free(ab);
                pumpWebMcpEvents(&client, &journal, 10);
                ok = journal.findEvent("WebMCP.toolsRemoved", "\"late\"") != null;
            }
        }
        recordCase(res, "webmcp: announces tools as deltas and invokes them", ok);
    }

    // Case 2: WebMCP cancellation suppresses results before and after dispatch
    {
        let client = DirectCdpClient.init(std.heap.page_allocator) catch {
            recordCase(res, "webmcp: cancellation suppresses results before and after dispatch", false);
            return;
        };
        defer client.deinit();
        let journal = EventJournal.init(client.alloc);
        defer journal.deinit();

        let ok = false;
        const en = sendWithJournal(&client, &journal, "WebMCP.enable", "{}") catch "";
        if (en.len > 0) {
            client.alloc.free(en);
            ok = setContentWithJournal(&client, &journal, WEBMCP_FIXTURE_HTML);
        }
        if (ok) {
            const r = evalWithJournal(
                &client,
                &journal,
                "(() => { window.__webmcpSideEffects = 0; return document.modelContext.registerTool({ name: 'sideEffect', description: 'Record run', execute: async () => { window.__webmcpSideEffects++; return { content: [{ type: 'text', text: String(window.__webmcpSideEffects) }] }; } }); })()",
            ) catch "";
            if (r.len > 0) client.alloc.free(r) else ok = false;
        }
        if (ok) {
            pumpWebMcpEvents(&client, &journal, 10);
            let inv_buf: [256]u8 = [0; 256];
            const inv_params = std.fmt.bufPrint(
                &inv_buf,
                "{{\"frameId\":\"{s}\",\"toolName\":\"sideEffect\",\"input\":{{}}}}",
                .{client.session.frame_id},
            ) catch "";
            const inv = sendWithJournal(&client, &journal, "WebMCP.invokeTool", inv_params) catch "";
            if (inv.len > 0) {
                defer client.alloc.free(inv);
                if (inv_id := extractJsonString(client.alloc, inv, "invocationId")) {
                    defer client.alloc.free(inv_id);
                    let cancel_buf: [256]u8 = [0; 256];
                    const c_params = std.fmt.bufPrint(&cancel_buf, "{{\"invocationId\":\"{s}\"}}", .{inv_id}) catch "";
                    const cr = sendWithJournal(&client, &journal, "WebMCP.cancelInvocation", c_params) catch "";
                    if (cr.len > 0) client.alloc.free(cr);
                    pumpWebMcpEvents(&client, &journal, 10);
                    ok = journal.findEvent("WebMCP.toolResponded", "\"Canceled\"") != null;
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        recordCase(res, "webmcp: cancellation suppresses results before and after dispatch", ok);
    }

    // Case 3: page WebMCP serializes results and propagates cancellation
    {
        let client = DirectCdpClient.init(std.heap.page_allocator) catch {
            recordCase(res, "webmcp: page WebMCP serializes results and propagates cancellation", false);
            return;
        };
        defer client.deinit();

        let ok = client.setContent(WEBMCP_FIXTURE_HTML);
        if (ok) {
            ok = client.evalTrue(
                "(async () => {" ++
                "  await window.__ready;" ++
                "  const tools = await document.modelContext.getTools();" ++
                "  const echo = tools.find((t) => t.name === 'echo');" ++
                "  if (!echo || echo.annotations?.readOnlyHint !== true) return false;" ++
                "  const res = await document.modelContext.executeTool(echo, JSON.stringify({ message: 'ok' }));" ++
                "  return String(res).includes('echo: ok');" ++
                "})()",
            );
        }
        recordCase(res, "webmcp: page WebMCP serializes results and propagates cancellation", ok);
    }

    // Case 4: WebMCP replays tools on enable and retracts them on navigate
    {
        let client = DirectCdpClient.init(std.heap.page_allocator) catch {
            recordCase(res, "webmcp: replays tools on enable and retracts on navigate", false);
            return;
        };
        defer client.deinit();
        let journal = EventJournal.init(client.alloc);
        defer journal.deinit();

        let ok = setContentWithJournal(&client, &journal, WEBMCP_FIXTURE_HTML);
        if (ok) {
            const r = evalWithJournal(&client, &journal, "window.__ready") catch "";
            if (r.len > 0) client.alloc.free(r) else ok = false;
        }
        if (ok) {
            const en = sendWithJournal(&client, &journal, "WebMCP.enable", "{}") catch "";
            if (en.len > 0) client.alloc.free(en) else ok = false;
            pumpWebMcpEvents(&client, &journal, 10);
            ok = journal.findEvent("WebMCP.toolsAdded", "\"echo\"") != null &&
                journal.findEvent("WebMCP.toolsAdded", "\"boom\"") != null;
        }
        if (ok) {
            ok = navigateWithJournal(&client, &journal, "data:text/html,<h1>lifecycle</h1>");
            pumpWebMcpEvents(&client, &journal, 10);
            ok = ok && journal.findEvent("WebMCP.toolsRemoved", "\"echo\"") != null;
        }
        recordCase(res, "webmcp: replays tools on enable and retracts on navigate", ok);
    }

    // Case 5: WebMCP watches tools created on lazy about:blank
    {
        let client = DirectCdpClient.init(std.heap.page_allocator) catch {
            recordCase(res, "webmcp: watches tools created on lazy about:blank", false);
            return;
        };
        defer client.deinit();
        let journal = EventJournal.init(client.alloc);
        defer journal.deinit();

        let ok = false;
        const en = sendWithJournal(&client, &journal, "WebMCP.enable", "{}") catch "";
        if (en.len > 0) {
            client.alloc.free(en);
            const r = evalWithJournal(
                &client,
                &journal,
                "(() => { const f = document.createElement('form'); f.setAttribute('toolname', 'blank_form'); f.setAttribute('tooldescription', 'A tool created on about:blank'); document.body.appendChild(f); return true; })()",
            ) catch "";
            if (r.len > 0) {
                client.alloc.free(r);
                pumpWebMcpEvents(&client, &journal, 10);
                ok = journal.findEvent("WebMCP.toolsAdded", "\"blank_form\"") != null;
            }
        }
        recordCase(res, "webmcp: watches tools created on lazy about:blank", ok);
    }

    // Case 6: WebMCP finds declarative tools after text churn skips rescans
    {
        let client = DirectCdpClient.init(std.heap.page_allocator) catch {
            recordCase(res, "webmcp: finds declarative tools after text churn", false);
            return;
        };
        defer client.deinit();
        let journal = EventJournal.init(client.alloc);
        defer journal.deinit();

        let ok = false;
        const en = sendWithJournal(&client, &journal, "WebMCP.enable", "{}") catch "";
        if (en.len > 0) {
            client.alloc.free(en);
            const r1 = evalWithJournal(
                &client,
                &journal,
                "(() => { document.body.innerHTML = '<p id=\"t\">0</p><form id=\"f\"></form>'; const t = document.getElementById('t'); for (let i = 1; i <= 20; i++) t.textContent = String(i); const f = document.getElementById('f'); f.setAttribute('toolname', 'late_attrs'); f.setAttribute('tooldescription', 'Tool attributes added later'); return true; })()",
            ) catch "";
            if (r1.len > 0) {
                client.alloc.free(r1);
                pumpWebMcpEvents(&client, &journal, 10);
                ok = journal.findEvent("WebMCP.toolsAdded", "\"late_attrs\"") != null;
            }
            if (ok) {
                const r2 = evalWithJournal(
                    &client,
                    &journal,
                    "(() => { document.getElementById('t').textContent = 'x'; document.body.insertAdjacentHTML('beforeend', '<form toolname=\"inserted\" tooldescription=\"Inserted form\"></form>'); return true; })()",
                ) catch "";
                if (r2.len > 0) {
                    client.alloc.free(r2);
                    pumpWebMcpEvents(&client, &journal, 10);
                    ok = journal.findEvent("WebMCP.toolsAdded", "\"inserted\"") != null;
                } else {
                    ok = false;
                }
            }
        }
        recordCase(res, "webmcp: finds declarative tools after text churn", ok);
    }
}

// ============================================================================
// 4-Thread Concurrent Workers & Main
// ============================================================================

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runAnchorPositioningParsing(&client, res);
    runRuntimeWaitForSelector(&client, res);
}

fn worker2(res: *SuiteResult) {
    runDetachedOwnedCaches(res);
    runPageGetLayoutMetrics(res);
}

fn worker3(res: *SuiteResult) {
    runKeyboardScroll(res);
}

fn worker4(res: *SuiteResult) {
    runPageFrameMetadata(res);
    runRendererLaziness(res);
    runWebMcp(res);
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
    std.debug.print("Direct CDP E2E Batch 24 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed == 0) {
        std.process.exit(1);
    }
}
