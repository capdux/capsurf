// test/e2e/cp/test_direct_cdp_e2e_batch57.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 57 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 uncovered demo suites:
//   1. mouse-move-debounce-probe (test/e2e/demo/mouse-move-debounce-probe.e2e.test.ts)
//   2. mutation-settle-probe (test/e2e/demo/mutation-settle-probe.e2e.test.ts)
//   3. oopif-elements-panel (test/e2e/demo/oopif-elements-panel.e2e.test.ts)
//   4. oopif-prespawn (test/e2e/demo/oopif-prespawn.e2e.test.ts)
//   5. oopif-quads-paint (test/e2e/demo/oopif-quads-paint.e2e.test.ts)
//   6. oopif-rerender (test/e2e/demo/oopif-rerender.e2e.test.ts)
//   7. perf-timing-demo (test/e2e/demo/perf-timing-demo.e2e.test.ts)
//   8. picture-srcset-demo (test/e2e/demo/picture-srcset-demo.e2e.test.ts)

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

fn samplePng(png: DecodedPng, x: u32, y: u32): Rgb {
    if (x >= png.width || y >= png.height) return Rgb{ r: 0, g: 0, b: 0 };
    const idx = (@as(usize, y) * @as(usize, png.width) + @as(usize, x)) * 4;
    return Rgb{
        r: png.rgba[idx],
        g: png.rgba[idx + 1],
        b: png.rgba[idx + 2],
    };
}

fn nearRgb(actual: Rgb, wr: u8, wg: u8, wb: u8): bool {
    const dr: i32 = @intCast(@abs(@as(i32, actual.r) - @as(i32, wr)));
    const dg: i32 = @intCast(@abs(@as(i32, actual.g) - @as(i32, wg)));
    const db: i32 = @intCast(@abs(@as(i32, actual.b) - @as(i32, wb)));
    return dr <= 12 && dg <= 12 && db <= 12;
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

fn extractJsonInt(json: []const u8, key_prefix: []const u8): i64? {
    const idx = std.mem.indexOf(u8, json, key_prefix) ?? return null;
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

fn dispatchMouse(client: *DirectCdpClient, params_json: []const u8): bool {
    const send_fn = DirectCdpClient.send;
    const res = send_fn(client, "Input.dispatchMouseEvent", params_json) catch return false;
    client.alloc.free(res);
    return true;
}

fn sendWithSession(
    client: *DirectCdpClient,
    session_id: []const u8,
    method: []const u8,
    params_json: []const u8,
    saw_doc_updated: *bool,
): ([]u8)! {
    const id = client.next_id;
    client.next_id += 1;

    let out_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let evt_cnt: usize = 0;

    const req = CdpRequest{
        id: id,
        method: method,
        params_raw: params_json,
        session_id: session_id,
    };
    const resp = CdpDispatcher.dispatch(client.session, req, client.out_buf, &out_evts, &evt_cnt);
    let ei: usize = 0;
    while (ei < evt_cnt) : (ei += 1) {
        if (std.mem.eql(u8, out_evts[ei].method, "DOM.documentUpdated")) {
            saw_doc_updated.* = true;
        }
    }
    if (!resp.isOk()) {
        return error.CdpCommandFailed;
    }

    let nav_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let nav_evt_cnt: usize = 0;
    * = performPendingNavigation(client.session, &nav_evts, &nav_evt_cnt);

    return client.alloc.dupe(u8, resp.result_json);
}

// ---------------------------------------------------------------------------
// 1. mouse-move-debounce-probe (test/e2e/demo/mouse-move-debounce-probe.e2e.test.ts)
// ---------------------------------------------------------------------------

const MOUSE_DEBOUNCE_HTML =
    "<!doctype html><html><head><title>debounce probe</title></head>\n" ++
    "<body>\n" ++
    "<div id=\"target\" style=\"width:400px;height:400px;background:#eef\">target</div>\n" ++
    "<script>\n" ++
    "window.__moveCount = 0;\n" ++
    "window.__clickCount = 0;\n" ++
    "window.__lastMoveAt = 0;\n" ++
    "window.__order = [];\n" ++
    "document.addEventListener(\"mousemove\", function(e) {\n" ++
    "  window.__moveCount++;\n" ++
    "  window.__lastMoveAt = Date.now();\n" ++
    "  window.__order.push(\"move:\" + e.clientX + \",\" + e.clientY);\n" ++
    "});\n" ++
    "document.addEventListener(\"click\", function(e) {\n" ++
    "  window.__clickCount++;\n" ++
    "  window.__order.push(\"click:\" + e.clientX + \",\" + e.clientY);\n" ++
    "});\n" ++
    "console.log(\"[probe] handlers attached\");\n" ++
    "</script>\n" ++
    "</body></html>";

fn runMouseMoveDebounceProbe(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        const p_res = client.send("Page.enable", "{}") catch null;
        if (r := p_res) {
            client.alloc.free(r);
        } else {
            ok = false;
        }
    }
    if (ok) {
        const rt_res = client.send("Runtime.enable", "{}") catch null;
        if (r := rt_res) {
            client.alloc.free(r);
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = client.setContent(MOUSE_DEBOUNCE_HTML);
    }
    if (ok) {
        * = usleep(200_000);
        const burst_size: i32 = 60;
        let i: i32 = 0;
        while (i < burst_size) : (i += 1) {
            let pbuf: [128]u8 = [0; 128];
            const params = std.fmt.bufPrint(
                &pbuf,
                "{{\"type\":\"mouseMoved\",\"x\":{d},\"y\":100}}",
                .{100 + i},
            ) catch {
                ok = false;
                break;
            };
            if (!dispatchMouse(client, params)) {
                ok = false;
                break;
            }
        }
    }
    if (ok) {
        * = usleep(100_000);
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const moves = window.__moveCount;\n" ++
            "  const order = window.__order;\n" ++
            "  return moves < 30 && moves >= 1 && order.length > 0 && order[order.length - 1] === 'move:159,100';\n" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => { window.__order.length = 0; window.__moveCount = 0; window.__clickCount = 0; return true; })()",
        );
    }
    if (ok) {
        let i: i32 = 0;
        while (i < 5) : (i += 1) {
            let pbuf: [128]u8 = [0; 128];
            const params = std.fmt.bufPrint(
                &pbuf,
                "{{\"type\":\"mouseMoved\",\"x\":{d},\"y\":200}}",
                .{200 + i},
            ) catch {
                ok = false;
                break;
            };
            if (!dispatchMouse(client, params)) {
                ok = false;
                break;
            }
        }
    }
    if (ok) {
        ok = dispatchMouse(client, "{\"type\":\"mousePressed\",\"x\":204,\"y\":200,\"button\":\"left\",\"clickCount\":1}");
    }
    if (ok) {
        ok = dispatchMouse(client, "{\"type\":\"mouseReleased\",\"x\":204,\"y\":200,\"button\":\"left\",\"clickCount\":1}");
    }
    if (ok) {
        * = usleep(100_000);
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const order = window.__order;\n" ++
            "  const firstMoveIdx = order.findIndex((e) => e.startsWith('move:'));\n" ++
            "  const firstClickIdx = order.findIndex((e) => e.startsWith('click:'));\n" ++
            "  if (firstMoveIdx < 0 || firstClickIdx < 0 || !(firstMoveIdx < firstClickIdx)) return false;\n" ++
            "  const moveBeforeClick = order.slice(0, firstClickIdx).reverse().find((e) => e.startsWith('move:'));\n" ++
            "  return moveBeforeClick === 'move:204,200';\n" ++
            "})()",
        );
    }
    recordCase(res, "mouse-move-debounce-probe", ok);
}

// ---------------------------------------------------------------------------
// 2. mutation-settle-probe (test/e2e/demo/mutation-settle-probe.e2e.test.ts)
// ---------------------------------------------------------------------------

const MUTATION_SETTLE_HTML =
    "<div id=\"root\"></div>\n" ++
    "<script>\n" ++
    "window.__bump = function() {\n" ++
    "  const span = document.createElement(\"span\");\n" ++
    "  span.textContent = \"x\";\n" ++
    "  document.getElementById(\"root\").appendChild(span);\n" ++
    "};\n" ++
    "</script>";

fn runMutationSettleProbe(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(MUTATION_SETTLE_HTML);
    }
    if (ok) {
        ok = client.evalTrue("(() => { window.__intervalId = setInterval(window.__bump, 5); return true; })()");
    }
    if (ok) {
        let ready = false;
        let tries: u32 = 0;
        while (tries < 200) : (tries += 1) {
            if (client.evalTrue("document.querySelector('#root span') !== null")) {
                ready = true;
                break;
            }
            * = usleep(5_000);
        }
        ok = ready;
    }
    if (ok) {
        if (png_bytes := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(png_bytes);
            ok = png_bytes.len > 0;
        } else {
            ok = false;
        }
    }
    * = client.evalTrue("(() => { clearInterval(window.__intervalId); return true; })()");
    recordCase(res, "mutation-settle-probe", ok);
}

// ---------------------------------------------------------------------------
// 3. oopif-elements-panel (test/e2e/demo/oopif-elements-panel.e2e.test.ts)
// ---------------------------------------------------------------------------

fn countOccurrences(haystack: []const u8, needle: []const u8): usize {
    let count: usize = 0;
    let pos: usize = 0;
    while (pos + needle.len <= haystack.len) {
        if (idx := std.mem.indexOfPos(u8, haystack, pos, needle)) {
            count += 1;
            pos = idx + needle.len;
        } else {
            break;
        }
    }
    return count;
}

fn findNthNodeIdWithNeedle(json: []const u8, needle: []const u8): i64? {
    const pos = std.mem.indexOf(u8, json, needle) ?? return null;
    // Search backwards up to 512 bytes for the enclosing node's "nodeId":
    const win_start: usize = if (pos > 512) pos - 512 else 0;
    const slice = json[win_start..pos];
    const last_nid = std.mem.lastIndexOf(u8, slice, "\"nodeId\":") ?? return null;
    return extractJsonInt(slice[last_nid..], "\"nodeId\":");
}

fn runOopifElementsPanel(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.navigate("http://localhost:8787/__fixtures/oopif-host-quads.html");
    }
    if (ok) {
        * = usleep(200_000);
    }

    let iframe_nid: i64 = 0;
    let iframe_bnid: i64 = 0;
    let frame_id_buf: [128]u8 = [0; 128];
    let frame_id_len: usize = 0;
    let child_sid_buf: [128]u8 = [0; 128];
    let child_sid_len: usize = 0;

    if (ok) {
        const doc_res = client.send("DOM.getDocument", "{\"depth\":-1}") catch null;
        if (doc := doc_res) {
            defer client.alloc.free(doc);
            // Parent document must NOT contain child's #ff0000 quad
            if (std.mem.indexOf(u8, doc, "#ff0000") != null) {
                ok = false;
            }
            if (ok) {
                if (iframe_pos := std.mem.indexOf(u8, doc, "\"nodeName\":\"IFRAME\"")) {
                    const search_start: usize = if (iframe_pos > 256) iframe_pos - 256 else 0;
                    let win_start: usize = search_start;
                    if (rel := std.mem.lastIndexOf(u8, doc[search_start..iframe_pos], "\"nodeId\":")) {
                        win_start = search_start + rel;
                    }
                    const win_end: usize = @min(doc.len, iframe_pos + 512);
                    const win = doc[win_start..win_end];
                    iframe_nid = extractJsonInt(win, "\"nodeId\":") ?? 0;
                    iframe_bnid = extractJsonInt(win, "\"backendNodeId\":") ?? 0;
                    if (fid := extractJsonString(win, "frameId")) {
                        if (fid.len > 0 && fid.len <= frame_id_buf.len) {
                            @memcpy(frame_id_buf[0..fid.len], fid);
                            frame_id_len = fid.len;
                        } else {
                            ok = false;
                        }
                    } else {
                        ok = false;
                    }
                    if (iframe_nid <= 0 || iframe_bnid <= 0) ok = false;
                } else {
                    ok = false;
                }
            }
        } else {
            ok = false;
        }
    }

    const frame_id = frame_id_buf[0..frame_id_len];

    if (ok) {
        const tgt_res = client.send("Target.getTargets", "{}") catch null;
        if (tr := tgt_res) {
            defer client.alloc.free(tr);
            let needle_buf: [160]u8 = [0; 160];
            const needle = std.fmt.bufPrint(&needle_buf, "\"targetId\":\"{s}\"", .{frame_id}) catch "";
            if (needle.len == 0) {
                ok = false;
            } else if (tpos := std.mem.indexOf(u8, tr, needle)) {
                const win_end = @min(tr.len, tpos + 256);
                const ttype = extractJsonString(tr[tpos..win_end], "type") ?? "";
                if (!std.mem.eql(u8, ttype, "iframe")) ok = false;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    if (ok) {
        let pbuf: [256]u8 = [0; 256];
        const params = std.fmt.bufPrint(&pbuf, "{{\"targetId\":\"{s}\",\"flatten\":true}}", .{frame_id}) catch "";
        if (params.len == 0) {
            ok = false;
        } else {
            const att_res = client.send("Target.attachToTarget", params) catch null;
            if (ar := att_res) {
                defer client.alloc.free(ar);
                if (sid := extractJsonString(ar, "sessionId")) {
                    if (sid.len > 0 && sid.len <= child_sid_buf.len) {
                        @memcpy(child_sid_buf[0..sid.len], sid);
                        child_sid_len = sid.len;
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

    const child_sid = child_sid_buf[0..child_sid_len];
    let saw_doc_updated = false;
    let quad_nid: i64 = 0;

    if (ok) {
        const cdoc_res = sendWithSession(client, child_sid, "DOM.getDocument", "{\"depth\":-1}", &saw_doc_updated) catch null;
        if (cdoc := cdoc_res) {
            defer client.alloc.free(cdoc);
            const doc_url = extractJsonString(cdoc, "documentURL") ?? "";
            if (std.mem.indexOf(u8, doc_url, "oopif-child-quads") == null) ok = false;
            if (ok && countOccurrences(cdoc, "\"nodeName\":\"DIV\"") < 5) ok = false;
            if (ok) {
                quad_nid = findNthNodeIdWithNeedle(cdoc, "#ff0000") ?? 0;
                if (quad_nid <= 0) ok = false;
            }
        } else {
            ok = false;
        }
    }

    if (ok) {
        let nbuf: [64]u8 = [0; 64];
        const nparams = std.fmt.bufPrint(&nbuf, "{{\"nodeId\":{d}}}", .{quad_nid}) catch "";
        const outer_res = sendWithSession(client, child_sid, "DOM.getOuterHTML", nparams, &saw_doc_updated) catch null;
        if (ores := outer_res) {
            defer client.alloc.free(ores);
            if (std.mem.indexOf(u8, ores, "#ff0000") == null) ok = false;
        } else {
            ok = false;
        }
        if (ok) {
            const attrs_res = sendWithSession(client, child_sid, "DOM.getAttributes", nparams, &saw_doc_updated) catch null;
            if (ares := attrs_res) {
                defer client.alloc.free(ares);
                if (std.mem.indexOf(u8, ares, "background:#ff0000") == null) ok = false;
            } else {
                ok = false;
            }
        }
    }

    if (ok) {
        let fbuf: [256]u8 = [0; 256];
        const fparams = std.fmt.bufPrint(&fbuf, "{{\"frameId\":\"{s}\"}}", .{frame_id}) catch "";
        const own_res = client.send("DOM.getFrameOwner", fparams) catch null;
        if (ow := own_res) {
            defer client.alloc.free(ow);
            const got_bnid = extractJsonInt(ow, "\"backendNodeId\":") ?? 0;
            const got_nid = extractJsonInt(ow, "\"nodeId\":") ?? 0;
            if (got_bnid != iframe_bnid || got_nid != iframe_nid) ok = false;
        } else {
            ok = false;
        }
    }

    if (ok) {
        const bad_res = client.send("DOM.getFrameOwner", "{\"frameId\":\"deadbeefdeadbeefdeadbeefdeadbeef\"}") catch null;
        if (br := bad_res) {
            client.alloc.free(br);
            ok = false;
        }
    }

    if (ok) {
        saw_doc_updated = false;
        const en_res = sendWithSession(client, child_sid, "DOM.enable", "{}", &saw_doc_updated) catch null;
        if (er := en_res) {
            client.alloc.free(er);
            if (!saw_doc_updated) ok = false;
        } else {
            ok = false;
        }
    }

    recordCase(res, "oopif-elements-panel", ok);
}

// ---------------------------------------------------------------------------
// 4. oopif-prespawn (test/e2e/demo/oopif-prespawn.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runOopifPrespawn(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    // Test 1: budget grants one frame and the rest stay blank
    if (ok) {
        ok = client.navigate("http://localhost:8787/__fixtures/oopif-host-many.html?k=5");
    }
    if (ok) {
        if (shot := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(shot);
            if (png := decodePng(client.alloc, shot)) {
                defer client.alloc.free(png.rgba);
                const first = samplePng(png, 50, 50);
                if (!nearRgb(first, 255, 0, 0)) ok = false;
                const blank_ys: [4]u32 = [150, 250, 350, 450];
                for (by of blank_ys) {
                    const got = samplePng(png, 50, by);
                    if (!nearRgb(got, 255, 255, 255)) ok = false;
                }
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    // Test 2: granted frame repaints across a re-navigate
    if (ok) {
        ok = client.navigate("http://localhost:8787/__fixtures/oopif-host-many.html?k=4");
    }
    if (ok) {
        ok = client.navigate("http://localhost:8787/__fixtures/oopif-host.html");
    }
    if (ok) {
        ok = client.navigate("http://localhost:8787/__fixtures/oopif-host-many.html?k=4");
    }
    if (ok) {
        if (shot2 := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(shot2);
            if (png2 := decodePng(client.alloc, shot2)) {
                defer client.alloc.free(png2.rgba);
                const got2 = samplePng(png2, 50, 50);
                if (!nearRgb(got2, 255, 0, 0)) ok = false;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    recordCase(res, "oopif-prespawn", ok);
}

// ---------------------------------------------------------------------------
// 5. oopif-quads-paint (test/e2e/demo/oopif-quads-paint.e2e.test.ts)
// ---------------------------------------------------------------------------

struct QuadSampleCase {
    x: u32,
    y: u32,
    r: u8,
    g: u8,
    b: u8,
}

fn runOopifQuadsPaint(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    // Test 1: oopif-quads-paint
    if (ok) {
        ok = client.navigate("http://localhost:8787/__fixtures/oopif-host-quads.html");
    }
    if (ok) {
        if (shot := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(shot);
            if (png := decodePng(client.alloc, shot)) {
                defer client.alloc.free(png.rgba);
                const cases: [8]QuadSampleCase = [
                    QuadSampleCase{ x: 120, y: 95, r: 255, g: 0, b: 0 },
                    QuadSampleCase{ x: 320, y: 95, r: 0, g: 255, b: 0 },
                    QuadSampleCase{ x: 120, y: 245, r: 0, g: 0, b: 255 },
                    QuadSampleCase{ x: 320, y: 245, r: 255, g: 255, b: 0 },
                    QuadSampleCase{ x: 25, y: 25, r: 255, g: 0, b: 0 },
                    QuadSampleCase{ x: 415, y: 315, r: 255, g: 255, b: 0 },
                    QuadSampleCase{ x: 500, y: 100, r: 255, g: 255, b: 255 },
                    QuadSampleCase{ x: 200, y: 350, r: 255, g: 255, b: 255 },
                ];
                for (c of cases) {
                    const got = samplePng(png, c.x, c.y);
                    if (!nearRgb(got, c.r, c.g, c.b)) {
                        ok = false;
                        break;
                    }
                }
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    // Test 2: foreign frame pixels bypass a shadowed DOM method
    if (ok) {
        const hook_params =
            "{\"source\":\"(() => { " ++
            "const dom = globalThis[Symbol.for(\\\"kitesurf.internals\\\")].domDebug; " ++
            "const real = dom.setIframeImage; " ++
            "globalThis.__bitmapCaptured = false; " ++
            "dom.setIframeImage = function (...args) { " ++
            "  globalThis.__bitmapCaptured = true; " ++
            "  return Reflect.apply(real, dom, args); " ++
            "}; " ++
            "globalThis.__restoreBitmap = () => { delete dom.setIframeImage; }; " ++
            "})()\"}";
        const add_res = client.send("Page.addScriptToEvaluateOnNewDocument", hook_params) catch null;
        if (ar := add_res) {
            client.alloc.free(ar);
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = client.navigate("http://localhost:8787/__fixtures/oopif-host-quads.html");
    }
    if (ok) {
        if (shot2 := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(shot2);
            if (png2 := decodePng(client.alloc, shot2)) {
                defer client.alloc.free(png2.rgba);
                const got2 = samplePng(png2, 120, 95);
                if (!nearRgb(got2, 255, 0, 0)) ok = false;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = client.evalTrue("globalThis.__bitmapCaptured === false");
    }
    * = client.evalTrue("(() => { if (globalThis.__restoreBitmap) globalThis.__restoreBitmap(); return true; })()");

    recordCase(res, "oopif-quads-paint", ok);
}

// ---------------------------------------------------------------------------
// 6. oopif-rerender (test/e2e/demo/oopif-rerender.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runOopifRerender(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.navigate("http://localhost:8787/__fixtures/oopif-host-color-swap.html");
    }
    if (ok) {
        if (shot1 := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(shot1);
            if (png1 := decodePng(client.alloc, shot1)) {
                defer client.alloc.free(png1.rgba);
                * = samplePng(png1, 200, 150);
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    if (ok) {
        let t: u32 = 0;
        while (t < 15) : (t += 1) {
            * = usleep(100_000);
            * = client.evalTrue("true");
        }
        if (shot2 := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(shot2);
            if (png2 := decodePng(client.alloc, shot2)) {
                defer client.alloc.free(png2.rgba);
                const second_color = samplePng(png2, 200, 150);
                if (!nearRgb(second_color, 0, 255, 0)) ok = false;
                const outside = samplePng(png2, 500, 150);
                if (!nearRgb(outside, 255, 255, 255)) ok = false;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    recordCase(res, "oopif-rerender", ok);
}

// ---------------------------------------------------------------------------
// 7. perf-timing-demo (test/e2e/demo/perf-timing-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runPerfTimingDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent("<p>timing</p>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const perf = performance;\n" ++
            "  const out = {};\n" ++
            "  out.hasNow = typeof perf.now === 'function';\n" ++
            "  out.hasMark = typeof perf.mark === 'function';\n" ++
            "  out.hasMeasure = typeof perf.measure === 'function';\n" ++
            "  out.hasGetEntries = typeof perf.getEntries === 'function';\n" ++
            "  out.hasGetByName = typeof perf.getEntriesByName === 'function';\n" ++
            "  out.hasGetByType = typeof perf.getEntriesByType === 'function';\n" ++
            "  out.hasClearMarks = typeof perf.clearMarks === 'function';\n" ++
            "  out.hasClearMeasures = typeof perf.clearMeasures === 'function';\n" ++
            "  out.hasClearResources = typeof perf.clearResourceTimings === 'function';\n" ++
            "  out.hasTiming = !!perf.timing;\n" ++
            "  out.hasNavigation = !!perf.navigation;\n" ++
            "  perf.mark('start');\n" ++
            "  perf.mark('end');\n" ++
            "  const startEntries = perf.getEntriesByName('start');\n" ++
            "  out.startCount = startEntries.length;\n" ++
            "  out.startEntryType = startEntries[0] && startEntries[0].entryType;\n" ++
            "  out.startHasStartTime = startEntries[0] && typeof startEntries[0].startTime === 'number';\n" ++
            "  perf.measure('startToEnd', 'start', 'end');\n" ++
            "  const measureEntries = perf.getEntriesByName('startToEnd');\n" ++
            "  out.measureCount = measureEntries.length;\n" ++
            "  out.measureEntryType = measureEntries[0] && measureEntries[0].entryType;\n" ++
            "  perf.measure('withOpts', { start: 100, end: 200, detail: { phase: 'test' } });\n" ++
            "  const opts = perf.getEntriesByName('withOpts');\n" ++
            "  out.optsDuration = opts[0] && opts[0].duration;\n" ++
            "  out.optsDetail = opts[0] && opts[0].detail && opts[0].detail.phase;\n" ++
            "  perf.measure('withDur', { start: 50, duration: 30 });\n" ++
            "  const dur = perf.getEntriesByName('withDur');\n" ++
            "  out.durDuration = dur[0] && dur[0].duration;\n" ++
            "  const allMarks = perf.getEntriesByType('mark');\n" ++
            "  out.markCount = allMarks.length;\n" ++
            "  out.allMarksAreMarks = allMarks.every((entry) => entry.entryType === 'mark');\n" ++
            "  const allMeasures = perf.getEntriesByType('measure');\n" ++
            "  out.measureCountTotal = allMeasures.length;\n" ++
            "  const all = perf.getEntries();\n" ++
            "  out.entriesTotal = all.filter((e) => e.entryType === 'mark' || e.entryType === 'measure').length;\n" ++
            "  out.entriesIsArray = Array.isArray(all);\n" ++
            "  all.push({ name: 'garbage' });\n" ++
            "  out.snapshotIsolated = perf.getEntries().length === all.length - 1;\n" ++
            "  perf.clearMarks('start');\n" ++
            "  out.afterClearStart = perf.getEntriesByName('start').length;\n" ++
            "  out.afterClearEndStillThere = perf.getEntriesByName('end').length;\n" ++
            "  perf.clearMarks();\n" ++
            "  out.afterClearAllMarks = perf.getEntriesByType('mark').length;\n" ++
            "  out.beforeClearMeasures = perf.getEntriesByType('measure').length;\n" ++
            "  perf.clearMeasures('startToEnd');\n" ++
            "  out.afterClearOneMeasure = perf.getEntriesByName('startToEnd').length;\n" ++
            "  perf.clearMeasures();\n" ++
            "  out.afterClearAllMeasures = perf.getEntriesByType('measure').length;\n" ++
            "  try {\n" ++
            "    perf.measure('from-nav-start', 'navigationStart');\n" ++
            "    const entry = perf.getEntriesByName('from-nav-start')[0];\n" ++
            "    out.navStartMeasureOk = entry && entry.entryType === 'measure' && entry.startTime === 0;\n" ++
            "  } catch (e) { out.navStartMeasureOk = false; }\n" ++
            "  try {\n" ++
            "    perf.measure('dcl-to-load', 'domContentLoadedEventEnd', 'loadEventEnd');\n" ++
            "    const entry = perf.getEntriesByName('dcl-to-load')[0];\n" ++
            "    out.dclToLoadOk = entry && entry.entryType === 'measure';\n" ++
            "  } catch (e) { out.dclToLoadOk = false; }\n" ++
            "  out.timingNavStart = typeof perf.timing.navigationStart === 'number';\n" ++
            "  out.navType = perf.navigation.type;\n" ++
            "  out.nowIsNumber = typeof perf.now() === 'number';\n" ++
            "  out.timeOriginIsNumber = typeof perf.timeOrigin === 'number';\n" ++
            "  out.timeOriginNotNaN = !Number.isNaN(perf.timeOrigin);\n" ++
            "  out.strictWriteOk = (function () {\n" ++
            "    'use strict';\n" ++
            "    try {\n" ++
            "      perf.timeOrigin = 42;\n" ++
            "      perf.now = () => 99;\n" ++
            "      return perf.timeOrigin === 42 && perf.now() === 99;\n" ++
            "    } catch (e) {\n" ++
            "      return false;\n" ++
            "    }\n" ++
            "  })();\n" ++
            "  return out.hasNow === true && out.hasMark === true && out.hasMeasure === true &&\n" ++
            "    out.hasGetEntries === true && out.hasGetByName === true && out.hasGetByType === true &&\n" ++
            "    out.hasClearMarks === true && out.hasClearMeasures === true && out.hasClearResources === true &&\n" ++
            "    out.hasTiming === true && out.hasNavigation === true &&\n" ++
            "    out.startCount === 1 && out.startEntryType === 'mark' && out.startHasStartTime === true &&\n" ++
            "    out.measureCount === 1 && out.measureEntryType === 'measure' &&\n" ++
            "    out.optsDuration === 100 && out.optsDetail === 'test' && out.durDuration === 30 &&\n" ++
            "    out.markCount === 2 && out.allMarksAreMarks === true && out.measureCountTotal === 3 &&\n" ++
            "    out.entriesIsArray === true && out.entriesTotal === 5 && out.snapshotIsolated === true &&\n" ++
            "    out.afterClearStart === 0 && out.afterClearEndStillThere === 1 && out.afterClearAllMarks === 0 &&\n" ++
            "    out.beforeClearMeasures === 3 && out.afterClearOneMeasure === 0 && out.afterClearAllMeasures === 0 &&\n" ++
            "    out.navStartMeasureOk === true && out.dclToLoadOk === true &&\n" ++
            "    out.timingNavStart === true && out.navType === 0 && out.nowIsNumber === true &&\n" ++
            "    out.timeOriginIsNumber === true && out.timeOriginNotNaN === true && out.strictWriteOk === true;\n" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.setContent("<p>timing</p>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  try {\n" ++
            "    performance.measure('bad', 'nonexistent');\n" ++
            "    return false;\n" ++
            "  } catch (e) {\n" ++
            "    return e instanceof SyntaxError;\n" ++
            "  }\n" ++
            "})()",
        );
    }
    recordCase(res, "perf-timing-demo", ok);
}

// ---------------------------------------------------------------------------
// 8. picture-srcset-demo (test/e2e/demo/picture-srcset-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

const PNG_8_B64 =
    "iVBORw0KGgoAAAANSUhEUgAAAAoAAAAKCAIAAAACUFjqAAAAEklEQVR4nGP4z8CAB+GTG8HSALfKY52fTcuYAAAAAElFTkSuQmCC";
const PNG_16_B64 =
    "iVBORw0KGgoAAAANSUhEUgAAABQAAAAUCAIAAAAC64paAAAAGUlEQVR4nGNg+M9APhrVPKp5VPOo5oHVDACjP46AujfqtQAAAABJRU5ErkJggg==";
const PNG_30_B64 =
    "iVBORw0KGgoAAAANSUhEUgAAAB4AAAAeCAIAAAC0Ujn1AAAAJUlEQVR4nO3MsQkAAAjAsP7/tP4guAUyp5o3arVarVar1Wr12QK3QYCq0nt/LwAAAABJRU5ErkJggg==";

fn runPictureSrcsetDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.navigate("https://example.com/__fixtures/inline-script.html");
    }
    if (ok) {
        * = usleep(400_000);
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const p8 = 'data:image/png;base64," ++ PNG_8_B64 ++ "';\n" ++
            "  const p16 = 'data:image/png;base64," ++ PNG_16_B64 ++ "';\n" ++
            "  const p32 = 'data:image/png;base64," ++ PNG_30_B64 ++ "';\n" ++
            "  document.body.innerHTML = `\n" ++
            "    <div id=\"root\" style=\"padding:20px;background:white\">\n" ++
            "      <p style=\"float:left\"><img id=\"t1\" src=\"${p8}\"></p>\n" ++
            "      <p style=\"clear:both\"></p>\n" ++
            "      <p style=\"float:left\"><img id=\"t2\" srcset=\"${p8} 100w, ${p32} 400w, ${p16} 200w\"></p>\n" ++
            "      <p style=\"clear:both\"></p>\n" ++
            "      <p style=\"float:left\"><picture>\n" ++
            "        <source type=\"image/png\" srcset=\"${p32}\">\n" ++
            "        <img id=\"t3\" src=\"${p8}\">\n" ++
            "      </picture></p>\n" ++
            "      <p style=\"clear:both\"></p>\n" ++
            "      <p style=\"float:left\"><picture>\n" ++
            "        <source type=\"image/avif\" srcset=\"${p16}\">\n" ++
            "        <source type=\"image/png\" srcset=\"${p32}\">\n" ++
            "        <img id=\"t4\" src=\"${p8}\">\n" ++
            "      </picture></p>\n" ++
            "      <p style=\"clear:both\"></p>\n" ++
            "      <p style=\"float:left\"><picture>\n" ++
            "        <source type=\"image/png\" srcset=\"${p32} 960w\">\n" ++
            "        <img id=\"t5\" src=\"${p8}\" srcset=\"${p16} 480w\">\n" ++
            "      </picture></p>\n" ++
            "      <p style=\"clear:both\"></p>\n" ++
            "    </div>`;\n" ++
            "  return true;\n" ++
            "})()",
        );
    }
    if (ok) {
        let ready = false;
        let tries: u32 = 0;
        while (tries < 150) : (tries += 1) {
            if (client.evalTrue(
                "['t1', 't2', 't3', 't4', 't5'].every((id) => {\n" ++
                "  const el = document.getElementById(id);\n" ++
                "  if (!el) return false;\n" ++
                "  const r = el.getBoundingClientRect();\n" ++
                "  return r.width > 0 && r.height > 0;\n" ++
                "})",
            )) {
                ready = true;
                break;
            }
            * = usleep(50_000);
        }
        * = ready;
        ok = client.evalTrue(
            "(() => {\n" ++
            "  function size(id) {\n" ++
            "    const el = document.getElementById(id);\n" ++
            "    if (!el) return null;\n" ++
            "    const r = el.getBoundingClientRect();\n" ++
            "    return { w: Math.round(r.width), h: Math.round(r.height) };\n" ++
            "  }\n" ++
            "  const t1 = size('t1');\n" ++
            "  const t2 = size('t2');\n" ++
            "  const t3 = size('t3');\n" ++
            "  const t4 = size('t4');\n" ++
            "  const t5 = size('t5');\n" ++
            "  return t1 && t1.w === 10 && t1.h === 10 &&\n" ++
            "    t2 && t2.w === 30 && t2.h === 30 &&\n" ++
            "    t3 && t3.w === 30 && t3.h === 30 &&\n" ++
            "    t4 && t4.w === 30 && t4.h === 30 &&\n" ++
            "    t5 && t5.w === 30 && t5.h === 30;\n" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const p16 = 'data:image/png;base64," ++ PNG_16_B64 ++ "';\n" ++
            "  const pic = document.getElementById('t3').parentElement;\n" ++
            "  const src = pic.querySelector('source');\n" ++
            "  src.setAttribute('srcset', p16);\n" ++
            "  return true;\n" ++
            "})()",
        );
    }
    if (ok) {
        let tries2: u32 = 0;
        while (tries2 < 150) : (tries2 += 1) {
            if (client.evalTrue(
                "(() => {\n" ++
                "  const r = document.getElementById('t3').getBoundingClientRect();\n" ++
                "  return Math.round(r.width) !== 30 || Math.round(r.height) !== 30;\n" ++
                "})()",
            )) {
                break;
            }
            * = usleep(50_000);
        }
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const el = document.getElementById('t3');\n" ++
            "  const r = el.getBoundingClientRect();\n" ++
            "  return Math.round(r.width) === 20 && Math.round(r.height) === 20;\n" ++
            "})()",
        );
    }
    recordCase(res, "picture-srcset-demo", ok);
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
    runMouseMoveDebounceProbe(&client, res);
    runMutationSettleProbe(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runOopifElementsPanel(&client, res);
    runOopifPrespawn(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runOopifQuadsPaint(&client, res);
    runOopifRerender(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runPerfTimingDemo(&client, res);
    runPictureSrcsetDemo(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 57 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
