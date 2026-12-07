// test/e2e/cp/test_direct_cdp_e2e_batch52.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 52 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 demo suites:
//   1. conic-gradient (test/e2e/demo/conic-gradient.e2e.test.ts)
//   2. css-external-sheets-demo (test/e2e/demo/css-external-sheets-demo.e2e.test.ts)
//   3. css-getstylesheettext-demo (test/e2e/demo/css-getstylesheettext-demo.e2e.test.ts)
//   4. css-inherited-styles-demo (test/e2e/demo/css-inherited-styles-demo.e2e.test.ts)
//   5. css-matched-styles-demo (test/e2e/demo/css-matched-styles-demo.e2e.test.ts)
//   6. css-stylesheet-added-demo (test/e2e/demo/css-stylesheet-added-demo.e2e.test.ts)
//   7. css-ua-styles-demo (test/e2e/demo/css-ua-styles-demo.e2e.test.ts)
//   8. defer-shim-abort-timeout (test/e2e/demo/defer-shim-abort-timeout.e2e.test.ts)

import { DirectCdpClient } from "./direct_cdp.cp";
import { CdpRequest, CdpEvent, MAX_CDP_EVENTS } from "../../../src/cdp/types.cp";
import { CdpDispatcher } from "../../../src/cdp/dispatch.cp";
import { performPendingNavigation } from "../../../src/cdp/page.cp";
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

fn appendSlice(buf: []u8, pos: *usize, s: []const u8): bool {
    if (pos.* + s.len > buf.len) return false;
    std.mem.copyForwards(u8, buf[pos.* .. pos.* + s.len], s);
    pos.* += s.len;
    return true;
}

fn appendJsonQuoted(buf: []u8, pos: *usize, s: []const u8): bool {
    if (!appendSlice(buf, pos, "\"")) return false;
    const hex = "0123456789abcdef";
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (c == '"') {
            if (!appendSlice(buf, pos, "\\\"")) return false;
        } else if (c == '\\') {
            if (!appendSlice(buf, pos, "\\\\")) return false;
        } else if (c == '\n') {
            if (!appendSlice(buf, pos, "\\n")) return false;
        } else if (c == '\r') {
            if (!appendSlice(buf, pos, "\\r")) return false;
        } else if (c == '\t') {
            if (!appendSlice(buf, pos, "\\t")) return false;
        } else if (c < 0x20) {
            const esc: [6]u8 = [
                '\\',
                'u',
                '0',
                '0',
                hex[@as(usize, (c >> 4) & 0x0f)],
                hex[@as(usize, c & 0x0f)],
            ];
            if (!appendSlice(buf, pos, esc[0..])) return false;
        } else {
            if (pos.* + 1 > buf.len) return false;
            buf[pos.*] = c;
            pos.* += 1;
        }
    }
    return appendSlice(buf, pos, "\"");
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

fn extractJsonString(json: []const u8, key: []const u8): ([]const u8)? {
    let pat_buf: [128]u8 = [0; 128];
    const pat = std.fmt.bufPrint(&pat_buf, "\"{s}\":\"", .{key}) catch return null;
    const pos_opt = std.mem.indexOf(u8, json, pat);
    let pos: usize = 0;
    if (v := pos_opt) {
        pos = v;
    } else {
        return null;
    }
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

fn extractJsonBool(json: []const u8, key: []const u8): bool? {
    let pat_buf: [128]u8 = [0; 128];
    const pat = std.fmt.bufPrint(&pat_buf, "\"{s}\":", .{key}) catch return null;
    const pos_opt = std.mem.indexOf(u8, json, pat);
    let pos: usize = 0;
    if (v := pos_opt) {
        pos = v;
    } else {
        return null;
    }
    let i = pos + pat.len;
    while (i < json.len && json[i] == ' ') : (i += 1) {}
    if (i + 4 <= json.len && std.mem.eql(u8, json[i .. i + 4], "true")) return true;
    if (i + 5 <= json.len && std.mem.eql(u8, json[i .. i + 5], "false")) return false;
    return null;
}

fn queryNodeId(client: *DirectCdpClient, selector: []const u8): i64? {
    const doc_res = client.send("DOM.getDocument", "{\"depth\":0}") catch return null;
    defer client.alloc.free(doc_res);
    const root_opt = extractJsonInt(doc_res, "\"nodeId\":");
    let root_id: i64 = 0;
    if (v := root_opt) {
        root_id = v;
    } else {
        return null;
    }

    let buf: [512]u8 = [0; 512];
    const params = std.fmt.bufPrint(
        &buf,
        "{{\"nodeId\":{d},\"selector\":\"{s}\"}}",
        .{ root_id, selector },
    ) catch return null;
    const q_res = client.send("DOM.querySelector", params) catch return null;
    defer client.alloc.free(q_res);
    const nid_opt = extractJsonInt(q_res, "\"nodeId\":");
    let nid: i64 = 0;
    if (v := nid_opt) {
        nid = v;
    } else {
        return null;
    }
    if (nid <= 0) return null;
    return nid;
}

fn evalWithJsonArg(client: *DirectCdpClient, fn_prefix: []const u8, json_arg: []const u8, fn_suffix: []const u8): bool {
    const cap = fn_prefix.len + json_arg.len * 2 + fn_suffix.len + 64;
    const buf = client.alloc.alloc(u8, cap) catch return false;
    defer client.alloc.free(buf);
    let pos: usize = 0;
    if (!appendSlice(buf, &pos, fn_prefix)) return false;
    if (!appendJsonQuoted(buf, &pos, json_arg)) return false;
    if (!appendSlice(buf, &pos, fn_suffix)) return false;
    return client.evalTrue(buf[0..pos]);
}

// ---------------------------------------------------------------------------
// PNG decoder for conic-gradient screenshot verification
// ---------------------------------------------------------------------------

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
    const raw_opt = inflate(idat.items);
    let raw: []u8 = undefined;
    if (v := raw_opt) {
        raw = v;
    } else {
        return null;
    }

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

fn captureScreenshotPng(client: *DirectCdpClient, alloc: std.mem.Allocator): ([]u8)? {
    const res = client.send("Page.captureScreenshot", "{\"format\":\"png\"}") catch return null;
    defer client.alloc.free(res);
    const b64_opt = extractJsonString(res, "data");
    let b64: []const u8 = "";
    if (v := b64_opt) {
        b64 = v;
    } else {
        return null;
    }
    const dec_len = std.base64.standard.Decoder.calcSizeForSlice(b64) catch return null;
    const out = alloc.alloc(u8, dec_len) catch return null;
    std.base64.standard.Decoder.decode(out, b64) catch {
        alloc.free(out);
        return null;
    };
    return out;
}

// ---------------------------------------------------------------------------
// CSS Event Collector (captures CSS.styleSheetAdded/Changed/Removed)
// ---------------------------------------------------------------------------

struct CssEvt {
    kind: u8 = 0, // 1=added, 2=changed, 3=removed
    id_buf: [64]u8 = [0; 64],
    id_len: usize = 0,
    url_buf: [256]u8 = [0; 256],
    url_len: usize = 0,
    is_inline: bool = false,
    is_ua: bool = false,
    has_owner_node: bool = false,
    length: i64 = 0,

    fn idStr(): []const u8 {
        return _.id_buf[0.._.id_len];
    }

    fn urlStr(): []const u8 {
        return _.url_buf[0.._.url_len];
    }
}

struct CssEvtLog {
    items: [64]CssEvt = [CssEvt{}; 64],
    count: usize = 0,
    ua_ids: [8][64]u8 = [[0; 64]; 8],
    ua_lens: [8]usize = [0; 8],
    ua_count: usize = 0,

    fn clear(*_) {
        _.count = 0;
    }

    fn isUaId(id: []const u8): bool {
        let i: usize = 0;
        while (i < _.ua_count) : (i += 1) {
            if (std.mem.eql(u8, _.ua_ids[i][0.._.ua_lens[i]], id)) return true;
        }
        return false;
    }

    fn recordUaId(*_, id: []const u8) {
        if (_.ua_count >= 8 || id.len > 64) return;
        if (_.isUaId(id)) return;
        std.mem.copyForwards(u8, _.ua_ids[_.ua_count][0..id.len], id);
        _.ua_lens[_.ua_count] = id.len;
        _.ua_count += 1;
    }

    fn pushEvent(*_, method: []const u8, params: []const u8) {
        if (_.count >= 64) return;
        if (std.mem.eql(u8, method, "CSS.styleSheetAdded")) {
            const origin = extractJsonString(params, "origin") ?? "";
            const is_ua = std.mem.eql(u8, origin, "user-agent");
            const id = extractJsonString(params, "styleSheetId") ?? "";
            if (is_ua && id.len > 0) {
                _.recordUaId(id);
            }
            let ev = CssEvt{
                kind: 1,
                is_inline: extractJsonBool(params, "isInline") ?? false,
                is_ua: is_ua,
                has_owner_node: std.mem.indexOf(u8, params, "\"ownerNode\":") != null,
                length: extractJsonInt(params, "\"length\":") ?? 0,
            };
            const cpy_id = @min(id.len, 64);
            std.mem.copyForwards(u8, ev.id_buf[0..cpy_id], id[0..cpy_id]);
            ev.id_len = cpy_id;
            const url = extractJsonString(params, "sourceURL") ?? "";
            const cpy_url = @min(url.len, 256);
            std.mem.copyForwards(u8, ev.url_buf[0..cpy_url], url[0..cpy_url]);
            ev.url_len = cpy_url;
            _.items[_.count] = ev;
            _.count += 1;
        } else if (std.mem.eql(u8, method, "CSS.styleSheetChanged")) {
            const id = extractJsonString(params, "styleSheetId") ?? "";
            let ev = CssEvt{
                kind: 2,
                is_ua: _.isUaId(id),
            };
            const cpy_id = @min(id.len, 64);
            std.mem.copyForwards(u8, ev.id_buf[0..cpy_id], id[0..cpy_id]);
            ev.id_len = cpy_id;
            _.items[_.count] = ev;
            _.count += 1;
        } else if (std.mem.eql(u8, method, "CSS.styleSheetRemoved")) {
            const id = extractJsonString(params, "styleSheetId") ?? "";
            let ev = CssEvt{
                kind: 3,
                is_ua: _.isUaId(id),
            };
            const cpy_id = @min(id.len, 64);
            std.mem.copyForwards(u8, ev.id_buf[0..cpy_id], id[0..cpy_id]);
            ev.id_len = cpy_id;
            _.items[_.count] = ev;
            _.count += 1;
        }
    }
}

fn dispatchCollect(client: *DirectCdpClient, method: []const u8, params_json: []const u8, log: *CssEvtLog): ([]u8)? {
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
    if (!resp.isOk()) return null;

    let ei: usize = 0;
    while (ei < evt_cnt) : (ei += 1) {
        log.pushEvent(out_evts[ei].method, out_evts[ei].params_json);
    }

    let nav_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let nav_evt_cnt: usize = 0;
    * = performPendingNavigation(client.session, &nav_evts, &nav_evt_cnt);
    let ni: usize = 0;
    while (ni < nav_evt_cnt) : (ni += 1) {
        log.pushEvent(nav_evts[ni].method, nav_evts[ni].params_json);
    }

    return client.alloc.dupe(u8, resp.result_json) catch return null;
}

fn evalCollect(client: *DirectCdpClient, expr: []const u8, log: *CssEvtLog): bool {
    const cap = expr.len * 6 + 96;
    const buf = client.alloc.alloc(u8, cap) catch return false;
    defer client.alloc.free(buf);
    let pos: usize = 0;
    if (!appendSlice(buf, &pos, "{\"expression\":")) return false;
    if (!appendJsonQuoted(buf, &pos, expr)) return false;
    if (!appendSlice(buf, &pos, ",\"returnByValue\":true,\"awaitPromise\":true}")) return false;

    const res_opt = dispatchCollect(client, "Runtime.evaluate", buf[0..pos], log);
    if (res := res_opt) {
        defer client.alloc.free(res);
        return std.mem.indexOf(u8, res, "\"exceptionDetails\"") == null;
    }
    return false;
}

fn setContentCollect(client: *DirectCdpClient, html: []const u8, log: *CssEvtLog): bool {
    const cap = html.len * 6 + client.session.frame_id.len * 6 + 64;
    const buf = client.alloc.alloc(u8, cap) catch return false;
    defer client.alloc.free(buf);
    let pos: usize = 0;
    if (!appendSlice(buf, &pos, "{\"frameId\":")) return false;
    if (!appendJsonQuoted(buf, &pos, client.session.frame_id)) return false;
    if (!appendSlice(buf, &pos, ",\"html\":")) return false;
    if (!appendJsonQuoted(buf, &pos, html)) return false;
    if (!appendSlice(buf, &pos, "}")) return false;

    const res_opt = dispatchCollect(client, "Page.setDocumentContent", buf[0..pos], log);
    if (res := res_opt) {
        client.alloc.free(res);
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// 1. conic-gradient (test/e2e/demo/conic-gradient.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runConicGradient(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<style>\n" ++
            "  html, body { margin: 0; padding: 0; }\n" ++
            "  body { background: #ffffff; }\n" ++
            "  #box {\n" ++
            "    position: absolute; left: 0; top: 0;\n" ++
            "    width: 800px; height: 600px;\n" ++
            "    background-image: conic-gradient(\n" ++
            "      from 90deg at -10% 100%,\n" ++
            "      rgb(188, 193, 205) 0deg,\n" ++
            "      rgb(188, 193, 205) 90deg,\n" ++
            "      rgb(255, 255, 255) 360deg\n" ++
            "    );\n" ++
            "  }\n" ++
            "</style>\n" ++
            "<div id=\"box\"></div>\n" ++
            "<script>\n" ++
            "setTimeout(function () {\n" ++
            "  document.title = \"CONICGRADIENT:ready\";\n" ++
            "}, 100);\n" ++
            "</script>",
        );
    }
    if (ok) {
        let ready = false;
        let tries: u32 = 0;
        while (tries < 200) : (tries += 1) {
            if (client.evalTrue("document.title === 'CONICGRADIENT:ready'")) {
                ready = true;
                break;
            }
            * = usleep(10_000);
        }
        ok = ready;
    }
    if (ok) {
        * = usleep(300_000);
        const png_opt = captureScreenshotPng(client, client.alloc);
        if (png_bytes := png_opt) {
            defer client.alloc.free(png_bytes);
            const dec_opt = decodePng(client.alloc, png_bytes);
            if (png := dec_opt) {
                defer client.alloc.free(png.rgba);
                if (png.width >= 800 && png.height >= 600) {
                    const tr_off = (@as(usize, 20) * @as(usize, png.width) + @as(usize, 780)) * 4;
                    const tr_r = png.rgba[tr_off];
                    const tr_g = png.rgba[tr_off + 1];
                    const tr_b = png.rgba[tr_off + 2];
                    const top_right_ok = tr_r > 240 && tr_g > 240 && tr_b > 240;

                    let first_stop_matches: u32 = 0;
                    let min_lum: f64 = 255.0;
                    let max_lum: f64 = 0.0;
                    let y: u32 = 40;
                    while (y < 600) : (y += 40) {
                        let x: u32 = 40;
                        while (x < 800) : (x += 40) {
                            const off = (@as(usize, y) * @as(usize, png.width) + @as(usize, x)) * 4;
                            const sr: i32 = @as(i32, png.rgba[off]);
                            const sg: i32 = @as(i32, png.rgba[off + 1]);
                            const sb: i32 = @as(i32, png.rgba[off + 2]);
                            const dr = @abs(sr - 188);
                            const dg = @abs(sg - 193);
                            const db = @abs(sb - 205);
                            if (dr <= 5 && dg <= 5 && db <= 5) {
                                first_stop_matches += 1;
                            }
                            const lum = (@as(f64, sr) + @as(f64, sg) + @as(f64, sb)) / 3.0;
                            if (lum < min_lum) min_lum = lum;
                            if (lum > max_lum) max_lum = lum;
                        }
                    }

                    const c_off = (@as(usize, 300) * @as(usize, png.width) + @as(usize, 400)) * 4;
                    const center_bias: u32 = @as(u32, png.rgba[c_off]) + @as(u32, png.rgba[c_off + 1]) + @as(u32, png.rgba[c_off + 2]);

                    ok = top_right_ok &&
                        first_stop_matches == 0 &&
                        (max_lum - min_lum) > 10.0 &&
                        center_bias > 3 * 210;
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
    recordCase(res, "conic-gradient", ok);
}

// ---------------------------------------------------------------------------
// 2. css-external-sheets-demo (test/e2e/demo/css-external-sheets-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runCssExternalSheetsDemo(client: *DirectCdpClient, res: *SuiteResult) {
    const SHEET_URL = "https://ks.invalid/__fixtures/external-sheet.css";
    const EXPECTED_BODY =
        "/*\n" ++
        " * Copyright (c) 2026 Cloudflare, Inc.\n" ++
        " * Licensed under the Apache 2.0 license found in the LICENSE file or at:\n" ++
        " * https://opensource.org/licenses/Apache-2.0\n" ++
        " */\n" ++
        "\n" ++
        "p#x { color: rgb(0, 128, 0); font-size: 24px; }\n" ++
        "body { font-family: sans-serif; }\n";

    let ok = client.setViewport(800, 600);
    let log = CssEvtLog{};

    if (ok) {
        ok = client.navigate("https://ks.invalid/__fixtures/external-sheet.html");
    }
    if (ok) {
        const r_dom = dispatchCollect(client, "DOM.enable", "{}", &log);
        if (s := r_dom) {
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }
    if (ok) {
        const r_css = dispatchCollect(client, "CSS.enable", "{}", &log);
        if (s := r_css) {
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }

    let ext_id_buf: [64]u8 = [0; 64];
    let ext_id_len: usize = 0;
    if (ok) {
        let i: usize = 0;
        let found = false;
        while (i < log.count) : (i += 1) {
            if (log.items[i].kind == 1 && !log.items[i].is_ua && !log.items[i].is_inline) {
                const url = log.items[i].urlStr();
                if (std.mem.eql(u8, url, SHEET_URL) && log.items[i].length > 0) {
                    const id = log.items[i].idStr();
                    std.mem.copyForwards(u8, ext_id_buf[0..id.len], id);
                    ext_id_len = id.len;
                    found = true;
                    break;
                }
            }
        }
        ok = found && ext_id_len > 0;
    }

    if (ok) {
        let pbuf: [160]u8 = [0; 160];
        const params = std.fmt.bufPrint(&pbuf, "{{\"styleSheetId\":\"{s}\"}}", .{ext_id_buf[0..ext_id_len]}) catch "";
        const t_res_opt = client.send("CSS.getStyleSheetText", params) catch null;
        if (t_res := t_res_opt) {
            defer client.alloc.free(t_res);
            ok = evalWithJsonArg(
                client,
                "((raw, exp) => { const d = JSON.parse(raw); return d.text === exp || d.text.trimEnd() === exp.trimEnd(); })(",
                t_res,
                ", " ++
                "\"/*\\n * Copyright (c) 2026 Cloudflare, Inc.\\n * Licensed under the Apache 2.0 license found in the LICENSE file or at:\\n * https://opensource.org/licenses/Apache-2.0\\n */\\n\\np#x { color: rgb(0, 128, 0); font-size: 24px; }\\nbody { font-family: sans-serif; }\")",
            );
            * = EXPECTED_BODY.len;
        } else {
            ok = false;
        }
    }

    if (ok) {
        if (nid := queryNodeId(client, "p#x")) {
            let mbuf: [64]u8 = [0; 64];
            const mparams = std.fmt.bufPrint(&mbuf, "{{\"nodeId\":{d}}}", .{nid}) catch "";
            const m_res_opt = client.send("CSS.getMatchedStylesForNode", mparams) catch null;
            if (m_res := m_res_opt) {
                defer client.alloc.free(m_res);
                ok = evalWithJsonArg(
                    client,
                    "(raw => { const m = JSON.parse(raw); return (m.matchedCSSRules ?? []).some(e => e.rule?.selectorList?.text === 'p#x'); })(",
                    m_res,
                    ")",
                );
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    recordCase(res, "css-external-sheets-demo", ok);
}

// ---------------------------------------------------------------------------
// 3. css-getstylesheettext-demo (test/e2e/demo/css-getstylesheettext-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runCssGetStyleSheetTextDemo(client: *DirectCdpClient, res: *SuiteResult) {
    const STYLE_BODY_V1 = "p#x { color: rgb(0, 128, 0); font-size: 24px; }";
    const STYLE_BODY_V2 = "p#x { color: rgb(255, 0, 0); }";
    const HTML =
        "<!doctype html>\n" ++
        "<html>\n" ++
        "<head><style id=\"s1\">" ++ STYLE_BODY_V1 ++ "</style></head>\n" ++
        "<body><p id=\"x\">hello</p></body>\n" ++
        "</html>";

    let ok = client.setViewport(800, 600);
    let log = CssEvtLog{};

    if (ok) ok = setContentCollect(client, HTML, &log);
    if (ok) {
        if (s := dispatchCollect(client, "DOM.enable", "{}", &log)) {
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }
    if (ok) {
        log.clear();
        if (s := dispatchCollect(client, "CSS.enable", "{}", &log)) {
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }

    let first_id_buf: [64]u8 = [0; 64];
    let first_id_len: usize = 0;
    if (ok) {
        let i: usize = 0;
        while (i < log.count) : (i += 1) {
            if (log.items[i].kind == 1 && !log.items[i].is_ua) {
                const id = log.items[i].idStr();
                if (id.len > 0) {
                    std.mem.copyForwards(u8, first_id_buf[0..id.len], id);
                    first_id_len = id.len;
                    break;
                }
            }
        }
        ok = first_id_len > 0;
    }

    if (ok) {
        let pbuf: [160]u8 = [0; 160];
        const params = std.fmt.bufPrint(&pbuf, "{{\"styleSheetId\":\"{s}\"}}", .{first_id_buf[0..first_id_len]}) catch "";
        if (r1 := (client.send("CSS.getStyleSheetText", params) catch null)) {
            defer client.alloc.free(r1);
            ok = evalWithJsonArg(
                client,
                "(raw => JSON.parse(raw).text === '" ++ STYLE_BODY_V1 ++ "')(",
                r1,
                ")",
            );
        } else {
            ok = false;
        }
    }

    if (ok) {
        log.clear();
        ok = evalCollect(
            client,
            "(function(){ const s = document.getElementById('s1'); if (s) s.textContent = '" ++ STYLE_BODY_V2 ++ "'; })()",
            &log,
        );
        // Drain any pending events if not already emitted synchronously
        if (ok) {
            let changed_fired = false;
            let i: usize = 0;
            while (i < log.count) : (i += 1) {
                if (log.items[i].kind == 2 && !log.items[i].is_ua) {
                    changed_fired = true;
                    break;
                }
            }
            if (!changed_fired) {
                if (ping := dispatchCollect(client, "DOM.getDocument", "{\"depth\":0}", &log)) {
                    client.alloc.free(ping);
                }
                let j: usize = 0;
                while (j < log.count) : (j += 1) {
                    if (log.items[j].kind == 2 && !log.items[j].is_ua) {
                        changed_fired = true;
                        break;
                    }
                }
            }
            ok = changed_fired;
        }
    }

    if (ok) {
        let pbuf: [160]u8 = [0; 160];
        const params = std.fmt.bufPrint(&pbuf, "{{\"styleSheetId\":\"{s}\"}}", .{first_id_buf[0..first_id_len]}) catch "";
        if (r2 := (client.send("CSS.getStyleSheetText", params) catch null)) {
            defer client.alloc.free(r2);
            ok = evalWithJsonArg(
                client,
                "(raw => JSON.parse(raw).text === '" ++ STYLE_BODY_V2 ++ "')(",
                r2,
                ")",
            );
        } else {
            ok = false;
        }
    }

    if (ok) {
        if (r3 := (client.send("CSS.getStyleSheetText", "{\"styleSheetId\":\"this-id-does-not-exist\"}") catch null)) {
            defer client.alloc.free(r3);
            ok = evalWithJsonArg(
                client,
                "(raw => { const d = JSON.parse(raw); return typeof d.text === 'string' && d.text === ''; })(",
                r3,
                ")",
            );
        } else {
            ok = false;
        }
    }

    recordCase(res, "css-getstylesheettext-demo", ok);
}

// ---------------------------------------------------------------------------
// 4. css-inherited-styles-demo (test/e2e/demo/css-inherited-styles-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runCssInheritedStylesDemo(client: *DirectCdpClient, res: *SuiteResult) {
    const STYLE_TEXT =
        "html { font-family: serif; }\n" ++
        "body { background-color: yellow; }\n" ++
        "body { color: rgb(0, 128, 0); }\n" ++
        ".bb { line-height: 1.5; }\n" ++
        ".container { padding: 10px; }\n" ++
        ".container { font-size: 16px; }\n" ++
        "p#x { margin-top: 5px; }";
    const HTML =
        "<!doctype html>\n" ++
        "<html><head><style>" ++ STYLE_TEXT ++ "</style></head>\n" ++
        "<body class=\"bb\"><div class=\"container\"><p id=\"x\">hello</p></div></body>\n" ++
        "</html>";

    let ok = client.setViewport(800, 600);
    if (ok) ok = client.setContent(HTML);
    if (ok) {
        * = usleep(150_000);
        if (s := (client.send("DOM.enable", "{}") catch null)) {
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }
    if (ok) {
        if (s := (client.send("CSS.enable", "{}") catch null)) {
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }
    if (ok) {
        if (nid := queryNodeId(client, "p#x")) {
            let mbuf: [64]u8 = [0; 64];
            const mparams = std.fmt.bufPrint(&mbuf, "{{\"nodeId\":{d}}}", .{nid}) catch "";
            if (m_res := (client.send("CSS.getMatchedStylesForNode", mparams) catch null)) {
                defer client.alloc.free(m_res);
                ok = evalWithJsonArg(
                    client,
                    "(raw => {\n" ++
                    "  const r = JSON.parse(raw);\n" ++
                    "  const authorDirect = (r.matchedCSSRules ?? []).filter(m => m.rule.origin === 'regular');\n" ++
                    "  if (!(authorDirect.length === 1 && authorDirect[0].rule.selectorList.text === 'p#x')) return false;\n" ++
                    "  if (!Array.isArray(r.inherited) || r.inherited.length !== 3) return false;\n" ++
                    "  const onlyAuthor = e => e.matchedCSSRules.filter(m => m.rule.origin === 'regular');\n" ++
                    "  const [div, body, html] = r.inherited.map(e => ({ matchedCSSRules: onlyAuthor(e) }));\n" ++
                    "  if (!(div.matchedCSSRules.length === 1 && div.matchedCSSRules[0].rule.selectorList.text === '.container' && div.matchedCSSRules[0].rule.style.cssProperties.some(p => p.name === 'font-size'))) return false;\n" ++
                    "  if (body.matchedCSSRules.length !== 2) return false;\n" ++
                    "  const bodyRuleNames = body.matchedCSSRules.map(m => m.rule.selectorList.text);\n" ++
                    "  if (!(bodyRuleNames.includes('body') && bodyRuleNames.includes('.bb'))) return false;\n" ++
                    "  if (!(html.matchedCSSRules.length === 1 && html.matchedCSSRules[0].rule.selectorList.text === 'html' && html.matchedCSSRules[0].rule.style.cssProperties.some(p => p.name === 'font-family'))) return false;\n" ++
                    "  return true;\n" ++
                    "})(",
                    m_res,
                    ")",
                );
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    recordCase(res, "css-inherited-styles-demo", ok);
}

// ---------------------------------------------------------------------------
// 5. css-matched-styles-demo (test/e2e/demo/css-matched-styles-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runCssMatchedStylesDemo(client: *DirectCdpClient, res: *SuiteResult) {
    const STYLE_TEXT =
        "p#x { color: rgb(0, 128, 0); font-size: 24px; margin-top: 10px; }\n" ++
        "p.foo { font-weight: bold; }\n" ++
        "body p, body span { padding: 5px; }\n" ++
        ".nope { display: none; }";
    const HTML =
        "<!doctype html>\n" ++
        "<html><head><style>" ++ STYLE_TEXT ++ "</style></head>\n" ++
        "<body><p id=\"x\" class=\"foo\">hello</p></body></html>";

    let ok = client.setViewport(800, 600);
    let log = CssEvtLog{};
    if (ok) ok = setContentCollect(client, HTML, &log);
    if (ok) {
        if (s := dispatchCollect(client, "DOM.enable", "{}", &log)) {
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }
    if (ok) {
        log.clear();
        if (s := dispatchCollect(client, "CSS.enable", "{}", &log)) {
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }

    let first_id_buf: [64]u8 = [0; 64];
    let first_id_len: usize = 0;
    if (ok) {
        let i: usize = 0;
        while (i < log.count) : (i += 1) {
            if (log.items[i].kind == 1 && !log.items[i].is_ua) {
                const id = log.items[i].idStr();
                if (id.len > 0) {
                    std.mem.copyForwards(u8, first_id_buf[0..id.len], id);
                    first_id_len = id.len;
                    break;
                }
            }
        }
        ok = first_id_len > 0;
    }

    if (ok) {
        if (nid := queryNodeId(client, "p#x")) {
            let mbuf: [64]u8 = [0; 64];
            const mparams = std.fmt.bufPrint(&mbuf, "{{\"nodeId\":{d}}}", .{nid}) catch "";
            if (m_res := (client.send("CSS.getMatchedStylesForNode", mparams) catch null)) {
                defer client.alloc.free(m_res);
                let suffix_buf: [192]u8 = [0; 192];
                const suffix = std.fmt.bufPrint(&suffix_buf, ", \"{s}\")", .{first_id_buf[0..first_id_len]}) catch "";
                ok = evalWithJsonArg(
                    client,
                    "((raw, firstSheetId) => {\n" ++
                    "  const r = JSON.parse(raw);\n" ++
                    "  if (!Array.isArray(r.matchedCSSRules)) return false;\n" ++
                    "  const authorRules = r.matchedCSSRules.filter(m => m.rule.origin === 'regular');\n" ++
                    "  if (authorRules.length !== 3) return false;\n" ++
                    "  const uaRules = r.matchedCSSRules.filter(m => m.rule.origin === 'user-agent');\n" ++
                    "  if (!(uaRules.length > 0)) return false;\n" ++
                    "  const [r0, _r1, r2] = authorRules;\n" ++
                    "  if (r0.rule.selectorList.text !== 'p#x') return false;\n" ++
                    "  if (!(Array.isArray(r0.matchingSelectors) && r0.matchingSelectors.length === 1 && r0.matchingSelectors[0] === 0)) return false;\n" ++
                    "  if (r0.rule.style.cssProperties?.length !== 3) return false;\n" ++
                    "  if (r0.rule.style.cssProperties[0]?.name !== 'color') return false;\n" ++
                    "  if (!(typeof r0.rule.style.cssProperties[0]?.value === 'string' && r0.rule.style.cssProperties[0].value.includes('0, 128, 0'))) return false;\n" ++
                    "  if (r0.rule.styleSheetId !== firstSheetId) return false;\n" ++
                    "  if (r0.rule.origin !== 'regular') return false;\n" ++
                    "  if (r2.rule.selectorList.selectors?.length !== 2) return false;\n" ++
                    "  if (!(Array.isArray(r2.matchingSelectors) && r2.matchingSelectors.length === 1 && r2.matchingSelectors[0] === 0)) return false;\n" ++
                    "  for (const m of r.matchedCSSRules) {\n" ++
                    "    const range = m.rule.style.range;\n" ++
                    "    if (!range || range.endLine < range.startLine) return false;\n" ++
                    "  }\n" ++
                    "  const sel0 = r2.rule.selectorList.selectors[0];\n" ++
                    "  if (sel0?.text !== 'body p') return false;\n" ++
                    "  if (!(sel0?.specificity && typeof sel0.specificity.a === 'number' && typeof sel0.specificity.b === 'number' && typeof sel0.specificity.c === 'number')) return false;\n" ++
                    "  const matchedSelectorTexts = r.matchedCSSRules.map(m => m.rule.selectorList.text);\n" ++
                    "  if (matchedSelectorTexts.includes('.nope')) return false;\n" ++
                    "  if (!(Array.isArray(r.pseudoElements) && r.pseudoElements.length === 0)) return false;\n" ++
                    "  if (!(Array.isArray(r.inherited) && r.inherited.length === 2)) return false;\n" ++
                    "  if (!r.inherited.every(i => Array.isArray(i.matchedCSSRules) && i.matchedCSSRules.length === 0)) return false;\n" ++
                    "  return true;\n" ++
                    "})(",
                    m_res,
                    suffix,
                );
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    recordCase(res, "css-matched-styles-demo", ok);
}

// ---------------------------------------------------------------------------
// 6. css-stylesheet-added-demo (test/e2e/demo/css-stylesheet-added-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn countEvents(log: *CssEvtLog, kind: u8): usize {
    let n: usize = 0;
    let i: usize = 0;
    while (i < log.count) : (i += 1) {
        if (log.items[i].kind == kind && !log.items[i].is_ua) n += 1;
    }
    return n;
}

fn drainCssEvents(client: *DirectCdpClient, log: *CssEvtLog) {
    if (s := dispatchCollect(client, "DOM.getDocument", "{\"depth\":0}", log)) {
        client.alloc.free(s);
    }
}

fn runCssStylesheetAddedDemo(client: *DirectCdpClient, res: *SuiteResult) {
    const HTML_TWO_SHEETS =
        "<!doctype html>\n" ++
        "<html>\n" ++
        "<head>\n" ++
        "  <style id=\"s1\">p#a { color: rgb(255, 0, 0); }</style>\n" ++
        "  <style id=\"s2\">p#b { color: rgb(0, 128, 0); }</style>\n" ++
        "</head>\n" ++
        "<body><p id=\"a\">red</p><p id=\"b\">green</p></body>\n" ++
        "</html>";
    const HTML_ONE_SHEET =
        "<!doctype html>\n" ++
        "<html>\n" ++
        "<head>\n" ++
        "  <style>p { color: rgb(0, 0, 255); }</style>\n" ++
        "</head>\n" ++
        "<body><p>blue</p></body>\n" ++
        "</html>";

    let ok = client.setViewport(800, 600);
    let log = CssEvtLog{};

    if (ok) ok = setContentCollect(client, HTML_TWO_SHEETS, &log);
    if (ok) {
        * = usleep(120_000);
        if (s := dispatchCollect(client, "DOM.enable", "{}", &log)) {
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }
    if (ok) {
        log.clear();
        if (s := dispatchCollect(client, "CSS.enable", "{}", &log)) {
            client.alloc.free(s);
        } else {
            ok = false;
        }
        * = usleep(120_000);
        drainCssEvents(client, &log);
    }

    let first_id_buf: [64]u8 = [0; 64];
    let first_id_len: usize = 0;
    if (ok) {
        let added_cnt: usize = 0;
        let all_inline = true;
        let all_len_pos = true;
        let i: usize = 0;
        while (i < log.count) : (i += 1) {
            if (log.items[i].kind == 1 && !log.items[i].is_ua) {
                added_cnt += 1;
                if (!log.items[i].is_inline) all_inline = false;
                if (log.items[i].length <= 0) all_len_pos = false;
                if (first_id_len == 0) {
                    const id = log.items[i].idStr();
                    std.mem.copyForwards(u8, first_id_buf[0..id.len], id);
                    first_id_len = id.len;
                }
            }
        }
        ok = added_cnt == 2 && all_inline && all_len_pos && first_id_len > 0;
    }

    if (ok) {
        log.clear();
        ok = evalCollect(
            client,
            "(function(){ const s = document.createElement('style'); s.textContent = 'p#c { color: rgb(128, 0, 128); }'; document.head.appendChild(s); })()",
            &log,
        );
        * = usleep(150_000);
        drainCssEvents(client, &log);
        if (ok) ok = countEvents(&log, 1) == 1;
    }

    if (ok) {
        log.clear();
        ok = evalCollect(
            client,
            "(function(){ const s = document.getElementById('s2'); if (s) s.remove(); })()",
            &log,
        );
        * = usleep(150_000);
        drainCssEvents(client, &log);
        if (ok) ok = countEvents(&log, 3) == 1;
    }

    if (ok) {
        log.clear();
        ok = evalCollect(
            client,
            "(function(){ const s = document.getElementById('s1'); if (s) s.textContent = 'p#a { color: rgb(0, 0, 0); }'; })()",
            &log,
        );
        * = usleep(150_000);
        drainCssEvents(client, &log);
        if (ok) {
            let changed_cnt: usize = 0;
            let same_id = false;
            let i: usize = 0;
            while (i < log.count) : (i += 1) {
                if (log.items[i].kind == 2 && !log.items[i].is_ua) {
                    changed_cnt += 1;
                    if (std.mem.eql(u8, log.items[i].idStr(), first_id_buf[0..first_id_len])) {
                        same_id = true;
                    }
                }
            }
            ok = changed_cnt == 1 && same_id;
        }
    }

    if (ok) {
        log.clear();
        ok = setContentCollect(client, HTML_ONE_SHEET, &log);
        * = usleep(200_000);
        drainCssEvents(client, &log);
        if (ok) {
            ok = countEvents(&log, 3) == 2 && countEvents(&log, 1) == 1;
        }
    }

    recordCase(res, "css-stylesheet-added-demo", ok);
}

// ---------------------------------------------------------------------------
// 7. css-ua-styles-demo (test/e2e/demo/css-ua-styles-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runCssUaStylesDemo(client: *DirectCdpClient, res: *SuiteResult) {
    const HTML = "<!doctype html>\n<html><body><div id=\"x\">hello</div></body></html>";
    let ok = client.setViewport(800, 600);
    let log = CssEvtLog{};

    if (ok) ok = setContentCollect(client, HTML, &log);
    if (ok) {
        * = usleep(150_000);
        if (s := dispatchCollect(client, "DOM.enable", "{}", &log)) {
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }
    if (ok) {
        log.clear();
        if (s := dispatchCollect(client, "CSS.enable", "{}", &log)) {
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }

    let ua_id_buf: [64]u8 = [0; 64];
    let ua_id_len: usize = 0;
    if (ok) {
        let i: usize = 0;
        let found = false;
        while (i < log.count) : (i += 1) {
            if (log.items[i].kind == 1 && log.items[i].is_ua) {
                const ev = &log.items[i];
                if (!ev.is_inline && !ev.has_owner_node && ev.length > 1000) {
                    const id = ev.idStr();
                    std.mem.copyForwards(u8, ua_id_buf[0..id.len], id);
                    ua_id_len = id.len;
                    found = true;
                    break;
                }
            }
        }
        ok = found && ua_id_len > 0;
    }

    if (ok) {
        let pbuf: [160]u8 = [0; 160];
        const params = std.fmt.bufPrint(&pbuf, "{{\"styleSheetId\":\"{s}\"}}", .{ua_id_buf[0..ua_id_len]}) catch "";
        if (t_res := (client.send("CSS.getStyleSheetText", params) catch null)) {
            defer client.alloc.free(t_res);
            ok = evalWithJsonArg(
                client,
                "(raw => { const d = JSON.parse(raw); return typeof d.text === 'string' && d.text.length > 1000 && d.text.includes('@namespace') && /body\\s*\\{[^}]*display:\\s*block/s.test(d.text); })(",
                t_res,
                ")",
            );
        } else {
            ok = false;
        }
    }

    if (ok) {
        if (body_id := queryNodeId(client, "body")) {
            let mbuf: [64]u8 = [0; 64];
            const mparams = std.fmt.bufPrint(&mbuf, "{{\"nodeId\":{d}}}", .{body_id}) catch "";
            if (m_res := (client.send("CSS.getMatchedStylesForNode", mparams) catch null)) {
                defer client.alloc.free(m_res);
                ok = evalWithJsonArg(
                    client,
                    "(raw => { const r = JSON.parse(raw); const ua = (r.matchedCSSRules ?? []).filter(m => m.rule.origin === 'user-agent'); return ua.length > 0 && ua.some(m => m.rule.selectorList.text === 'body' && m.rule.style.cssProperties.some(p => p.name === 'display' && p.value === 'block')); })(",
                    m_res,
                    ")",
                );
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    if (ok) {
        if (div_id := queryNodeId(client, "div")) {
            let mbuf: [64]u8 = [0; 64];
            const mparams = std.fmt.bufPrint(&mbuf, "{{\"nodeId\":{d}}}", .{div_id}) catch "";
            if (m_res := (client.send("CSS.getMatchedStylesForNode", mparams) catch null)) {
                defer client.alloc.free(m_res);
                ok = evalWithJsonArg(
                    client,
                    "(raw => { const r = JSON.parse(raw); const ua = (r.matchedCSSRules ?? []).filter(m => m.rule.origin === 'user-agent'); return ua.length > 0 && ua.some(m => m.rule.style.cssProperties.some(p => p.name === 'display' && p.value === 'block')); })(",
                    m_res,
                    ")",
                );
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    recordCase(res, "css-ua-styles-demo", ok);
}

// ---------------------------------------------------------------------------
// 8. defer-shim-abort-timeout (test/e2e/demo/defer-shim-abort-timeout.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runDeferShimAbortTimeout(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<!doctype html><script type=\"module\">\n" ++
            "  globalThis.__ksTimeout = { threw: null, initiallyAborted: null, reason: null, anyReason: null };\n" ++
            "  try {\n" ++
            "    const s = AbortSignal.timeout(50);\n" ++
            "    const any = AbortSignal.any([s, new AbortController().signal]);\n" ++
            "    globalThis.__ksTimeout.initiallyAborted = s.aborted;\n" ++
            "    s.addEventListener(\"abort\", () => {\n" ++
            "      globalThis.__ksTimeout.reason = {\n" ++
            "        name: s.reason.name,\n" ++
            "        isDOMException: s.reason instanceof DOMException,\n" ++
            "      };\n" ++
            "    });\n" ++
            "    any.addEventListener(\"abort\", () => {\n" ++
            "      globalThis.__ksTimeout.anyReason = any.reason.name;\n" ++
            "    });\n" ++
            "  } catch (e) {\n" ++
            "    globalThis.__ksTimeout.threw = String(e && e.message);\n" ++
            "  }\n" ++
            "</script>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  await new Promise((resolve) => setTimeout(resolve, 200));\n" ++
            "  const o = globalThis.__ksTimeout;\n" ++
            "  return o !== undefined && o !== null &&\n" ++
            "    o.threw === null &&\n" ++
            "    o.initiallyAborted === false &&\n" ++
            "    o.reason !== null && o.reason.name === 'TimeoutError' && o.reason.isDOMException === true &&\n" ++
            "    o.anyReason === 'TimeoutError';\n" ++
            "})()",
        );
    }
    recordCase(res, "defer-shim-abort-timeout", ok);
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
    runConicGradient(&client, res);
    runCssExternalSheetsDemo(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runCssGetStyleSheetTextDemo(&client, res);
    runCssInheritedStylesDemo(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runCssMatchedStylesDemo(&client, res);
    runCssStylesheetAddedDemo(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runCssUaStylesDemo(&client, res);
    runDeferShimAbortTimeout(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 52 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
