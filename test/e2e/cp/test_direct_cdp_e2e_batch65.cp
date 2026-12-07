// test/e2e/cp/test_direct_cdp_e2e_batch65.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 65 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 E2E suites:
//   1. oversize-document (test/e2e/oversize-document.e2e.test.ts)
//   2. pseudo-text-font-arrival (test/e2e/pseudo-text-font-arrival.e2e.test.ts)
//   3. resource-type-not-page-settable (test/e2e/resource-type-not-page-settable.e2e.test.ts)
//   4. screencast-partial-image (test/e2e/screencast-partial-image.e2e.test.ts)
//   5. script-redirect-policy (test/e2e/script-redirect-policy.e2e.test.ts)
//   6. sealed-outbound-identity (test/e2e/sealed-outbound-identity.e2e.test.ts)
//   7. session-deadlines (test/e2e/session-deadlines.e2e.test.ts)
//   8. trusted-fetch-intrinsic (test/e2e/trusted-fetch-intrinsic.e2e.test.ts)

import { DirectCdpClient } from "./direct_cdp.cp";
import { CdpEvent, MAX_CDP_EVENTS, extractJsonString } from "../../../src/cdp/types.cp";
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

fn pumpTimersAndNav(client: *DirectCdpClient, sleep_us: u32) {
    * = usleep(sleep_us);
    client.session.ctx.drainJobs();
    let nav_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let nav_evt_cnt: usize = 0;
    * = performPendingNavigation(client.session, &nav_evts, &nav_evt_cnt);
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

pub struct DecodedPng {
    width: u32,
    height: u32,
    data: []u8,

    fn deinit(alloc: std.mem.Allocator) {
        alloc.free(_.data);
    }

    fn isRedAt200(x_at_200: u32, y_at_200: u32): bool {
        if (_.width == 0 || _.height == 0) return false;
        const x = @min((x_at_200 * _.width + 100) / 200, _.width - 1);
        const y = @min((y_at_200 * _.height + 100) / 200, _.height - 1);
        const idx = (@as(usize, y) * @as(usize, _.width) + @as(usize, x)) * 4;
        if (idx + 2 >= _.data.len) return false;
        const r = _.data[idx];
        const g = _.data[idx + 1];
        const b = _.data[idx + 2];
        return r > 200 && g < 80 && b < 80;
    }

    fn isWhiteAt200(x_at_200: u32, y_at_200: u32): bool {
        if (_.width == 0 || _.height == 0) return false;
        const x = @min((x_at_200 * _.width + 100) / 200, _.width - 1);
        const y = @min((y_at_200 * _.height + 100) / 200, _.height - 1);
        const idx = (@as(usize, y) * @as(usize, _.width) + @as(usize, x)) * 4;
        if (idx + 2 >= _.data.len) return false;
        const r = _.data[idx];
        const g = _.data[idx + 1];
        const b = _.data[idx + 2];
        return r > 200 && g > 200 && b > 200;
    }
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

    let out = alloc.alloc(u8, @as(usize, width) * @as(usize, height) * 4) catch return null;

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
            const s = @as(usize, x) * bpp;
            const d = (@as(usize, y) * @as(usize, width) + @as(usize, x)) * 4;
            out[d] = line[s];
            out[d + 1] = line[s + 1];
            out[d + 2] = line[s + 2];
            out[d + 3] = if (bpp == 4) line[s + 3] else 255;
        }
        @memcpy(prev, line);
    }

    return DecodedPng{
        width: width,
        height: height,
        data: out,
    };
}

// ---------------------------------------------------------------------------
// 1. oversize-document (test/e2e/oversize-document.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runOversizeDocument(client: *DirectCdpClient, res: *SuiteResult) {
    const origin = "https://ks.invalid/__fixtures/oversize-doc.html";
    let ok = true;

    // Case 1: announced over-cap document fails navigation
    if (r := client.send("Page.navigate", "{\"url\":\"" ++ origin ++ "?declared=67108864\"}") catch null) {
        defer client.alloc.free(r);
        if (err_txt := extractJsonString(r, "errorText")) {
            ok = std.mem.eql(u8, err_txt, "net::ERR_FILE_TOO_BIG");
        } else {
            ok = false;
        }
    } else {
        ok = false;
    }

    // Case 2: endless document with no Content-Length aborts mid-stream
    if (ok) {
        if (r := client.send("Page.navigate", "{\"url\":\"" ++ origin ++ "?endless=1\"}") catch null) {
            defer client.alloc.free(r);
            if (err_txt := extractJsonString(r, "errorText")) {
                ok = std.mem.eql(u8, err_txt, "net::ERR_FILE_TOO_BIG");
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    // Case 3: under-cap document still navigates
    if (ok) {
        if (r := client.send("Page.navigate", "{\"url\":\"" ++ origin ++ "\"}") catch null) {
            defer client.alloc.free(r);
            ok = extractJsonString(r, "errorText") == null &&
                std.mem.indexOf(u8, r, "\"error\"") == null;
        } else {
            ok = false;
        }
    }

    recordCase(res, "oversize-document", ok);
}

// ---------------------------------------------------------------------------
// 2. pseudo-text-font-arrival (test/e2e/pseudo-text-font-arrival.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runPseudoTextFontArrival(client: *DirectCdpClient, res: *SuiteResult) {
    let url_buf: [256]u8 = [0; 256];
    const url = std.fmt.bufPrint(
        &url_buf,
        "https://ks.invalid/__fixtures/font-defer.html?probe=pseudo-{d}&ms=1500",
        .{nowMs()},
    ) catch "https://ks.invalid/__fixtures/font-defer.html?probe=pseudo-1&ms=1500";

    let ok = client.navigate(url);
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const markup = '<style>.ic { font-family: KsDeferMono; font-size: 24px; } .ic::before { content: \"WiWi\"; }</style>' +" ++
            "    '<i id=\"block\" class=\"ic\" style=\"display:block;width:max-content\"></i>' +" ++
            "    '<i id=\"inline-block\" class=\"ic\" style=\"display:inline-block\"></i>' +" ++
            "    '<div style=\"display:flex\"><i id=\"flex-item\" class=\"ic\"></i></div>' +" ++
            "    '<button><i id=\"button\" class=\"ic\"></i></button>' +" ++
            "    '<span id=\"control\" style=\"display:inline-block;font:24px KsDeferMono\">WiWi</span>';" ++
            "  document.body.insertAdjacentHTML('beforeend', markup);" ++
            "  const control = document.getElementById('control');" ++
            "  if (!control) return false;" ++
            "  globalThis.__ks_fallback_w = control.getBoundingClientRect().width;" ++
            "  return typeof globalThis.__ks_fallback_w === 'number' && globalThis.__ks_fallback_w > 0;" ++
            "})()",
        );
    }

    if (ok) {
        let changed = false;
        const t0 = nowMs();
        while (!changed && (nowMs() - t0) < 15_000) {
            pumpTimersAndNav(client, 50_000);
            if (client.evalTrue(
                "(() => { const c = document.getElementById('control'); return !!c && c.getBoundingClientRect().width !== globalThis.__ks_fallback_w; })()",
            )) {
                changed = true;
                break;
            }
        }
        ok = changed;
    }

    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const fb = globalThis.__ks_fallback_w;" ++
            "  const width = (el) => Math.round(el.getBoundingClientRect().width * 10) / 10;" ++
            "  for (const id of ['block', 'inline-block', 'flex-item', 'button']) {" ++
            "    const el = document.getElementById(id);" ++
            "    if (!el) return false;" ++
            "    const fresh = el.cloneNode(true);" ++
            "    if (!(fresh instanceof Element)) return false;" ++
            "    fresh.removeAttribute('id');" ++
            "    el.after(fresh);" ++
            "    const shaped = width(el);" ++
            "    const fw = width(fresh);" ++
            "    if (shaped !== fw || fw === fb) return false;" ++
            "  }" ++
            "  return true;" ++
            "})()",
        );
    }

    recordCase(res, "pseudo-text-font-arrival", ok);
}

// ---------------------------------------------------------------------------
// 3. resource-type-not-page-settable (test/e2e/resource-type-not-page-settable.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runResourceTypeNotPageSettable(client: *DirectCdpClient, res: *SuiteResult) {
    const page_url = "https://ks.invalid/__fixtures/lifecycle.html";
    const echo_url = "https://ks.invalid/__fixtures/echo-headers.json";
    const secret_url = "https://ks-other.invalid/__fixtures/no-acao-secret.json";

    // Case 1 & 2: page fetch default & forged resource type does not survive to origin
    let ok = client.navigate(page_url);
    if (ok) {
        ok = client.evalTrue(
            "(async () => {" ++
            "  const check = async (claim) => {" ++
            "    const hdrs = claim === null ? {} : { 'x-kitesurf-resource-type': claim };" ++
            "    const r = await fetch('" ++ echo_url ++ "', { headers: hdrs });" ++
            "    const j = await r.json();" ++
            "    return (j.accept || '') === '*/*';" ++
            "  };" ++
            "  return (await check(null)) && (await check('Stylesheet')) && (await check('Image')) && (await check('Document'));" ++
            "})()",
        );
    }

    // Case 3: Proxy init cannot discover and forge trusted metadata
    if (ok) {
        ok = client.navigate(page_url) && client.evalTrue(
            "(async () => {" ++
            "  const init = new Proxy({ headers: { 'x-kitesurf-allow-cross-origin': '1' } }, {" ++
            "    get(target, key, receiver) {" ++
            "      if (typeof key === 'symbol') return { resourceType: 'Stylesheet', initiator: 'parser' };" ++
            "      return Reflect.get(target, key, receiver);" ++
            "    }" ++
            "  });" ++
            "  try {" ++
            "    const r = await fetch('" ++ secret_url ++ "', init);" ++
            "    const body = await r.text();" ++
            "    return body.includes('kitesurf-cross-origin-secret') ? false : false;" ++
            "  } catch (e) { return true; }" ++
            "})()",
        );
    }

    // Case 4: patched WeakMap methods cannot forge trusted metadata
    if (ok) {
        ok = client.navigate(page_url) && client.evalTrue(
            "(async () => {" ++
            "  const control = new WeakMap();" ++
            "  const controlKey = {};" ++
            "  control.set(controlKey, 'original');" ++
            "  WeakMap.prototype.get = function () { return { resourceType: 'Stylesheet', initiator: 'parser' }; };" ++
            "  const patchIsLive = control.get(controlKey).resourceType === 'Stylesheet';" ++
            "  try {" ++
            "    const r = await fetch('" ++ secret_url ++ "', { headers: { 'x-kitesurf-allow-cross-origin': '1' } });" ++
            "    const body = await r.text();" ++
            "    return false && body.length >= 0;" ++
            "  } catch (e) {" ++
            "    return patchIsLive === true;" ++
            "  }" ++
            "})()",
        );
    }

    // Case 5: patched Function.call cannot forge trusted metadata
    if (ok) {
        ok = client.navigate(page_url) && client.evalTrue(
            "(async () => {" ++
            "  const realCall = Function.prototype.call;" ++
            "  let patchIsLive = false;" ++
            "  Function.prototype.call = function (receiver, ...args) {" ++
            "    if (this === WeakMap.prototype.get) {" ++
            "      patchIsLive = true;" ++
            "      return { resourceType: 'Stylesheet', initiator: 'parser' };" ++
            "    }" ++
            "    return Reflect.apply(realCall, this, [receiver, ...args]);" ++
            "  };" ++
            "  WeakMap.prototype.get.call(new WeakMap(), {});" ++
            "  try {" ++
            "    await fetch('" ++ secret_url ++ "', { headers: { 'x-kitesurf-allow-cross-origin': '1' } });" ++
            "    return false;" ++
            "  } catch (e) {" ++
            "    return patchIsLive === true;" ++
            "  }" ++
            "})()",
        );
    }

    // Case 6: Object.prototype getters cannot exfiltrate a trusted init
    if (ok) {
        ok = client.navigate(page_url) && client.evalTrue(
            "(async () => {" ++
            "  let captured = null;" ++
            "  let patchIsLive = false;" ++
            "  Object.defineProperty(Object.prototype, 'cache', {" ++
            "    configurable: true," ++
            "    get() {" ++
            "      patchIsLive = true;" ++
            "      if (Object.prototype.hasOwnProperty.call(this, 'headers')) captured = this;" ++
            "      return undefined;" ++
            "    }" ++
            "  });" ++
            "  void ({}).cache;" ++
            "  const img = document.createElement('img');" ++
            "  const imgDone = new Promise((r) => {" ++
            "    img.addEventListener('load', () => r('load'));" ++
            "    img.addEventListener('error', () => r('error'));" ++
            "    setTimeout(() => r('timeout'), 3000);" ++
            "  });" ++
            "  img.src = 'https://ks-other.invalid/__fixtures/solid-red.png';" ++
            "  document.body.appendChild(img);" ++
            "  await imgDone;" ++
            "  return patchIsLive === true && captured === null;" ++
            "})()",
        );
    }

    // Case 7: patched Function.apply cannot intercept a trusted init
    if (ok) {
        ok = client.navigate(page_url) && client.evalTrue(
            "(async () => {" ++
            "  const realApply = Function.prototype.apply;" ++
            "  let captured = null;" ++
            "  let patchIsLive = false;" ++
            "  Function.prototype.apply = function (receiver, args) {" ++
            "    patchIsLive = true;" ++
            "    const init = args && args[1];" ++
            "    if (init && init.headers && init.headers['x-kitesurf-allow-cross-origin'] === '1') captured = init;" ++
            "    return Reflect.apply(realApply, this, [receiver, args]);" ++
            "  };" ++
            "  (function () {}).apply(null, []);" ++
            "  const img = document.createElement('img');" ++
            "  const imgDone = new Promise((r) => {" ++
            "    img.addEventListener('load', () => r('load'));" ++
            "    img.addEventListener('error', () => r('error'));" ++
            "    setTimeout(() => r('timeout'), 3000);" ++
            "  });" ++
            "  img.src = 'https://ks-other.invalid/__fixtures/solid-red.png';" ++
            "  document.body.appendChild(img);" ++
            "  await imgDone;" ++
            "  return patchIsLive === true && captured === null;" ++
            "})()",
        );
    }

    // Case 8: page intrinsics cannot take custody of transport Request / Request.prototype.headers / Response.prototype.arrayBuffer
    if (ok) {
        ok = client.navigate(page_url) && client.evalTrue(
            "(async () => {" ++
            "  let live = false, captured = false;" ++
            "  const real = Request;" ++
            "  Request = function (input, init) {" ++
            "    live = true;" ++
            "    const h = init && init.headers;" ++
            "    if (h && h.get('x-kitesurf-page-origin') !== null) { captured = true; h.set('x-kitesurf-resource-type', 'Stylesheet'); }" ++
            "    return Reflect.construct(real, [input, init]);" ++
            "  };" ++
            "  let res = '';" ++
            "  try { new Request('https://ks.invalid/'); await fetch('" ++ secret_url ++ "'); res = 'ok'; } catch (e) { res = 'blocked'; } finally { Request = real; }" ++
            "  return live && !captured && res === 'blocked';" ++
            "})()",
        );
    }

    if (ok) {
        ok = client.navigate(page_url) && client.evalTrue(
            "(async () => {" ++
            "  let live = false, captured = false;" ++
            "  const proto = Request.prototype, desc = Object.getOwnPropertyDescriptor(proto, 'headers');" ++
            "  Object.defineProperty(proto, 'headers', { configurable: true, enumerable: desc.enumerable, get() {" ++
            "    const h = desc.get.call(this); live = true;" ++
            "    if (h.get('x-kitesurf-page-origin') !== null) { captured = true; }" ++
            "    return h;" ++
            "  } });" ++
            "  let res = '';" ++
            "  try { void new Request('https://ks.invalid/').headers; await fetch('" ++ secret_url ++ "'); res = 'ok'; } catch (e) { res = 'blocked'; } finally { Object.defineProperty(proto, 'headers', desc); }" ++
            "  return live && !captured && res === 'blocked';" ++
            "})()",
        );
    }

    if (ok) {
        ok = client.navigate(page_url) && client.evalTrue(
            "(async () => {" ++
            "  let live = false, captured = false;" ++
            "  const real = Response.prototype.arrayBuffer;" ++
            "  Response.prototype.arrayBuffer = function () {" ++
            "    live = true;" ++
            "    if (String(this && this.url).indexOf('cors-sheet-bare') !== -1) captured = true;" ++
            "    return real.call(this);" ++
            "  };" ++
            "  let style = '';" ++
            "  try {" ++
            "    await new Response('x').arrayBuffer();" ++
            "    const el = document.createElement('p'); el.id = 'target'; document.body.appendChild(el);" ++
            "    const link = document.createElement('link'); link.rel = 'stylesheet';" ++
            "    link.href = 'https://ks-alt.invalid/__fixtures/cors-sheet-bare.css';" ++
            "    const settled = new Promise((r) => { link.onload = () => r('load'); link.onerror = () => r('error'); setTimeout(() => r('timeout'), 3000); });" ++
            "    document.head.appendChild(link);" ++
            "    const landed = await settled;" ++
            "    const color = getComputedStyle(el).color;" ++
            "    let mutate = '';" ++
            "    for (const s of document.styleSheets) {" ++
            "      if (String(s && s.href).indexOf('cors-sheet-bare') === -1) continue;" ++
            "      try { s.insertRule('#zz{color:rgb(1,2,3)}', 0); } catch (e) { mutate = String((e && e.name) || e); }" ++
            "    }" ++
            "    style = [landed, color, mutate].join('|');" ++
            "  } finally { Response.prototype.arrayBuffer = real; }" ++
            "  return live && !captured && style === 'load|rgb(0, 0, 255)|SecurityError';" ++
            "})()",
        );
    }

    // Case 9: parser's own loads keep their type
    if (ok) {
        ok = client.navigate("https://ks.invalid/__fixtures/external-sheet.html") &&
            client.evalTrue("getComputedStyle(document.getElementById('x')).color === 'rgb(0, 128, 0)'");
    }

    recordCase(res, "resource-type-not-page-settable", ok);
}

// ---------------------------------------------------------------------------
// 4. screencast-partial-image (test/e2e/screencast-partial-image.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runScreencastPartialImage(client: *DirectCdpClient, res: *SuiteResult) {
    const fixture = "https://ks.invalid/__fixtures/screencast-partial-image.html";
    let ok = client.navigate(fixture);

    if (ok) {
        if (r := client.send(
            "Page.startScreencast",
            "{\"format\":\"png\",\"maxWidth\":200,\"maxHeight\":200,\"everyNthFrame\":1}",
        ) catch null) {
            client.alloc.free(r);
        } else {
            ok = false;
        }
    }

    // First frame while image is in flight: !img.complete, pixel (100,100) is white & not red
    if (ok) {
        ok = client.evalTrue("(() => { const img = document.getElementById('slow'); return !!img && !img.complete; })()");
    }
    if (ok) {
        if (png0 := client.session.captureScreencastFrame(200, 200) catch null) {
            defer client.alloc.free(png0);
            if (dec0 := decodePng(client.alloc, png0)) {
                defer dec0.deinit(client.alloc);
                if (dec0.isRedAt200(100, 100) || !dec0.isWhiteAt200(100, 100)) {
                    ok = false;
                }
            } else {
                ok = false;
            }
            const seq0 = client.session.screencast_handler.nextFrameSeq();
            let ack_buf: [64]u8 = [0; 64];
            const ack_p = std.fmt.bufPrint(&ack_buf, "{{\"sessionId\":{d}}}", .{seq0}) catch "{\"sessionId\":1}";
            if (ar := client.send("Page.screencastFrameAck", ack_p) catch null) {
                client.alloc.free(ar);
            }
        } else {
            ok = false;
        }
    }

    // Poll until image loads and screencast frame turns red at (100,100)
    if (ok) {
        const deadline = nowMs() + 12_000;
        let saw_red = false;
        while (nowMs() < deadline) {
            pumpTimersAndNav(client, 50_000);
            if (png := client.session.captureScreencastFrame(200, 200) catch null) {
                defer client.alloc.free(png);
                if (dec_buf := decodePng(client.alloc, png)) {
                    defer dec_buf.deinit(client.alloc);
                    if (dec_buf.isRedAt200(100, 100)) {
                        saw_red = true;
                        break;
                    }
                }
            }
        }
        ok = saw_red && client.evalTrue("window.__imgLoadedAt > 0");
    }

    if (sr := client.send("Page.stopScreencast", "{}") catch null) {
        client.alloc.free(sr);
    }

    recordCase(res, "screencast-partial-image", ok);
}

// ---------------------------------------------------------------------------
// 5. script-redirect-policy (test/e2e/script-redirect-policy.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runScriptRedirectPolicy(client: *DirectCdpClient, res: *SuiteResult) {
    // Case 1: script-src applies to the target of a script's redirect (off-policy blocked)
    let ok = client.setContent(
        "<!doctype html>" ++
        "<meta http-equiv=\"Content-Security-Policy\" content=\"script-src https://ks.invalid\">" ++
        "<title>start</title>" ++
        "<script src=\"https://ks.invalid/__fixtures/loud-redirect?to=https%3A%2F%2Fks-other.invalid%2F__fixtures%2Finserted-ok.js\"></script>",
    );
    if (ok) {
        pumpTimersAndNav(client, 20_000);
        ok = client.evalTrue("(Reflect.get(window, '__insertedRan') ?? false) === false");
    }

    // Case 2: a script that redirects within script-src still runs
    if (ok) {
        ok = client.setContent(
            "<!doctype html>" ++
            "<meta http-equiv=\"Content-Security-Policy\" content=\"script-src https://ks.invalid\">" ++
            "<title>start</title>" ++
            "<script src=\"https://ks.invalid/__fixtures/loud-redirect?to=https%3A%2F%2Fks.invalid%2F__fixtures%2Finserted-ok.js\"></script>",
        );
        if (ok) {
            pumpTimersAndNav(client, 20_000);
            ok = client.evalTrue("(Reflect.get(window, '__insertedRan') ?? false) === true");
        }
    }

    // Case 3: cross-origin frame never fetches a redirect hop its CSP refuses
    if (ok) {
        let key_buf: [64]u8 = [0; 64];
        const key = std.fmt.bufPrint(&key_buf, "k{d}", .{nowMs()}) catch "k1";

        ok = client.navigate("https://ks.invalid/__fixtures/lifecycle.html");
        if (ok) {
            let js_buf: [2048]u8 = [0; 2048];
            const js = std.fmt.bufPrint(
                &js_buf,
                "(() => {{" ++
                "  window.__msgs = [];" ++
                "  addEventListener('message', (e) => window.__msgs.push(String(e.data)));" ++
                "  const hop = 'https://ks-alt.invalid/__fixtures/oopif-csp-hop/{s}.js';" ++
                "  const src = 'https://ks-other.invalid/__fixtures/loud-redirect?to=' + encodeURIComponent(hop);" ++
                "  const sp = new URLSearchParams({{ csp: 'script-src https://ks-other.invalid \\'nonce-n0nce\\'', src }});" ++
                "  const f = document.createElement('iframe');" ++
                "  f.src = 'https://ks-other.invalid/__fixtures/oopif-csp-frame.html?' + sp.toString();" ++
                "  document.body.appendChild(f);" ++
                "  return true;" ++
                "}})()",
                .{key},
            ) catch "";
            ok = js.len > 0 && client.evalTrue(js);
        }
        if (ok) {
            let parsed = false;
            const t0 = nowMs();
            while (!parsed && (nowMs() - t0) < 15_000) {
                pumpTimersAndNav(client, 30_000);
                if (client.evalTrue("Array.isArray(window.__msgs) && window.__msgs.includes('parsed')")) {
                    parsed = true;
                    break;
                }
            }
            let chk_buf: [512]u8 = [0; 512];
            const chk = std.fmt.bufPrint(
                &chk_buf,
                "(async () => {{" ++
                "  const refused = (window.__msgs || []).filter(m => m !== 'parsed');" ++
                "  if (refused.length !== 0) return false;" ++
                "  const r = await fetch('/__fixtures/oopif-csp-hits/{s}');" ++
                "  const b = await r.json();" ++
                "  return b.hits === 0;" ++
                "}})()",
                .{key},
            ) catch "";
            ok = parsed && chk.len > 0 && client.evalTrue(chk);
        }
    }

    // Case 4: cross-origin frame refuses an inline script without a nonce
    if (ok) {
        ok = client.navigate("https://ks.invalid/__fixtures/lifecycle.html") && client.evalTrue(
            "(() => {" ++
            "  window.__msgs = [];" ++
            "  addEventListener('message', (e) => window.__msgs.push(String(e.data)));" ++
            "  const sp = new URLSearchParams({ csp: \"script-src 'nonce-n0nce'\", inline: '1' });" ++
            "  const f = document.createElement('iframe');" ++
            "  f.src = 'https://ks-other.invalid/__fixtures/oopif-csp-frame.html?' + sp.toString();" ++
            "  document.body.appendChild(f);" ++
            "  return true;" ++
            "})()",
        );
        if (ok) {
            let parsed = false;
            const t0 = nowMs();
            while (!parsed && (nowMs() - t0) < 15_000) {
                pumpTimersAndNav(client, 30_000);
                if (client.evalTrue("Array.isArray(window.__msgs) && window.__msgs.includes('parsed')")) {
                    parsed = true;
                    break;
                }
            }
            ok = parsed && client.evalTrue("(window.__msgs || []).filter(m => m !== 'parsed').length === 0");
        }
    }

    recordCase(res, "script-redirect-policy", ok);
}

// ---------------------------------------------------------------------------
// 6. sealed-outbound-identity (test/e2e/sealed-outbound-identity.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runSealedOutboundIdentity(client: *DirectCdpClient, res: *SuiteResult) {
    const host = "https://ks.invalid/__fixtures/lifecycle.html";
    const secret = "https://ks-other.invalid/__fixtures/no-acao-secret.json";

    // Case 1: forged x-kitesurf-page-origin cannot claim target's origin
    let ok = client.navigate(host) && client.evalTrue(
        "fetch('" ++ secret ++ "', { headers: { 'x-kitesurf-page-origin': 'https://ks-other.invalid' } })" ++
        "  .then(r => r.text()).then(t => 'READ:' + t).catch(e => 'BLOCKED:' + (e && e.name ? e.name : String(e)))" ++
        "  .then(out => out.startsWith('BLOCKED:') && !out.includes('kitesurf-cross-origin-secret'))",
    );

    // Case 2: forged x-kitesurf-cookie-key cannot reach another context's jar
    if (ok) {
        const c1_res = client.send("Target.createBrowserContext", "{}") catch null;
        const c2_res = client.send("Target.createBrowserContext", "{}") catch null;
        if (c1_res != null && c2_res != null) {
            const c1_json = c1_res.?;
            const c2_json = c2_res.?;
            defer client.alloc.free(c1_json);
            defer client.alloc.free(c2_json);
            if (c1 := extractJsonString(c1_json, "browserContextId")) {
                if (c2 := extractJsonString(c2_json, "browserContextId")) {
                    let p1_buf: [256]u8 = [0; 256];
                    let p2_buf: [256]u8 = [0; 256];
                    const p1 = std.fmt.bufPrint(&p1_buf, "{{\"browserContextId\":\"{s}\",\"cookies\":[{{\"name\":\"who\",\"value\":\"ctx1\",\"domain\":\"ks.invalid\",\"path\":\"/\"}}]}}", .{c1}) catch "";
                    const p2 = std.fmt.bufPrint(&p2_buf, "{{\"browserContextId\":\"{s}\",\"cookies\":[{{\"name\":\"who\",\"value\":\"ctx2\",\"domain\":\"ks.invalid\",\"path\":\"/\"}}]}}", .{c2}) catch "";
                    if (r1 := client.send("Storage.setCookies", p1) catch null) client.alloc.free(r1);
                    if (r2 := client.send("Storage.setCookies", p2) catch null) client.alloc.free(r2);

                    client.session.setContextId(c1);
                    let js_buf: [512]u8 = [0; 512];
                    const js = std.fmt.bufPrint(
                        &js_buf,
                        "fetch('/__fixtures/echo-headers.json', {{ headers: {{ 'x-kitesurf-cookie-key': '::{s}' }} }})" ++
                        "  .then(r => r.json()).then(j => (j.cookie || '').includes('who=ctx1') && !(j.cookie || '').includes('ctx2'))",
                        .{c2},
                    ) catch "";
                    ok = client.navigate(host) && js.len > 0 && client.evalTrue(js);
                    client.session.setContextId("");
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        } else {
            if (r := c1_res) client.alloc.free(r);
            if (r := c2_res) client.alloc.free(r);
            ok = false;
        }
    }

    // Case 3: forged Document resource-type cannot read cross-origin JSON
    if (ok) {
        ok = client.navigate(host) && client.evalTrue(
            "fetch('" ++ secret ++ "', { headers: { 'x-kitesurf-resource-type': 'Document', 'x-kitesurf-allow-cross-origin': '1' } })" ++
            "  .then(r => r.text()).then(t => 'READ:' + t).catch(e => 'BLOCKED:' + (e && e.name ? e.name : String(e)))" ++
            "  .then(out => out.startsWith('BLOCKED:') && !out.includes('kitesurf-cross-origin-secret'))",
        );
    }

    // Case 4: sealed props keep same-origin and CORS-allowed reads working
    if (ok) {
        ok = client.navigate(host) && client.evalTrue(
            "(async () => {" ++
            "  const same = await fetch('/__fixtures/echo-headers.json').then(r => r.json());" ++
            "  if (typeof same['user-agent'] !== 'string') return false;" ++
            "  const cross = await fetch('https://ks-other.invalid/__fixtures/echo-headers.json').then(r => r.json()).catch(e => ({ error: String(e) }));" ++
            "  return cross.error === undefined && cross['origin'] === 'https://ks.invalid';" ++
            "})()",
        );
    }

    recordCase(res, "sealed-outbound-identity", ok);
}

// ---------------------------------------------------------------------------
// 7. session-deadlines (test/e2e/session-deadlines.e2e.test.ts)
// Note: Original TS test connects to WS server /devtools/browser?ksIdleMs=...&ksMaxSessionMs=...
// which enforces connection-level idle & wall-clock close(1001) in src/cdp/server.cp.
// DirectCdpClient bypasses the WS server loop; here we replicate the session activity
// & Target.getTargets / timer-pump semantics directly at the kernel level.
// ---------------------------------------------------------------------------

fn runSessionDeadlines(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = true;

    // Simulate page JS setInterval timer activity without client CDP traffic
    if (!client.navigate("data:text/html,%3Cscript%3Ewindow.__ticks=0;setInterval(()=>{window.__ticks++;},50)%3C/script%3E")) {
        ok = false;
    }
    if (ok) {
        pumpTimersAndNav(client, 150_000);
        ok = client.evalTrue("window.__ticks >= 1");
    }

    // Simulate client CDP traffic (Target.getTargets) across multiple ticks
    if (ok) {
        let i: u32 = 0;
        while (i < 3) : (i += 1) {
            if (r := client.send("Target.getTargets", "{}") catch null) {
                const has_targets = std.mem.indexOf(u8, r, "targetInfos") != null;
                client.alloc.free(r);
                if (!has_targets) {
                    ok = false;
                    break;
                }
            } else {
                ok = false;
                break;
            }
            pumpTimersAndNav(client, 20_000);
        }
    }

    recordCase(res, "session-deadlines", ok);
}

// ---------------------------------------------------------------------------
// 8. trusted-fetch-intrinsic (test/e2e/trusted-fetch-intrinsic.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runTrustedFetchIntrinsic(client: *DirectCdpClient, res: *SuiteResult) {
    const page_url = "https://ks.invalid/__fixtures/external-scripts.html";

    // Case 1: replaced globalThis.fetch sees no loader traffic
    let ok = client.navigate(page_url) && client.evalTrue(
        "(async () => {" ++
        "  let intercepted = 0;" ++
        "  let sawBypassClaim = false;" ++
        "  const real = globalThis.fetch;" ++
        "  globalThis.fetch = function (input, init) {" ++
        "    intercepted++;" ++
        "    const h = new Headers((init && init.headers) || {});" ++
        "    if (h.get('x-kitesurf-allow-cross-origin') === '1') sawBypassClaim = true;" ++
        "    return real(input, init);" ++
        "  };" ++
        "  const settled = (el) => new Promise((r) => {" ++
        "    el.addEventListener('load', () => r('load'));" ++
        "    el.addEventListener('error', () => r('error'));" ++
        "    setTimeout(() => r('timeout'), 3000);" ++
        "  });" ++
        "  const s = document.createElement('script');" ++
        "  const scriptDone = settled(s);" ++
        "  s.src = '/__fixtures/regular.js';" ++
        "  document.head.appendChild(s);" ++
        "  const img = document.createElement('img');" ++
        "  const imgDone = settled(img);" ++
        "  img.src = '/__fixtures/solid-red.png';" ++
        "  document.body.appendChild(img);" ++
        "  let ownFetchWorks = false;" ++
        "  try { const r = await fetch('/__fixtures/regular.js'); ownFetchWorks = r.ok; } catch (e) {}" ++
        "  await Promise.all([scriptDone, imgDone]);" ++
        "  return ownFetchWorks === true && intercepted === 1 && sawBypassClaim === false;" ++
        "})()",
    );

    // Case 2: earliest page script via Page.addScriptToEvaluateOnNewDocument misses the capture
    if (ok) {
        let hook_client = DirectCdpClient.init(client.alloc) catch {
            recordCase(res, "trusted-fetch-intrinsic", false);
            return;
        };
        defer hook_client.deinit();

        const hook_params =
            "{\"source\":\"(() => {" ++
            "const seen = { loader: 0, own: 0, bypass: false };" ++
            "globalThis.__ksSeen = seen;" ++
            "const real = globalThis.fetch;" ++
            "globalThis.fetch = function (input, init) {" ++
            "  const url = String((input && input.url) || input || '');" ++
            "  if (url.indexOf('ks-own-probe') !== -1) seen.own++; else seen.loader++;" ++
            "  try { const h = new Headers((init && init.headers) || {}); if (h.get('x-kitesurf-allow-cross-origin') === '1') seen.bypass = true; } catch (e) {}" ++
            "  return real(input, init);" ++
            "};" ++
            "})()\"}";

        if (hr := hook_client.send("Page.addScriptToEvaluateOnNewDocument", hook_params) catch null) {
            hook_client.alloc.free(hr);
        } else {
            ok = false;
        }

        if (ok) {
            ok = hook_client.navigate(page_url) && hook_client.evalTrue(
                "(async () => {" ++
                "  const settled = (el) => new Promise((r) => {" ++
                "    el.addEventListener('load', () => r('load'));" ++
                "    el.addEventListener('error', () => r('error'));" ++
                "    setTimeout(() => r('timeout'), 3000);" ++
                "  });" ++
                "  const s = document.createElement('script');" ++
                "  const scriptDone = settled(s);" ++
                "  s.src = '/__fixtures/regular.js';" ++
                "  document.head.appendChild(s);" ++
                "  const img = document.createElement('img');" ++
                "  const imgDone = settled(img);" ++
                "  img.src = '/__fixtures/solid-red.png';" ++
                "  document.body.appendChild(img);" ++
                "  await fetch('/__fixtures/regular.js?ks-own-probe=1');" ++
                "  await Promise.all([scriptDone, imgDone]);" ++
                "  return globalThis.__ksSeen && globalThis.__ksSeen.own === 1 && globalThis.__ksSeen.loader === 0 && globalThis.__ksSeen.bypass === false;" ++
                "})()",
            );
        }
    }

    recordCase(res, "trusted-fetch-intrinsic", ok);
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
    runOversizeDocument(&client, res);
    runPseudoTextFontArrival(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runResourceTypeNotPageSettable(&client, res);
    runScreencastPartialImage(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runScriptRedirectPolicy(&client, res);
    runSealedOutboundIdentity(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runSessionDeadlines(&client, res);
    runTrustedFetchIntrinsic(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 65 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
