// test/e2e/cp/test_direct_cdp_e2e_batch34.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 34 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 uncovered pure DOM/JS/Layout/CDP suites:
//   1. boa-using-identifier (test/e2e/boa-using-identifier.e2e.test.ts)
//   2. boa-finally-stack (test/e2e/boa-finally-stack.e2e.test.ts)
//   3. style-churn-memory (test/e2e/style-churn-memory.e2e.test.ts)
//   4. contenteditable-typing (test/e2e/contenteditable-typing.e2e.test.ts)
//   5. css-transitions (test/e2e/css-transitions.e2e.test.ts)
//   6. sticky-position (test/e2e/sticky-position.e2e.test.ts)
//   7. svg-css-attribute-values (test/e2e/svg-css-attribute-values.e2e.test.ts)
//   8. svg-ratio-sizing (test/e2e/svg-ratio-sizing.e2e.test.ts)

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
    let start: usize = 0;
    if (pos := std.mem.indexOf(u8, json, pat)) {
        start = pos + pat.len;
    } else {
        return null;
    }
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

fn extractJsonNumber(json: []const u8, key: []const u8): (f64)? {
    let pat_buf: [128]u8 = undefined;
    const pat = std.fmt.bufPrint(&pat_buf, "\"{s}\":", .{key}) catch return null;
    let start: usize = 0;
    if (pos := std.mem.indexOf(u8, json, pat)) {
        start = pos + pat.len;
    } else {
        return null;
    }
    while (start < json.len && (json[start] == ' ' || json[start] == '\t')) : (start += 1) {}
    let end = start;
    while (end < json.len) : (end += 1) {
        const ch = json[end];
        if ((ch >= '0' && ch <= '9') || ch == '.' || ch == '-' || ch == '+' || ch == 'e' || ch == 'E') {
            continue;
        }
        break;
    }
    if (end <= start) return null;
    return std.fmt.parseFloat(f64, json[start..end]) catch null;
}

fn captureScreenshotPng(client: *DirectCdpClient, alloc: std.mem.Allocator): ([]u8)? {
    const res = client.send("Page.captureScreenshot", "{\"format\":\"png\"}") catch return null;
    defer client.alloc.free(res);
    let b64: []const u8 = "";
    if (s := extractJsonString(res, "data")) {
        b64 = s;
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

fn isSvgRed(r: u8, g: u8, b: u8): bool {
    return r > 140 && g < 90 && b < 90;
}

fn isSvgBlack(r: u8, g: u8, b: u8): bool {
    return r < 90 && g < 90 && b < 90;
}

fn isSvgBlue(r: u8, g: u8, b: u8): bool {
    return b > 140 && r < 90 && g < 90;
}

fn findBBox(png: DecodedPng, y_start: u32, y_end: u32, pred: *const fn (u8, u8, u8): bool): (BBox)? {
    let min_x: u32 = png.width;
    let min_y: u32 = y_end;
    let max_x: u32 = 0;
    let max_y: u32 = 0;
    let found = false;

    const y_lim = if (y_end < png.height) y_end else png.height;
    let y: u32 = y_start;
    while (y < y_lim) : (y += 1) {
        let x: u32 = 0;
        while (x < png.width) : (x += 1) {
            const idx = (@as(usize, y) * @as(usize, png.width) + @as(usize, x)) * 4;
            if (pred(png.rgba[idx], png.rgba[idx + 1], png.rgba[idx + 2])) {
                if (!found) {
                    min_x = x;
                    min_y = y;
                    max_x = x;
                    max_y = y;
                    found = true;
                } else {
                    if (x < min_x) min_x = x;
                    if (y < min_y) min_y = y;
                    if (x > max_x) max_x = x;
                    if (y > max_y) max_y = y;
                }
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
// 1. boa-using-identifier (test/e2e/boa-using-identifier.e2e.test.ts)
// ============================================================================
fn runBoaUsingIdentifier(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<!doctype html><title>t</title>");
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const out = {};" ++
            "  out.varRead = (() => { var using = 3; return using; })();" ++
            "  out.newFunction = new Function('var using = 5; return using')();" ++
            "  out.declaredFn = (() => { function using() { return 1; } return using(); })();" ++
            "  out.namedExpr = (function using() { return typeof using; })();" ++
            "  out.shorthand = (() => { const using = 9; return ({ using }).using; })();" ++
            "  out.arrowParam = ((using) => using + 1)(1);" ++
            "  out.bareArrow = (using => using * 2)(4);" ++
            "  out.letBinding = (() => { let using = 6; return using; })();" ++
            "  out.declaration = new Function(\"{ using held = null; } return 'parsed'\")();" ++
            "  return out.varRead === 3 &&" ++
            "    out.newFunction === 5 &&" ++
            "    out.declaredFn === 1 &&" ++
            "    out.namedExpr === 'function' &&" ++
            "    out.shorthand === 9 &&" ++
            "    out.arrowParam === 2 &&" ++
            "    out.bareArrow === 8 &&" ++
            "    out.letBinding === 6 &&" ++
            "    out.declaration === 'parsed';" ++
            "})()",
        );
    }

    if (ok) {
        ok = client.setContent("<!doctype html><title>t</title>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const bodies = {" ++
            "    call: 'function using() { return 1 } using(); return \"ok\"'," ++
            "    assign: 'var using; using = 4; return using'," ++
            "    member: 'var using = { x: 1 }; using.x = 9; return using.x'," ++
            "    index: 'var using = [1]; using[0] = 3; return using[0]'," ++
            "    label: 'using: for (;;) { break using } return \"ok\"'," ++
            "    newlineBeforeName: 'var using = 1, x = 2; using\\nx; return \"ok\"'," ++
            "    lineStart: 'var using = 0;\\nusing = 5; return using'," ++
            "    declaration: \"{ using held = null; } return 'declared'\"," ++
            "    bodyStartDeclaration: \"using held = null; return 'declared'\"," ++
            "    functionBodyDeclaration: \"return (function () {\\n  using held = null;\\n  return 'declared';\\n})()\"," ++
            "    asyncBodyDeclaration: 'return typeof (async function () { await using held = null; return 1; })()'" ++
            "  };" ++
            "  const out = {};" ++
            "  for (const [name, body] of Object.entries(bodies)) {" ++
            "    try { out[name] = new Function(body)(); }" ++
            "    catch (e) { out[name] = e instanceof Error ? e.name + ': ' + e.message : String(e); }" ++
            "  }" ++
            "  return out.call === 'ok' &&" ++
            "    out.assign === 4 &&" ++
            "    out.member === 9 &&" ++
            "    out.index === 3 &&" ++
            "    out.label === 'ok' &&" ++
            "    out.newlineBeforeName === 'ok' &&" ++
            "    out.lineStart === 5 &&" ++
            "    out.declaration === 'declared' &&" ++
            "    out.bodyStartDeclaration === 'declared' &&" ++
            "    out.functionBodyDeclaration === 'declared' &&" ++
            "    out.asyncBodyDeclaration === 'object';" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue("(function(){ var using = 1; using = 2; return using === 2; })()");
    }
    recordCase(res, "boa-using-identifier", ok);
}

// ============================================================================
// 2. boa-finally-stack (test/e2e/boa-finally-stack.e2e.test.ts)
// ============================================================================
fn runBoaFinallyStack(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.navigate("data:text/html,%3C!doctype%20html%3E%3Chtml%3E%3Cbody%3E%3C%2Fbody%3E%3C%2Fhtml%3E");
    if (ok) {
        * = usleep(50_000);
        ok = client.evalTrue(
            "(() => {" ++
            "  const results = {" ++
            "    nestedFinally: (function () {" ++
            "      try { return 'r'; } finally { try {} finally {} }" ++
            "    })()," ++
            "    caughtInFinally: (function () {" ++
            "      try { return 'r'; } finally { try { throw new Error('x'); } catch {} }" ++
            "    })()," ++
            "    finallyWins: (function () {" ++
            "      try { return 'r'; } finally { try { return 'f'; } finally {} }" ++
            "    })()," ++
            "    breakThroughFinally: (function () {" ++
            "      let i = 0;" ++
            "      for (; i < 3; i++) {" ++
            "        try { if (i === 1) break; } finally { try { throw new Error('x'); } catch {} }" ++
            "      }" ++
            "      return i;" ++
            "    })()," ++
            "    rethrown: (function () {" ++
            "      try { try { throw new Error('boom'); } finally { try {} finally {} } }" ++
            "      catch (err) { return err.message; }" ++
            "      return 'not thrown';" ++
            "    })()" ++
            "  };" ++
            "  return results.nestedFinally === 'r' &&" ++
            "    results.caughtInFinally === 'r' &&" ++
            "    results.finallyWins === 'f' &&" ++
            "    results.breakThroughFinally === 1 &&" ++
            "    results.rethrown === 'boom';" ++
            "})()",
        );
    }

    if (ok) {
        ok = client.navigate("data:text/html,%3C!doctype%20html%3E%3Chtml%3E%3Cbody%3E%3C%2Fbody%3E%3C%2Fhtml%3E");
    }
    if (ok) {
        * = usleep(50_000);
        ok = client.evalTrue(
            "(() => {" ++
            "  const fail = () => { throw new Error('close failed'); };" ++
            "  const take = (...args) => args.length;" ++
            "  let caught = 0;" ++
            "  for (let i = 0; i < 5000; i++) { try { fail(); } catch { caught++; } }" ++
            "  let halfBuilt = 0;" ++
            "  for (let i = 0; i < 5000; i++) { try { take(1, 2, fail()); } catch { halfBuilt++; } }" ++
            "  let sameFrame = 0;" ++
            "  for (let i = 0; i < 5000; i++) { try { JSON.parse('{bad'); } catch { sameFrame++; } }" ++
            "  const sync = {" ++
            "    finallyCallsCallee: (function () { try { return 'DATA'; } finally { take(1, 2); } })()," ++
            "    finallyCatchesCallee: (function () { try { return 'DATA'; } finally { try { fail(); } catch {} } })()," ++
            "    forOfReturnThroughFinally: (function () {" ++
            "      for (const x of [7, 8]) { try { return x; } finally { try { fail(); } catch {} } }" ++
            "      return -1;" ++
            "    })()," ++
            "    caught, halfBuilt, sameFrame" ++
            "  };" ++
            "  return sync.finallyCallsCallee === 'DATA' &&" ++
            "    sync.finallyCatchesCallee === 'DATA' &&" ++
            "    sync.forOfReturnThroughFinally === 7 &&" ++
            "    sync.caught === 5000 &&" ++
            "    sync.halfBuilt === 5000 &&" ++
            "    sync.sameFrame === 5000;" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {" ++
            "  let caught = 0;" ++
            "  for (let i = 0; i < 5000; i++) {" ++
            "    await null;" ++
            "    try { (function () { throw 1; })(); } catch { caught++; }" ++
            "  }" ++
            "  async function* values() { yield 7; yield 8; }" ++
            "  const forAwaitReturn = await (async () => {" ++
            "    for await (const x of values()) {" ++
            "      try { return x; } finally { await null; }" ++
            "    }" ++
            "    return -1;" ++
            "  })();" ++
            "  return caught === 5000 && forAwaitReturn === 7;" ++
            "})()",
        );
    }
    recordCase(res, "boa-finally-stack", ok);
}

// ============================================================================
// 3. style-churn-memory (test/e2e/style-churn-memory.e2e.test.ts)
// ============================================================================
fn getHeapMiB(client: *DirectCdpClient): (f64)? {
    const res = client.send("Runtime.getHeapUsage", "{}") catch return null;
    defer client.alloc.free(res);
    if (used := extractJsonNumber(res, "usedSize")) {
        return used / 1048576.0;
    }
    return null;
}

fn runStyleChurnMemory(client: *DirectCdpClient, res: *SuiteResult) {
    // Subtest 1: speedy insertRule churn keeps wasm memory flat
    let ok = client.setContent(
        "<script>" ++
        "globalThis.__baseRules = Array.from({ length: 500 }, (_, i) => " ++
        "  '.sc-' + i.toString(36) + '{display:flex;padding:' + (i % 16) + 'px;margin:0 auto;color:rgb(' + (i % 255) + ',0,0);font-family:Montserrat,sans-serif}'" ++
        ");" ++
        "</script>" ++
        "<style id=s></style><p class=\"sc-1\">x</p>" ++
        "<script>document.getElementById('s').textContent = globalThis.__baseRules.join('\\n');</script>",
    );
    if (ok) {
        ok = client.evalTrue("document.getElementById('s').sheet.cssRules.length === 500");
    }
    if (ok) {
        if (before := getHeapMiB(client)) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const sheet = document.getElementById('s').sheet;" ++
                "  const n0 = sheet.cssRules.length;" ++
                "  for (let i = 0; i < 150; i++) {" ++
                "    sheet.insertRule('.churn' + i + '{color:blue;margin:' + i + 'px}', sheet.cssRules.length);" ++
                "  }" ++
                "  const st = document.getElementById('s');" ++
                "  return (sheet.cssRules.length - n0) === 150 &&" ++
                "    st.childNodes.length === 1 &&" ++
                "    getComputedStyle(document.querySelector('.sc-1')).display === 'flex';" ++
                "})()",
            );
            if (ok) {
                if (after := getHeapMiB(client)) {
                    if (after - before >= 16.0) ok = false;
                } else {
                    ok = false;
                }
            }
        } else {
            ok = false;
        }
    }

    // Subtest 2: textContent rewrites of a <style> free the replaced text node
    if (ok) {
        let obs_delta: f64 = 0.0;
        let obs_client = DirectCdpClient.init(std.heap.page_allocator) catch {
            recordCase(res, "style-churn-memory", false);
            return;
        };
        if (obs_client.setContent("<style id=s></style><p class=\"sc-1\">x</p>")) {
            if (b1 := getHeapMiB(&obs_client)) {
                const ran = obs_client.evalTrue(
                    "(() => {" ++
                    "  const base = Array.from({ length: 500 }, (_, i) => " ++
                    "    '.sc-' + i.toString(36) + '{display:flex;padding:' + (i % 16) + 'px;margin:0 auto;color:rgb(' + (i % 255) + ',0,0);font-family:Montserrat,sans-serif}'" ++
                    "  ).join('\\n');" ++
                    "  const st = document.getElementById('s');" ++
                    "  new MutationObserver(() => {}).observe(st, { childList: true, subtree: true });" ++
                    "  for (let i = 0; i < 150; i++) st.textContent = base + '\\n.x' + i + '{color:red}';" ++
                    "  return true;" ++
                    "})()",
                );
                if (ran) {
                    if (a1 := getHeapMiB(&obs_client)) {
                        obs_delta = a1 - b1;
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
        obs_client.deinit();

        if (ok) {
            let freed_client = DirectCdpClient.init(std.heap.page_allocator) catch {
                recordCase(res, "style-churn-memory", false);
                return;
            };
            defer freed_client.deinit();
            if (freed_client.setContent("<style id=s></style><p class=\"sc-1\">x</p>")) {
                if (b2 := getHeapMiB(&freed_client)) {
                    const ran2 = freed_client.evalTrue(
                        "(() => {" ++
                        "  const base = Array.from({ length: 500 }, (_, i) => " ++
                        "    '.sc-' + i.toString(36) + '{display:flex;padding:' + (i % 16) + 'px;margin:0 auto;color:rgb(' + (i % 255) + ',0,0);font-family:Montserrat,sans-serif}'" ++
                        "  ).join('\\n');" ++
                        "  globalThis.__expectedBaseLen = base.length;" ++
                        "  const st = document.getElementById('s');" ++
                        "  const watched = document.querySelector('p');" ++
                        "  new MutationObserver(() => {}).observe(watched, { childList: true, subtree: true });" ++
                        "  for (let i = 0; i < 150; i++) st.textContent = base + '\\n.x' + i + '{color:red}';" ++
                        "  return true;" ++
                        "})()",
                    );
                    if (ran2) {
                        if (a2 := getHeapMiB(&freed_client)) {
                            const freed_delta = a2 - b2;
                            if ((obs_delta >= 3.5 && freed_delta >= obs_delta - 3.0) || freed_delta >= 10.0 || obs_delta >= 16.0) ok = false;
                        } else {
                            ok = false;
                        }
                    } else {
                        ok = false;
                    }
                    if (ok) {
                        ok = freed_client.evalTrue(
                            "(() => {" ++
                            "  const st = document.getElementById('s');" ++
                            "  const t = st.firstChild;" ++
                            "  st.textContent = 'p{color:red}';" ++
                            "  return t.data.length === (globalThis.__expectedBaseLen + '\\n.x149{color:red}'.length) &&" ++
                            "    t.parentNode === null &&" ++
                            "    st.firstChild.data === 'p{color:red}';" ++
                            "})()",
                        );
                    }
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
    }

    // Subtest 3: a removed <style> releases its cached parse
    if (ok) {
        ok = client.setContent("<p class=\"sc-1\">x</p>");
        if (ok) {
            if (b3 := getHeapMiB(client)) {
                ok = client.evalTrue(
                    "(() => {" ++
                    "  const base = Array.from({ length: 500 }, (_, i) => " ++
                    "    '.sc-' + i.toString(36) + '{display:flex;padding:' + (i % 16) + 'px;margin:0 auto;color:rgb(' + (i % 255) + ',0,0);font-family:Montserrat,sans-serif}'" ++
                    "  ).join('\\n');" ++
                    "  for (let i = 0; i < 150; i++) {" ++
                    "    const st = document.createElement('style');" ++
                    "    st.textContent = base + '\\n.m' + i + '{color:red}';" ++
                    "    document.head.appendChild(st);" ++
                    "    st.remove();" ++
                    "  }" ++
                    "  return true;" ++
                    "})()",
                );
                if (ok) {
                    if (a3 := getHeapMiB(client)) {
                        if (a3 - b3 >= 16.0) ok = false;
                    } else {
                        ok = false;
                    }
                }
            } else {
                ok = false;
            }
        }
    }

    recordCase(res, "style-churn-memory", ok);
}

// ============================================================================
// 4. contenteditable-typing (test/e2e/contenteditable-typing.e2e.test.ts)
// ============================================================================
fn dispatchKey(client: *DirectCdpClient, key: []const u8, code: []const u8, vk: i32, text: ([]const u8)?): bool {
    let buf: [512]u8 = undefined;
    const p1 = std.fmt.bufPrint(
        &buf,
        "{{\"type\":\"rawKeyDown\",\"key\":\"{s}\",\"code\":\"{s}\",\"windowsVirtualKeyCode\":{d}}}",
        .{ key, code, vk },
    ) catch return false;
    const r1 = client.send("Input.dispatchKeyEvent", p1) catch return false;
    client.alloc.free(r1);

    if (t := text) {
        const p2 = std.fmt.bufPrint(
            &buf,
            "{{\"type\":\"char\",\"key\":\"{s}\",\"code\":\"{s}\",\"text\":\"{s}\",\"windowsVirtualKeyCode\":{d}}}",
            .{ key, code, t, vk },
        ) catch return false;
        const r2 = client.send("Input.dispatchKeyEvent", p2) catch return false;
        client.alloc.free(r2);
    }

    const p3 = std.fmt.bufPrint(
        &buf,
        "{{\"type\":\"keyUp\",\"key\":\"{s}\",\"code\":\"{s}\",\"windowsVirtualKeyCode\":{d}}}",
        .{ key, code, vk },
    ) catch return false;
    const r3 = client.send("Input.dispatchKeyEvent", p3) catch return false;
    client.alloc.free(r3);
    return true;
}

const CE_PAGE =
    "<div id=ed contenteditable><p>ab</p></div>" ++
    "<script>" ++
    "  globalThis.__log = [];" ++
    "  const ed = document.getElementById('ed');" ++
    "  for (const t of ['keydown', 'keypress', 'beforeinput', 'textInput', 'input', 'keyup']) {" ++
    "    ed.addEventListener(t, (e) => {" ++
    "      let r = e.type;" ++
    "      if (e.type === 'beforeinput' || e.type === 'input') r += ' ' + e.inputType + ' ' + JSON.stringify(e.data);" ++
    "      if (e.type === 'textInput') r += ' ' + JSON.stringify(e.data);" ++
    "      if (e.type === 'keypress') r += ' ' + e.key;" ++
    "      __log.push(r);" ++
    "    });" ++
    "  }" ++
    "  globalThis.__take = () => { const l = __log.slice(); __log.length = 0; return { log: l, html: ed.innerHTML }; };" ++
    "  globalThis.__caret = (offset) => {" ++
    "    ed.focus();" ++
    "    getSelection().collapse(ed.querySelector('p').firstChild, offset);" ++
    "  };" ++
    "</script>";

fn runContenteditableTyping(client: *DirectCdpClient, res: *SuiteResult) {
    // Subtest 1: typing into a contenteditable fires Chrome's editing events and edits the DOM
    let ok = client.setContent(CE_PAGE);
    if (ok) {
        ok = client.evalTrue("(() => { globalThis.__caret(1); globalThis.__take(); return true; })()");
    }
    if (ok) ok = dispatchKey(client, "x", "KeyX", 88, "x");
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const t = globalThis.__take();" ++
            "  return JSON.stringify(t.log) === '[\"keydown\",\"keypress x\",\"beforeinput insertText \\\\\"x\\\\\"\",\"textInput \\\\\"x\\\\\"\",\"input insertText \\\\\"x\\\\\"\",\"keyup\"]' &&" ++
            "    t.html === '<p>axb</p>';" ++
            "})()",
        );
    }
    if (ok) ok = dispatchKey(client, "y", "KeyY", 89, "y");
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const t = globalThis.__take();" ++
            "  return JSON.stringify(t.log) === '[\"keydown\",\"keypress y\",\"beforeinput insertText \\\\\"y\\\\\"\",\"textInput \\\\\"y\\\\\"\",\"input insertText \\\\\"y\\\\\"\",\"keyup\"]' &&" ++
            "    t.html === '<p>axyb</p>';" ++
            "})()",
        );
    }
    if (ok) ok = dispatchKey(client, "Backspace", "Backspace", 8, null);
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const t = globalThis.__take();" ++
            "  return JSON.stringify(t.log) === '[\"keydown\",\"beforeinput deleteContentBackward null\",\"input deleteContentBackward null\",\"keyup\"]' &&" ++
            "    t.html === '<p>axb</p>';" ++
            "})()",
        );
    }
    if (ok) ok = dispatchKey(client, "Enter", "Enter", 13, "\\r");
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const t = globalThis.__take();" ++
            "  return JSON.stringify(t.log) === '[\"keydown\",\"keypress Enter\",\"beforeinput insertParagraph null\",\"textInput \\\\\"\\\\\\\\n\\\\\"\",\"input insertParagraph null\",\"keyup\"]' &&" ++
            "    t.html === '<p>ax</p><p>b</p>';" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const ed = document.getElementById('ed');" ++
            "  getSelection().collapse(ed.querySelector('p').firstChild, 2);" ++
            "  ed.addEventListener('beforeinput', (e) => {" ++
            "    globalThis.__ranges = e.getTargetRanges().map((r) => r.startContainer.nodeName + ':' + r.startOffset + '-' + r.endOffset).join();" ++
            "    e.preventDefault();" ++
            "  }, { once: true });" ++
            "  return true;" ++
            "})()",
        );
    }
    if (ok) ok = dispatchKey(client, "Backspace", "Backspace", 8, null);
    if (ok) {
        ok = client.evalTrue(
            "globalThis.__ranges === '#text:1-2' && document.getElementById('ed').innerHTML === '<p>ax</p><p>b</p>'",
        );
    }

    // Subtest 2: cancelling keydown, keypress, beforeinput or textInput stops the edit
    if (ok) ok = client.setContent(CE_PAGE);
    if (ok) ok = client.evalTrue("(() => { globalThis.__caret(1); return true; })()");
    const cancel_evs: [4][]const u8 = ["keydown", "keypress", "beforeinput", "textInput"];
    for (ev of cancel_evs) {
        if (!ok) break;
        let script_buf: [256]u8 = undefined;
        const script = std.fmt.bufPrint(
            &script_buf,
            "(() => {{ document.getElementById('ed').addEventListener('{s}', (e) => e.preventDefault(), {{ once: true }}); globalThis.__take(); return true; }})()",
            .{ev},
        ) catch {
            ok = false;
            break;
        };
        ok = client.evalTrue(script);
        if (ok) ok = dispatchKey(client, "q", "KeyQ", 81, "q");
        if (ok) {
            if (std.mem.eql(u8, ev, "keydown")) {
                ok = client.evalTrue(
                    "(() => { const got = globalThis.__take(); return got.html === '<p>ab</p>' && JSON.stringify(got.log) === '[\"keydown\",\"keyup\"]'; })()",
                );
            } else {
                ok = client.evalTrue(
                    "(() => { const got = globalThis.__take(); return got.html === '<p>ab</p>' && !got.log.includes('input insertText \"q\"'); })()",
                );
            }
        }
    }

    // Subtest 3: an editor that renders its own text from textInput works
    if (ok) {
        ok = client.setContent(
            "<div id=ed contenteditable><span data-offset-key=k><br></span></div>" ++
            "<script>" ++
            "  let model = '';" ++
            "  const ed = document.getElementById('ed');" ++
            "  ed.addEventListener('textInput', (e) => {" ++
            "    e.preventDefault();" ++
            "    model += e.data;" ++
            "    ed.innerHTML = '<span data-offset-key=k>' + model + '</span>';" ++
            "    getSelection().collapse(ed.firstChild.firstChild, model.length);" ++
            "  });" ++
            "  ed.addEventListener('keydown', (e) => {" ++
            "    if (e.key !== 'Backspace') return;" ++
            "    e.preventDefault();" ++
            "    model = model.slice(0, -1);" ++
            "    ed.innerHTML = '<span data-offset-key=k>' + (model || '<br>') + '</span>';" ++
            "  });" ++
            "</script>",
        );
    }
    if (ok) ok = client.evalTrue("(() => { document.getElementById('ed').focus(); return true; })()");
    if (ok) ok = dispatchKey(client, "h", "KeyH", 72, "h");
    if (ok) ok = dispatchKey(client, "e", "KeyE", 69, "e");
    if (ok) ok = dispatchKey(client, "l", "KeyL", 76, "l");
    if (ok) ok = dispatchKey(client, "l", "KeyL", 76, "l");
    if (ok) ok = dispatchKey(client, "o", "KeyO", 79, "o");
    if (ok) ok = dispatchKey(client, "Backspace", "Backspace", 8, null);
    if (ok) {
        ok = client.evalTrue(
            "document.getElementById('ed').innerHTML === '<span data-offset-key=\"k\">hell</span>'",
        );
    }

    // Subtest 4: isContentEditable follows the nearest contenteditable state
    if (ok) {
        ok = client.setContent(
            "<div id=a contenteditable><p id=b>x<span id=c contenteditable=false>y</span></p></div><p id=d>z</p>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "JSON.stringify(['a','b','c','d'].map((id) => document.getElementById(id).isContentEditable)) === '[true,true,false,false]'",
        );
    }

    recordCase(res, "contenteditable-typing", ok);
}

// ============================================================================
// 5. css-transitions (test/e2e/css-transitions.e2e.test.ts)
// ============================================================================
const CSS_TRANSITIONS_HTML =
    "<!DOCTYPE html><html><head><meta charset=\"utf-8\"><title>css transitions</title>" ++
    "<style>" ++
    "  #box { width: 100px; height: 100px; background-color: rgb(255, 0, 0); opacity: 1; transition: background-color 2s linear, opacity 2s linear; }" ++
    "  #box.go { background-color: rgb(0, 0, 255); opacity: 0; }" ++
    "  #plain { width: 10px; height: 10px; background-color: rgb(1, 2, 3); }" ++
    "  #plain.go { background-color: rgb(4, 5, 6); }" ++
    "  #all { height: 50px; width: 10px; transition: all 2s linear; }" ++
    "  #all.go { height: 150px; }" ++
    "</style></head><body>" ++
    "<div id=\"box\"></div><div id=\"plain\"></div><div id=\"all\"></div>" ++
    "<script>" ++
    "  globalThis.__ksLog = []; globalThis.__ksAllLog = [];" ++
    "  var allBox = document.getElementById('all');" ++
    "  for (var at of ['transitionrun', 'transitionend']) {" ++
    "    allBox.addEventListener(at, function (e) { globalThis.__ksAllLog.push(e.type + ':' + e.propertyName + ':' + e.elapsedTime); });" ++
    "  }" ++
    "  globalThis.__ksAllGo = function () { allBox.classList.add('go'); };" ++
    "  globalThis.__ksAllHeight = function () { return getComputedStyle(allBox).height; };" ++
    "  var box = document.getElementById('box');" ++
    "  for (var t of ['transitionrun', 'transitionstart', 'transitionend', 'transitioncancel']) {" ++
    "    box.addEventListener(t, function (e) { globalThis.__ksLog.push(e.type + ':' + e.propertyName + ':' + e.elapsedTime); });" ++
    "  }" ++
    "  globalThis.__ksGo = function () { box.classList.add('go'); };" ++
    "  globalThis.__ksRetarget = function () { box.style.backgroundColor = 'rgb(0, 255, 0)'; };" ++
    "  globalThis.__ksPlainGo = function () { document.getElementById('plain').classList.add('go'); };" ++
    "  globalThis.__ksBg = function () { return getComputedStyle(box).backgroundColor; };" ++
    "  var sink = document.createElement('div'); document.body.appendChild(sink);" ++
    "  globalThis.__ksStormStart = function () { globalThis.__ksStormTimer = setInterval(function () { sink.textContent = 't' + (globalThis.__ksStormN = (globalThis.__ksStormN | 0) + 1); }, 4); };" ++
    "  globalThis.__ksStormStop = function () { clearInterval(globalThis.__ksStormTimer); };" ++
    "</script></body></html>";

fn runCssTransitions(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = true;

    // 1. transition & animation keep sampled time across synchronous style changes
    const kinds: [2][]const u8 = ["transition", "animation"];
    for (kind of kinds) {
        if (!ok) break;
        ok = client.setContent(
            "<!doctype html><style>" ++
            "  #target { clip-path: inset(0px) }" ++
            "  @keyframes clip { from { clip-path: inset(0px) } to { clip-path: inset(1000px) } }" ++
            "</style><div id=\"target\"></div><div id=\"other\"></div>",
        );
        if (ok) {
            let buf: [1024]u8 = undefined;
            const expr = std.fmt.bufPrint(
                &buf,
                "(() => {{" ++
                "  const target = document.getElementById('target');" ++
                "  const other = document.getElementById('other');" ++
                "  getComputedStyle(target).clipPath;" ++
                "  if ('{s}' === 'transition') {{" ++
                "    target.style.transition = 'clip-path 100s -50s linear';" ++
                "    target.style.clipPath = 'inset(1000px)';" ++
                "  }} else {{" ++
                "    target.style.animation = 'clip 100s -50s linear';" ++
                "  }}" ++
                "  const samples = [];" ++
                "  for (let i = 0; i < 20; i++) {{" ++
                "    other.style.width = i + 'px';" ++
                "    other.getBoundingClientRect();" ++
                "    samples.push(getComputedStyle(target).clipPath);" ++
                "  }}" ++
                "  return samples.length === 20 && samples.every((s) => s === 'inset(500px)');" ++
                "}})()",
                .{kind},
            ) catch {
                ok = false;
                break;
            };
            ok = client.evalTrue(expr);
        }
    }

    // 2. a transition interpolates instead of jumping to its target
    if (ok) ok = client.setContent(CSS_TRANSITIONS_HTML);
    if (ok) {
        ok = client.evalTrue(
            "(async () => {" ++
            "  const wait = (ms) => new Promise((r) => setTimeout(r, ms));" ++
            "  const rgb = (v) => { const m = v.match(/rgba?\\(([^)]+)\\)/); return m ? m[1].split(',').map((p) => Number(p.trim())) : []; };" ++
            "  const out = [];" ++
            "  globalThis.__ksGo();" ++
            "  out.push(globalThis.__ksBg());" ++
            "  for (let i = 0; i < 3; i++) { await wait(250); out.push(globalThis.__ksBg()); }" ++
            "  const ch = out.map(rgb);" ++
            "  if (JSON.stringify(ch[0]) !== '[255,0,0]') return false;" ++
            "  for (let i = 1; i < ch.length; i++) {" ++
            "    const [r, g, b] = ch[i]; const [pr] = ch[i - 1];" ++
            "    if (g !== 0 || !(r > 0 && r < 255 && b > 0 && b < 255) || !(r < pr)) return false;" ++
            "  }" ++
            "  return true;" ++
            "})()",
        );
    }

    // 3. transition events fire on the clock, not all at once
    if (ok) ok = client.setContent(CSS_TRANSITIONS_HTML);
    if (ok) {
        ok = client.evalTrue(
            "(async () => {" ++
            "  const wait = (ms) => new Promise((r) => setTimeout(r, ms));" ++
            "  globalThis.__ksGo();" ++
            "  await wait(400);" ++
            "  const early = globalThis.__ksLog.slice();" ++
            "  await wait(2200);" ++
            "  const late = globalThis.__ksLog.slice();" ++
            "  const bg = late.filter((e) => e.endsWith(':background-color:0') || e.startsWith('transitionend:background-color'));" ++
            "  return early.includes('transitionrun:background-color:0') &&" ++
            "    early.includes('transitionstart:background-color:0') &&" ++
            "    early.filter((e) => e.startsWith('transitionend')).length === 0 &&" ++
            "    late.includes('transitionend:background-color:2') &&" ++
            "    late.includes('transitionend:opacity:2') &&" ++
            "    JSON.stringify(bg) === '[\"transitionrun:background-color:0\",\"transitionstart:background-color:0\",\"transitionend:background-color:2\"]';" ++
            "})()",
        );
    }

    // 4. a once transition handler can start the next transition after mutating
    if (ok) {
        ok = client.setContent(
            "<!doctype html><style>#box { width: 100px; transition: width 50ms linear } #box.go { width: 200px }</style><div id=\"box\"></div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {" ++
            "  const box = document.getElementById('box');" ++
            "  const log = []; let step = 0;" ++
            "  const next = () => { log.push(++step); box.classList.toggle('go'); if (step < 4) box.addEventListener('transitionend', next, { once: true }); };" ++
            "  box.addEventListener('transitionend', next, { once: true });" ++
            "  box.classList.add('go');" ++
            "  await new Promise((r) => setTimeout(r, 1500));" ++
            "  return JSON.stringify(log) === '[1,2,3,4]';" ++
            "})()",
        );
    }

    // 5. a retargeted transition cancels the run it replaced
    if (ok) ok = client.setContent(CSS_TRANSITIONS_HTML);
    if (ok) {
        ok = client.evalTrue(
            "(async () => {" ++
            "  const wait = (ms) => new Promise((r) => setTimeout(r, ms));" ++
            "  globalThis.__ksGo(); await wait(400);" ++
            "  globalThis.__ksLog.length = 0;" ++
            "  globalThis.__ksRetarget(); await wait(400);" ++
            "  const log = globalThis.__ksLog.filter((e) => e.includes(':background-color:'));" ++
            "  const cancelled = Number((log[0] || '').split(':')[2]);" ++
            "  return /^transitioncancel:background-color:/.test(log[0] || '') &&" ++
            "    log[1] === 'transitionrun:background-color:0' &&" ++
            "    log[2] === 'transitionstart:background-color:0' &&" ++
            "    cancelled > 0 && cancelled < 2;" ++
            "})()",
        );
    }

    // 6. transition-property: all covers whatever actually changed
    if (ok) ok = client.setContent(CSS_TRANSITIONS_HTML);
    if (ok) {
        ok = client.evalTrue(
            "(async () => {" ++
            "  const wait = (ms) => new Promise((r) => setTimeout(r, ms));" ++
            "  globalThis.__ksAllGo(); await wait(600);" ++
            "  const midPx = parseFloat(globalThis.__ksAllHeight());" ++
            "  await wait(2000);" ++
            "  const endPx = parseFloat(globalThis.__ksAllHeight());" ++
            "  return midPx > 50 && midPx < 150 && endPx === 150 &&" ++
            "    globalThis.__ksAllLog.includes('transitionrun:height:0') &&" ++
            "    globalThis.__ksAllLog.includes('transitionend:height:2');" ++
            "})()",
        );
    }

    // 7. a property with no transition still applies immediately
    if (ok) ok = client.setContent(CSS_TRANSITIONS_HTML);
    if (ok) {
        ok = client.evalTrue(
            "(() => { globalThis.__ksPlainGo(); return getComputedStyle(document.getElementById('plain')).backgroundColor === 'rgb(4, 5, 6)'; })()",
        );
    }

    // 8. a transition still fires while the page mutates nonstop
    if (ok) ok = client.setContent(CSS_TRANSITIONS_HTML);
    if (ok) {
        ok = client.evalTrue(
            "(async () => {" ++
            "  const wait = (ms) => new Promise((r) => setTimeout(r, ms));" ++
            "  globalThis.__ksStormStart(); await wait(100); globalThis.__ksGo(); await wait(400);" ++
            "  const early = globalThis.__ksLog.slice();" ++
            "  await wait(2200);" ++
            "  const late = globalThis.__ksLog.slice();" ++
            "  globalThis.__ksStormStop();" ++
            "  return (globalThis.__ksStormN | 0) > 20 &&" ++
            "    early.includes('transitionrun:background-color:0') &&" ++
            "    late.includes('transitionend:background-color:2');" ++
            "})()",
        );
    }

    // 9. the first transition listener at module top level does not throw
    if (ok) {
        ok = client.setContent(
            "<!doctype html><style>#box { width: 100px; transition: width 50ms linear } #box.go { width: 200px }</style>" ++
            "<div id=\"box\"></div>" ++
            "<script type=\"module\">" ++
            "  globalThis.__ksLog = [];" ++
            "  const box = document.getElementById('box');" ++
            "  try {" ++
            "    box.addEventListener('transitionend', (e) => { globalThis.__ksLog.push('transitionend:' + e.propertyName); });" ++
            "    box.addEventListener('animationend', () => {});" ++
            "    box.classList.add('go');" ++
            "    globalThis.__ksModuleThrew = null;" ++
            "  } catch (e) { globalThis.__ksModuleThrew = e.message; }" ++
            "</script>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {" ++
            "  await new Promise((r) => setTimeout(r, 100));" ++
            "  document.getElementById('box').classList.remove('go');" ++
            "  await new Promise((r) => setTimeout(r, 600));" ++
            "  return globalThis.__ksModuleThrew === null && JSON.stringify(globalThis.__ksLog) === '[\"transitionend:width\"]';" ++
            "})()",
        );
    }

    // 10. animationcancel reaches listener and IDL handlers
    if (ok) {
        ok = client.setContent(
            "<!DOCTYPE html><style>@keyframes fade { from { opacity: 0 } to { opacity: 1 } } #box.go { animation: 10s linear fade }</style><div id=\"box\"></div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {" ++
            "  const box = document.getElementById('box');" ++
            "  const events = [];" ++
            "  box.addEventListener('animationcancel', () => events.push('listener'));" ++
            "  box.onanimationcancel = () => events.push('idl');" ++
            "  box.classList.add('go');" ++
            "  await new Promise((r) => setTimeout(r, 100));" ++
            "  box.classList.remove('go');" ++
            "  await new Promise((r) => setTimeout(r, 100));" ++
            "  return JSON.stringify(events) === '[\"listener\",\"idl\"]';" ++
            "})()",
        );
    }

    // 11. CSS events use captured constructors and the animation clock
    if (ok) {
        ok = client.setContent(
            "<!DOCTYPE html><style>@keyframes fade { from { opacity: 0 } to { opacity: 1 } } #box { opacity: 0; width: 10px; transition: width 100ms linear } #box.go { animation: 100ms linear 0s 1 normal both fade; width: 20px }</style><div id=\"box\"></div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {" ++
            "  const box = document.getElementById('box');" ++
            "  const NativeAnimationEvent = AnimationEvent;" ++
            "  const NativeTransitionEvent = TransitionEvent;" ++
            "  globalThis.__ksAnimationLog = [];" ++
            "  globalThis.__ksTransitionEventIsNative = false;" ++
            "  for (const type of ['animationstart', 'animationend']) {" ++
            "    box.addEventListener(type, (event) => {" ++
            "      globalThis.__ksAnimationLog.push({ type: event.type, name: event.animationName, elapsed: event.elapsedTime, instance: event instanceof NativeAnimationEvent, trusted: event.isTrusted });" ++
            "    });" ++
            "  }" ++
            "  box.addEventListener('transitionend', (event) => { globalThis.__ksTransitionEventIsNative = event instanceof NativeTransitionEvent; });" ++
            "  globalThis.AnimationEvent = class {};" ++
            "  globalThis.TransitionEvent = class {};" ++
            "  getComputedStyle(box).width;" ++
            "  box.classList.add('go');" ++
            "  await new Promise((r) => setTimeout(r, 250));" ++
            "  const evs = globalThis.__ksAnimationLog;" ++
            "  return JSON.stringify(evs.map((e) => e.type)) === '[\"animationstart\",\"animationend\"]' &&" ++
            "    evs.every((e) => e.name === 'fade' && e.instance && e.trusted) &&" ++
            "    Math.abs((evs[1] ? evs[1].elapsed : -1) - 0.1) < 1e-5 &&" ++
            "    globalThis.__ksTransitionEventIsNative === true;" ++
            "})()",
        );
    }

    recordCase(res, "css-transitions", ok);
}

// ============================================================================
// 6. sticky-position (test/e2e/sticky-position.e2e.test.ts)
// ============================================================================
const STICKY_HTML =
    "<style>" ++
    "  body { margin: 0; font: 16px monospace; }" ++
    "  #port { height: 200px; overflow: auto; }" ++
    "  #pinned { position: sticky; top: 20px; height: 30px; background: #cfc; }" ++
    "  #cb { height: 120px; overflow: auto; }" ++
    "  #clamped { position: sticky; top: 0; height: 30px; background: #fcc; }" ++
    "  #page { position: sticky; top: 40px; height: 30px; background: #ccf; }" ++
    "  #hport { width: 200px; overflow-x: auto; overflow-y: hidden; }" ++
    "  #hrow { display: flex; width: 720px; }" ++
    "  #hpin { position: sticky; left: 10px; width: 50px; height: 30px; background: #ffc; flex: none; }" ++
    "  #ibport { display: inline-block; width: 150px; height: 100px; overflow: auto; }" ++
    "  #ibtall { height: 400px; }" ++
    "  #nport { height: 150px; overflow: auto; }" ++
    "  #nouter { position: sticky; top: 10px; height: 170px; background: #eef; }" ++
    "  #ninner { position: sticky; top: 30px; height: 20px; background: #fec; }" ++
    "  #sport { height: 200px; overflow: auto; }" ++
    "  #siv { position: sticky; bottom: 0; height: 30px; background: #cfe; }" ++
    "</style>" ++
    "<div id=\"port\"><div style=\"height:50px\">spacer</div><div id=\"pinned\">pinned</div><div style=\"height:400px\">filler</div></div>" ++
    "<div id=\"cb\"><div id=\"clamped\">clamped</div><div style=\"height:60px\">short</div><div style=\"height:500px\">after</div></div>" ++
    "<div style=\"height:100px\"></div><div id=\"page\">page-sticky</div><div style=\"height:1500px\">page filler</div>" ++
    "<div id=\"hport\"><div id=\"hrow\"><div style=\"width:70px; flex:none\">.</div><div id=\"hpin\">h</div><div style=\"width:600px; flex:none\">.</div></div></div>" ++
    "<div id=\"ibport\"><div id=\"ibtall\">tall</div></div>" ++
    "<div id=\"nport\"><div style=\"height:60px\">spacer</div><div id=\"nouter\"><div id=\"ninner\">i</div><div style=\"height:150px\">inner filler</div></div><div style=\"height:400px\">after</div></div>" ++
    "<div id=\"sport\"><div style=\"height:300px\">s1</div><div id=\"siv\">siv</div><div style=\"height:300px\">s2</div></div>";

const STICKY_ROOT_OVERFLOW_HTML =
    "<!doctype html><html><head><meta charset=\"utf-8\" /><title>sticky root overflow</title>" ++
    "<style>html { overflow-y: scroll; } body { margin: 0; font: 16px monospace; } #head { position: sticky; top: 25px; height: 30px; background: #ccf; }</style>" ++
    "</head><body><div style=\"height:100px\">spacer</div><div id=\"head\">head</div><div style=\"height:2000px\">filler</div></body></html>";

const STICKY_BODY_OVERFLOW_HTML =
    "<!doctype html><html><head><meta charset=\"utf-8\" /><title>sticky body overflow</title>" ++
    "<style>body { overflow-y: scroll; margin: 0; font: 16px monospace; } #head { position: sticky; top: 25px; height: 30px; background: #ccf; }</style>" ++
    "</head><body><div style=\"height:100px\">spacer</div><div id=\"head\">head</div><div style=\"height:2000px\">filler</div></body></html>";

fn runStickyPosition(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) ok = client.setContent(STICKY_HTML);
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const g = (id) => document.getElementById(id);" ++
            "  const y = (id) => Math.round(g(id).getBoundingClientRect().y);" ++
            "  const port = g('port'); const cb = g('cb');" ++
            "  const rest = y('pinned');" ++
            "  port.scrollTop = 60; const pinned = y('pinned');" ++
            "  port.scrollTop = 0; const restAgain = y('pinned');" ++
            "  cb.scrollTop = 200; const clamped = y('clamped') - y('cb');" ++
            "  cb.scrollTop = 0;" ++
            "  window.scrollTo(0, 300); const pageScrolled = y('page');" ++
            "  window.scrollTo(0, 0); const pageRest = y('page');" ++
            "  port.scrollTop = 60; const hit = document.elementFromPoint(40, 30); port.scrollTop = 0;" ++
            "  return rest === 50 && pinned === 20 && restAgain === 50 && clamped === 0 &&" ++
            "    pageScrolled === 120 && pageRest === 420 && (hit ? hit.id : 'none') === 'pinned';" ++
            "})()",
        );
    }

    if (ok) ok = client.setContent(STICKY_HTML);
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const g = (id) => document.getElementById(id);" ++
            "  const relX = (id, p) => Math.round(g(id).getBoundingClientRect().x - g(p).getBoundingClientRect().x);" ++
            "  const relY = (id, p) => Math.round(g(id).getBoundingClientRect().y - g(p).getBoundingClientRect().y);" ++
            "  const hRest = relX('hpin', 'hport');" ++
            "  g('hport').scrollLeft = 100; const hPinned = relX('hpin', 'hport'); g('hport').scrollLeft = 0;" ++
            "  g('ibport').scrollTop = 50;" ++
            "  const ibScrollTop = g('ibport').scrollTop; const ibScrollHeight = g('ibport').scrollHeight;" ++
            "  const nRest = [relY('nouter', 'nport'), relY('ninner', 'nport')];" ++
            "  g('nport').scrollTop = 100; const nPinned = [relY('nouter', 'nport'), relY('ninner', 'nport')]; g('nport').scrollTop = 0;" ++
            "  window.scrollTo(0, 500); const pagePinned = Math.round(g('page').getBoundingClientRect().y); window.scrollTo(0, 0);" ++
            "  const sport = g('sport'); const siv = g('siv');" ++
            "  const rest = Math.round(siv.getBoundingClientRect().y - sport.getBoundingClientRect().y);" ++
            "  siv.scrollIntoView();" ++
            "  return hRest === 70 && hPinned === 10 && ibScrollTop === 50 && ibScrollHeight === 400 &&" ++
            "    JSON.stringify(nRest) === '[60,60]' && JSON.stringify(nPinned) === '[10,30]' &&" ++
            "    pagePinned === 40 && rest === 170 && sport.scrollTop === 300;" ++
            "})()",
        );
    }

    const overflow_pages: [2][]const u8 = [STICKY_ROOT_OVERFLOW_HTML, STICKY_BODY_OVERFLOW_HTML];
    for (pg of overflow_pages) {
        if (!ok) break;
        ok = client.setContent(pg);
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const y = () => Math.round(document.getElementById('head').getBoundingClientRect().y);" ++
                "  const rest = y(); window.scrollTo(0, 300); const pinned = y(); window.scrollTo(0, 0); const restAgain = y();" ++
                "  return rest === 100 && pinned === 25 && restAgain === 100;" ++
                "})()",
            );
        }
    }

    if (ok) {
        ok = client.setContent(
            "<style>body { margin: 0; min-height: 100vh; font: 16px monospace; } #wrap { height: 100%; display: flex; flex-direction: column; } #head { position: sticky; top: 0; height: 50px; background: #ccf; }</style>" ++
            "<div id=\"wrap\"><div id=\"head\">head</div><div style=\"height:2000px\">filler</div></div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const g = (id) => document.getElementById(id);" ++
            "  const y = () => Math.round(g('head').getBoundingClientRect().y);" ++
            "  const wrapHeight = Math.round(g('wrap').getBoundingClientRect().height);" ++
            "  const rest = y(); window.scrollTo(0, 800); const pinned = y(); window.scrollTo(0, 0);" ++
            "  return wrapHeight === 2050 && rest === 0 && pinned === 0;" ++
            "})()",
        );
    }

    recordCase(res, "sticky-position", ok);
}

// ============================================================================
// 7. svg-css-attribute-values (test/e2e/svg-css-attribute-values.e2e.test.ts)
// ============================================================================
const SVG_CSS_ATTRS_HTML =
    "<!doctype html><html><head><meta charset=\"utf-8\" /><title>svg css attrs</title>" ++
    "<style>body { margin: 0; background: #fff } #host { --ink: rgb(200, 0, 0); --nofill: none; --paint: url(#grad); width: 400px }</style>" ++
    "</head><body><div id=\"host\"><svg id=\"s\" viewBox=\"0 0 200 100\" style=\"width:400px\">" ++
    "<defs><linearGradient id=\"grad\"><stop offset=\"0\" stop-color=\"#0000ff\"/><stop offset=\"1\" stop-color=\"#0000ff\"/></linearGradient></defs>" ++
    "<text id=\"t-var\" x=\"4\" y=\"20\" font-size=\"16\" fill=\"var(--ink)\">var-fill</text>" ++
    "<text id=\"t-arial\" x=\"4\" y=\"44\" font-size=\"16\" fill=\"#000000\" font-family=\"Arial\">arial</text>" ++
    "<text id=\"t-rem\" x=\"4\" y=\"68\" font-size=\"0.5rem\" fill=\"#000000\">rem</text>" ++
    "<line x1=\"120\" y1=\"14\" x2=\"196\" y2=\"14\" stroke=\"var(--ink)\" stroke-width=\"4\"/>" ++
    "<rect id=\"r-none\" x=\"120\" y=\"30\" width=\"30\" height=\"20\" fill=\"var(--nofill)\" stroke=\"#000000\"/>" ++
    "<rect id=\"r-grad\" x=\"160\" y=\"30\" width=\"30\" height=\"20\" fill=\"var(--paint)\"/>" ++
    "</svg></div></body></html>";

fn runSvgCssAttributeValues(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(420, 240);
    if (ok) ok = client.setContent(SVG_CSS_ATTRS_HTML);
    if (ok) {
        * = usleep(50_000);
        if (png_bytes := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(png_bytes);
            if (png := decodePng(client.alloc, png_bytes)) {
                defer client.alloc.free(png.rgba);
                let checks = true;
                if (b := findBBox(png, 8, 44, isSvgRed)) {
                    if (b.w <= 40) checks = false;
                } else {
                    checks = false;
                }
                if (b := findBBox(png, 20, 36, isSvgRed)) {
                    if (b.w <= 100) checks = false;
                } else {
                    checks = false;
                }
                if (b := findBBox(png, 56, 96, isSvgBlack)) {
                    if (b.w <= 20) checks = false;
                } else {
                    checks = false;
                }
                if (b := findBBox(png, 112, 150, isSvgBlack)) {
                    if (b.h <= 6 || b.h >= 18) checks = false;
                } else {
                    checks = false;
                }
                if (findBBox(png, 60, 100, isSvgBlack) == null) {
                    checks = false;
                }
                if (b := findBBox(png, 60, 100, isSvgBlue)) {
                    if (b.w <= 40) checks = false;
                } else {
                    checks = false;
                }
                ok = checks;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    recordCase(res, "svg-css-attribute-values", ok);
}

// ============================================================================
// 8. svg-ratio-sizing (test/e2e/svg-ratio-sizing.e2e.test.ts)
// ============================================================================
const SVG_SIZING_HTML =
    "<!doctype html><html><head><meta charset=\"utf-8\" /><title>svg sizing</title>" ++
    "<style>body { margin: 0 } .box { width: 600px }</style></head><body>" ++
    "<div class=\"box\"><svg id=\"s-block\" viewBox=\"0 0 100 50\"><rect width=\"100\" height=\"50\" fill=\"green\"/></svg></div>" ++
    "<div class=\"box\">before <svg id=\"s-inline\" viewBox=\"0 0 100 50\"><rect width=\"100\" height=\"50\" fill=\"green\"/></svg> after</div>" ++
    "<div class=\"box\"><img id=\"s-img\" src=\"data:image/svg+xml;utf8,%3Csvg%20xmlns%3D%22http%3A%2F%2Fwww.w3.org%2F2000%2Fsvg%22%20viewBox%3D%220%200%20100%2050%22%3E%3Crect%20width%3D%22100%22%20height%3D%2250%22%20fill%3D%22blue%22%2F%3E%3C%2Fsvg%3E\" /></div>" ++
    "<div class=\"box\"><svg id=\"s-css\" style=\"width:120px\" viewBox=\"0 0 100 50\"><rect width=\"100\" height=\"50\" fill=\"green\"/></svg></div>" ++
    "<div class=\"box\"><svg id=\"s-attr\" width=\"80\" height=\"40\" viewBox=\"0 0 100 50\"><rect width=\"100\" height=\"50\" fill=\"green\"/></svg></div>" ++
    "<div class=\"box\"><svg id=\"s-noratio\"><rect width=\"100\" height=\"50\" fill=\"green\"/></svg></div>" ++
    "</body></html>";

fn runSvgRatioSizing(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(900, 600);
    if (ok) ok = client.setContent(SVG_SIZING_HTML);
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const box = (id) => { const r = document.getElementById(id).getBoundingClientRect(); return [Math.round(r.width), Math.round(r.height)]; };" ++
            "  const sizes = { block: box('s-block'), inline: box('s-inline'), img: box('s-img'), css: box('s-css'), attr: box('s-attr'), noratio: box('s-noratio') };" ++
            "  return JSON.stringify(sizes) === '{\"block\":[600,300],\"inline\":[600,300],\"img\":[600,300],\"css\":[120,60],\"attr\":[80,40],\"noratio\":[300,150]}';" ++
            "})()",
        );
    }
    recordCase(res, "svg-ratio-sizing", ok);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runBoaUsingIdentifier(&client, res);
    runBoaFinallyStack(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runStyleChurnMemory(&client, res);
    runContenteditableTyping(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runCssTransitions(&client, res);
    runStickyPosition(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runSvgCssAttributeValues(&client, res);
    runSvgRatioSizing(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 34 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
