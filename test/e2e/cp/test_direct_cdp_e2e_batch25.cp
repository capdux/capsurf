// test/e2e/cp/test_direct_cdp_e2e_batch25.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 25 (4-thread concurrent, 32MB stack)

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

fn sleepMs(ms: u32) {
    let rem: u32 = ms;
    while (rem > 0) {
        const chunk: u32 = if (rem > 50) 50 else rem;
        * = usleep(chunk * 1000);
        rem -= chunk;
    }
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

fn extractJsonI64(json: []const u8, key: []const u8): i64? {
    let pat_buf: [128]u8 = undefined;
    const pat = std.fmt.bufPrint(&pat_buf, "\"{s}\":", .{key}) catch return null;
    const pos = std.mem.indexOf(u8, json, pat) orelse return null;
    let i = pos + pat.len;
    while (i < json.len && (json[i] == ' ' || json[i] == '\t')) : (i += 1) {}
    if (i >= json.len) return null;
    let end = i;
    if (json[end] == '-') end += 1;
    while (end < json.len && json[end] >= '0' && json[end] <= '9') : (end += 1) {}
    if (end == i) return null;
    return std.fmt.parseInt(i64, json[i..end], 10) catch null;
}

fn evalI64(client: *DirectCdpClient, expr: []const u8): i64? {
    const res = client.eval(expr) catch return null;
    defer client.alloc.free(res);
    if (std.mem.indexOf(u8, res, "\"exceptionDetails\"") != null) return null;
    return extractJsonI64(res, "value");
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

fn waitForTrue(client: *DirectCdpClient, expr: []const u8, timeout_ms: i64): bool {
    const deadline = nowMs() + timeout_ms;
    while (nowMs() < deadline) {
        if (client.evalTrue(expr)) return true;
        sleepMs(20);
    }
    return client.evalTrue(expr);
}

// 1. cssom-rule-interfaces
fn runCssomRuleInterfaces(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<!doctype html><html><head></head><body></body></html>");
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const st = document.createElement('style');" ++
            "st.textContent = '@import url(\"a.css\") layer(base) print;\\n' +" ++
            "  'div > p { color: red; }\\n' +" ++
            "  '@media screen { .x { color: blue; } }\\n' +" ++
            "  '@font-palette-values --A { font-family: Bar; base-palette: 1; }';" ++
            "document.head.appendChild(st);" ++
            "const rr = st.sheet.cssRules;" ++
            "const err = (fn) => { try { fn(); return 'ok'; } catch (e) { return e.name || 'TypeError'; } };" ++
            "const r = {" ++
            "  names: Array.from(rr).map((x) => x.constructor.name)," ++
            "  types: Array.from(rr).map((x) => x.type)," ++
            "  importLayer: rr[0].layerName," ++
            "  selCanon: rr[1].selectorText," ++
            "  isGrouping: rr[2] instanceof CSSGroupingRule && rr[2] instanceof CSSRule," ++
            "  mediaChildParent: rr[2].cssRules[0].parentRule === rr[2]," ++
            "  paletteName: rr[3].name," ++
            "  typeConst: rr[1].type === CSSRule.STYLE_RULE," ++
            "  groupHierarchy: err(() => rr[2].insertRule('@import url(x.css);'))," ++
            "  insertArity: err(() => st.sheet.insertRule())," ++
            "  badSelector: err(() => st.sheet.insertRule('::before::selection { color: red; }'))," ++
            "  escapedSelector: err(() => st.sheet.insertRule('.foo\\\\( { color: green; }', st.sheet.cssRules.length))," ++
            "  deleteOob: err(() => new CSSStyleSheet().deleteRule(0))," ++
            "  sheetBrand: st.sheet instanceof CSSStyleSheet," ++
            "  declBrand: rr[1].style instanceof CSSStyleDeclaration" ++
            "};" ++
            "return JSON.stringify(r) === JSON.stringify({" ++
            "  names: ['CSSImportRule', 'CSSStyleRule', 'CSSMediaRule', 'CSSFontPaletteValuesRule']," ++
            "  types: [3, 1, 4, 0]," ++
            "  importLayer: 'base'," ++
            "  selCanon: 'div > p'," ++
            "  isGrouping: true," ++
            "  mediaChildParent: true," ++
            "  paletteName: '--A'," ++
            "  typeConst: true," ++
            "  groupHierarchy: 'HierarchyRequestError'," ++
            "  insertArity: 'TypeError'," ++
            "  badSelector: 'SyntaxError'," ++
            "  escapedSelector: 'ok'," ++
            "  deleteOob: 'IndexSizeError'," ++
            "  sheetBrand: true," ++
            "  declBrand: true" ++
            "});" ++
            "})()",
        );
    }

    if (ok) {
        ok = client.setContent("<!doctype html><html><head></head><body></body></html>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const st = document.createElement('style');" ++
            "const base = document.createElement('base');" ++
            "base.href = 'https://example.test/assets/';" ++
            "document.head.appendChild(base);" ++
            "st.textContent = ':root { --space: 12px; }\\n' +" ++
            "  '.box { margin: 10px; padding: var(--space); color: red; background-image: url(data:image/svg+xml;base64,abc); --Camel: 1; }\\n' +" ++
            "  '@font-face { src: url(old.woff2); font-display: swap; font-family: Test; src: url(test.woff2); font-display: bogus; }\\n' +" ++
            "  '@keyframes fade { from { opacity: .5 !important; color: blue; } }\\n' +" ++
            "  '@page { size: A4; background-image: url(data:image/svg+xml;base64,abc); @top-left { content: \"}\"; } }';" ++
            "document.head.appendChild(st);" ++
            "const box = document.createElement('div');" ++
            "box.className = 'box';" ++
            "document.body.appendChild(box);" ++
            "const rules = st.sheet.cssRules;" ++
            "const style = rules[1].style;" ++
            "const initial = {" ++
            "  margin: style.margin," ++
            "  padding: style.padding," ++
            "  length: style.length," ++
            "  names: Array.from(style)," ++
            "  cssText: style.cssText," ++
            "  backgroundImage: style.backgroundImage," ++
            "  fontSrc: rules[2].style.src," ++
            "  fontDisplay: rules[2].style.fontDisplay," ++
            "  fontNames: Array.from(rules[2].style)," ++
            "  fontCssText: rules[2].style.cssText," ++
            "  keyframeOpacity: rules[3].cssRules[0].style.opacity," ++
            "  keyframePriority: rules[3].cssRules[0].style.getPropertyPriority('opacity')," ++
            "  pageSize: rules[4].style.size" ++
            "};" ++
            "style.setProperty('color', 'bogus');" ++
            "style.setProperty('color', 'green', ' important ');" ++
            "const colorAfterInvalidPriority = style.color;" ++
            "style.setProperty('background-color', 'blue', 'important');" ++
            "style.setProperty('background-image', 'url(b.png)');" ++
            "rules[2].style.setProperty('font-weight', '400');" ++
            "const removed = style.removeProperty('margin');" ++
            "rules[3].cssRules[0].style.setProperty('opacity', '.2', 'important');" ++
            "st.sheet.insertRule('.inserted { padding: var(--space); }', st.sheet.cssRules.length);" ++
            "const inserted = st.sheet.cssRules[5].style;" ++
            "st.sheet.insertRule('.mixed { margin-top: 1px !important; margin-right: 2px; margin-bottom: 3px; margin-left: 4px; }', st.sheet.cssRules.length);" ++
            "const mixed = st.sheet.cssRules[6].style;" ++
            "const mixedBefore = mixed.getPropertyValue('margin');" ++
            "mixed.removeProperty('margin');" ++
            "if (initial.margin !== '10px') return false;" ++
            "if (initial.padding !== 'var(--space)') return false;" ++
            "if (initial.length !== 5) return false;" ++
            "if (JSON.stringify(initial.names) !== JSON.stringify(['margin','padding','color','background-image','--Camel'])) return false;" ++
            "if (initial.backgroundImage !== 'url(\"data:image/svg+xml;base64,abc\")') return false;" ++
            "if (initial.fontSrc !== 'url(\"test.woff2\")') return false;" ++
            "if (initial.fontDisplay !== 'swap') return false;" ++
            "if (JSON.stringify(initial.fontNames) !== JSON.stringify(['font-display','font-family','src'])) return false;" ++
            "if (initial.keyframeOpacity !== '') return false;" ++
            "if (initial.keyframePriority !== '') return false;" ++
            "if (initial.pageSize !== 'a4') return false;" ++
            "if (!initial.cssText.includes('margin: 10px')) return false;" ++
            "if (!initial.cssText.includes('padding: var(--space)')) return false;" ++
            "if (style.color !== 'red') return false;" ++
            "if (style.backgroundColor !== 'blue') return false;" ++
            "if (style.getPropertyPriority('background-color') !== 'important') return false;" ++
            "if (!style.backgroundImage.includes('b.png')) return false;" ++
            "if (colorAfterInvalidPriority !== 'red') return false;" ++
            "if (removed !== '10px') return false;" ++
            "if (style.margin !== '') return false;" ++
            "if (inserted.padding !== 'var(--space)') return false;" ++
            "if (!inserted.cssText.includes('padding: var(--space)')) return false;" ++
            "if (!st.textContent.includes('src: url(\"test.woff2\")')) return false;" ++
            "if (getComputedStyle(box).paddingTop !== '12px') return false;" ++
            "if (st.sheet.cssRules[2].style.src !== 'url(\"test.woff2\")') return false;" ++
            "if (!(initial.fontCssText.indexOf('font-display') < initial.fontCssText.indexOf('font-family'))) return false;" ++
            "if (!(initial.fontCssText.indexOf('font-family') < initial.fontCssText.indexOf('src'))) return false;" ++
            "if (!initial.fontCssText.endsWith(';')) return false;" ++
            "if (st.sheet.cssRules[4].style.size !== 'a4') return false;" ++
            "if (st.sheet.cssRules[2].style.fontWeight !== '400') return false;" ++
            "if (!st.sheet.cssRules[4].cssText.includes('@top-left { content: \"}\"; }')) return false;" ++
            "if (st.sheet.cssRules[3].cssRules[0].style.opacity !== '') return false;" ++
            "if (mixedBefore !== '') return false;" ++
            "if (mixed.margin !== '') return false;" ++
            "if (mixed.length !== 0) return false;" ++
            "return true;" ++
            "})()",
        );
    }

    recordCase(res, "cssom-rule-interfaces", ok);
}

// 2. custom-element-attributes
fn runCustomElementAttributes(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<turbo-frame state=\"initial\"></turbo-frame>" ++
        "<script type=\"module\">" ++
        "  globalThis.__attributeChanges = [];" ++
        "  class TurboFrame extends HTMLElement {" ++
        "    static get observedAttributes() { return ['src', 'state']; }" ++
        "    constructor() {" ++
        "      super();" ++
        "      globalThis.__attributeChanges.push(['constructor']);" ++
        "      this.setAttribute('src', '/constructor');" ++
        "    }" ++
        "    attributeChangedCallback(name, oldValue, newValue, namespace) {" ++
        "      globalThis.__attributeChanges.push([name, oldValue, newValue, namespace]);" ++
        "    }" ++
        "    connectedCallback() {" ++
        "      globalThis.__attributeChanges.push(['connected']);" ++
        "    }" ++
        "  }" ++
        "  customElements.define('turbo-frame', TurboFrame);" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const frame = document.querySelector('turbo-frame');" ++
            "frame.setAttribute('src', '/first');" ++
            "frame.setAttribute('src', '/second');" ++
            "frame.setAttribute('unobserved', 'ignored');" ++
            "frame.removeAttribute('src');" ++
            "const expected = [" ++
            "  ['constructor']," ++
            "  ['state', null, 'initial', null]," ++
            "  ['src', null, '/constructor', null]," ++
            "  ['connected']," ++
            "  ['src', '/constructor', '/first', null]," ++
            "  ['src', '/first', '/second', null]," ++
            "  ['src', '/second', null, null]" ++
            "];" ++
            "return JSON.stringify(globalThis.__attributeChanges) === JSON.stringify(expected);" ++
            "})()",
        );
    }
    recordCase(res, "custom-element-attributes", ok);
}

// 3. custom-element-import-node
fn runCustomElementImportNode(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<script>" ++
        "  customElements.define('x-adorner', class extends HTMLElement { show() { return 'shown'; } });" ++
        "  const t = document.createElement('template');" ++
        "  t.innerHTML = '<div><x-adorner></x-adorner></div>';" ++
        "  window.__ce = JSON.stringify({" ++
        "    importNode: typeof document.importNode(t.content, true).querySelector('x-adorner').show," ++
        "    createElementNS: typeof document.createElementNS('http://www.w3.org/1999/xhtml', 'x-adorner').show," ++
        "    inertClone: typeof t.content.cloneNode(true).querySelector('x-adorner').show," ++
        "    svgNamespace: typeof document.createElementNS('http://www.w3.org/2000/svg', 'x-adorner').show" ++
        "  });" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "if (!window.__ce) return false;" ++
            "const r = JSON.parse(window.__ce);" ++
            "return r.importNode === 'function' && " ++
            "  r.createElementNS === 'function' && " ++
            "  r.inertClone === 'undefined' && " ++
            "  r.svgNamespace === 'undefined';" ++
            "})()",
        );
    }
    recordCase(res, "custom-element-import-node", ok);
}

// 4. eval-during-navigate
fn runEvalDuringNavigate(client: *DirectCdpClient, res: *SuiteResult) {
    const from_url = "data:text/html,<p>from</p>";
    const to_url = "data:text/html,<p>to</p>";

    let ok = client.navigate(from_url);
    if (ok) {
        ok = client.evalTrue(
            "(function(){ const r = { doc: typeof document, url: location.href }; return r.doc === 'object' && r.url === 'data:text/html,<p>from</p>'; })()",
        );
    }
    if (ok) {
        ok = client.navigate(to_url);
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){ const r = { doc: typeof document, url: location.href }; return r.doc === 'object' && r.url === 'data:text/html,<p>to</p>'; })()",
        );
    }
    if (ok) {
        ok = client.setContent("<h1 id=swapped>swapped</h1>");
    }
    if (ok) {
        ok = client.evalTrue("typeof document === 'object' && document.querySelector('#swapped') !== null");
    }

    // Subcase: fresh DirectCdpClient sessions immediately have document & document.body
    if (ok) {
        let fresh = DirectCdpClient.init(std.heap.page_allocator) catch {
            recordCase(res, "eval-during-navigate", false);
            return;
        };
        defer fresh.deinit();
        let i: usize = 0;
        while (i < 5) : (i += 1) {
            if (!fresh.evalTrue("typeof document === 'object' && typeof document.body === 'object'")) {
                ok = false;
                break;
            }
        }
    }

    // Subcase: closing/deiniting sessions after navigate does not break subsequent sessions
    if (ok) {
        let idx: usize = 0;
        while (idx < 2) : (idx += 1) {
            let temp_c = DirectCdpClient.init(std.heap.page_allocator) catch {
                ok = false;
                break;
            };
            * = temp_c.navigate("data:text/html,<p>slow</p>");
            temp_c.deinit();
        }
        if (ok) {
            let verify_c = DirectCdpClient.init(std.heap.page_allocator) catch {
                recordCase(res, "eval-during-navigate", false);
                return;
            };
            defer verify_c.deinit();
            ok = verify_c.evalTrue("typeof document === 'object' && typeof location.href === 'string'");
        }
    }

    recordCase(res, "eval-during-navigate", ok);
}

// 5. iframe-dom-reclaim (Case 2: detached iframe keeps its frame entry)
fn runIframeDomReclaim(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<!doctype html><html><head><meta charset=\"utf-8\"><title>iframe-reinsert</title></head>" ++
        "<body style=\"margin:0\">" ++
        "<iframe id=\"f\" src=\"data:text/html,%3Cp%3Echild%3C/p%3E\" width=\"300\" height=\"200\" style=\"border:0\"></iframe>" ++
        "</body></html>",
    );

    if (ok) {
        const ft_before = client.send("Page.getFrameTree", "{}") catch "";
        if (ft_before.len == 0) {
            ok = false;
        } else {
            defer client.alloc.free(ft_before);
            ok = std.mem.indexOf(u8, ft_before, "\"childFrames\"") != null;
            if (ok) {
                // Verify at least 1 child frame is present in childFrames array
                const cf_pos = std.mem.indexOf(u8, ft_before, "\"childFrames\"") orelse 0;
                const bracket = std.mem.indexOfPos(u8, ft_before, cf_pos, "[") orelse 0;
                const brace = std.mem.indexOfPos(u8, ft_before, bracket, "{");
                ok = brace != null;
            }
        }
    }

    if (ok) {
        // Dispatch Runtime.evaluate directly to capture emitted Page.frameDetached events
        let out_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
        let evt_cnt: usize = 0;
        const req = CdpRequest{
            id: client.next_id,
            method: "Runtime.evaluate",
            params_raw: "{\"expression\":\"document.getElementById('f').remove(); true\",\"returnByValue\":true}",
        };
        client.next_id += 1;
        const resp = CdpDispatcher.dispatch(client.session, req, client.out_buf, &out_evts, &evt_cnt);
        if (!resp.isOk()) {
            ok = false;
        } else {
            let saw_detached = false;
            let ei: usize = 0;
            while (ei < evt_cnt) : (ei += 1) {
                if (std.mem.eql(u8, out_evts[ei].method, "Page.frameDetached")) {
                    saw_detached = true;
                    break;
                }
            }
            if (!saw_detached) {
                // Poll parked promise / timer tick briefly in case frameDetached is emitted asynchronously
                sleepMs(20);
                * = client.evalTrue("true");
            }
            // Verify the detached child remains in Page.getFrameTree
            const ft_after = client.send("Page.getFrameTree", "{}") catch "";
            if (ft_after.len == 0) {
                ok = false;
            } else {
                defer client.alloc.free(ft_after);
                if (cf_pos := std.mem.indexOf(u8, ft_after, "\"childFrames\"")) {
                    if (bracket := std.mem.indexOfPos(u8, ft_after, cf_pos, "[")) {
                        ok = std.mem.indexOfPos(u8, ft_after, bracket, "{") != null;
                    } else {
                        ok = false;
                    }
                } else {
                    ok = false;
                }
            }
        }
    }

    recordCase(res, "iframe-dom-reclaim", ok);
}

// 6. layer-budget
fn runLayerBudget(client: *DirectCdpClient, res: *SuiteResult) {
    const alloc = std.heap.page_allocator;
    let ok = client.setViewport(600, 300);

    let html: std.ArrayList(u8) = .empty;
    defer html.deinit(alloc);

    if (ok) {
        html.appendSlice(
            alloc,
            "<!doctype html><html><head><meta charset=\"utf-8\" /><title>layer budget</title>" ++
            "<style>" ++
            "  body { margin: 0; background: #fff }" ++
            "  .sr { position: absolute; top: 10px; left: 10px; width: 1px; height: 1px;" ++
            "        overflow: hidden; clip: rect(0, 0, 0, 0); clip-path: inset(50%);" ++
            "        font: 16px monospace; color: #f0f; white-space: pre }" ++
            "</style></head><body>\n",
        ) catch {
            ok = false;
        };
    }

    if (ok) {
        let i: u32 = 0;
        let line_buf: [64]u8 = undefined;
        while (i < 1400) : (i += 1) {
            const line = std.fmt.bufPrint(&line_buf, "<span class=\"sr\">HIDDEN LABEL {d}</span>\n", .{i}) catch {
                ok = false;
                break;
            };
            html.appendSlice(alloc, line) catch {
                ok = false;
                break;
            };
        }
    }

    if (ok) {
        html.appendSlice(alloc, "</body></html>") catch {
            ok = false;
        };
    }

    if (ok) {
        ok = client.setContent(html.items);
    }

    if (ok) {
        ok = client.evalTrue("document.querySelectorAll('.sr').length > 1024");
    }

    if (ok) {
        if (png_bytes := captureScreenshotPng(client, alloc)) {
            defer alloc.free(png_bytes);
            if (decoded := decodePng(alloc, png_bytes)) {
                defer alloc.free(decoded.rgba);
                let magenta: usize = 0;
                let idx: usize = 0;
                while (idx + 3 < decoded.rgba.len) : (idx += 4) {
                    const r = decoded.rgba[idx];
                    const g = decoded.rgba[idx + 1];
                    const b = decoded.rgba[idx + 2];
                    if (r > 150 && g < 80 && b > 150) {
                        magenta += 1;
                    }
                }
                ok = magenta == 0;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    recordCase(res, "layer-budget", ok);
}

struct ResolveCounts {
    mutation: i64,
    animation: i64,
}

fn getResolveCounts(client: *DirectCdpClient): ResolveCounts? {
    const res = client.send("Kitesurf.getMemoryStats", "{}") catch return null;
    defer client.alloc.free(res);
    if (std.mem.indexOf(u8, res, "\"layout\"") == null) return null;
    const mut_res = extractJsonI64(res, "mutationResolves") orelse return null;
    const anim_res = extractJsonI64(res, "animationResolves") orelse return null;
    return ResolveCounts{ mutation: mut_res, animation: anim_res };
}

fn sleepDrivingLoop(client: *DirectCdpClient, ms: u32): bool {
    let expr_buf: [96]u8 = undefined;
    const expr = std.fmt.bufPrint(&expr_buf, "new Promise(r => setTimeout(() => r(true), {d}))", .{ms}) catch return false;
    return client.evalTrue(expr);
}

fn resolvesOver(client: *DirectCdpClient, ms: u32): i64? {
    const before = getResolveCounts(client) orelse return null;
    if (!sleepDrivingLoop(client, ms)) return null;
    const after = getResolveCounts(client) orelse return null;
    return (after.mutation - before.mutation) + (after.animation - before.animation);
}

// 7. layout-resolve-pollers
fn runLayoutResolvePollers(client: *DirectCdpClient, res: *SuiteResult) {
    const spin =
        "@keyframes spin { from { transform: rotate(0deg) } to { transform: rotate(360deg) } } " ++
        "#spin { width: 20px; height: 20px; animation: spin 400ms linear infinite }";

    // Case 1: a page that mutates nonstop does not pull the animation drain to frame rate
    let ok = client.setContent(
        "<style>" ++ spin ++ "</style><div id=\"spin\"></div><div id=\"out\"></div><script>" ++
        "globalThis.__iterations = 0;" ++
        "document.addEventListener('animationiteration', () => { globalThis.__iterations++; });" ++
        "let n = 0;" ++
        "setInterval(() => { document.getElementById('out').setAttribute('data-n', String(n++)); }, 8);" ++
        "</script>",
    );
    if (ok) {
        ok = sleepDrivingLoop(client, 300);
    }
    if (ok) {
        if (iter_before := evalI64(client, "globalThis.__iterations")) {
            if (resolves := resolvesOver(client, 1500)) {
                if (iter_after := evalI64(client, "globalThis.__iterations")) {
                    ok = resolves < 45 && (iter_after - iter_before) >= 2;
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

    // Case 2: the ResizeObserver poll reads a clean layout without resolving
    if (ok) {
        ok = client.setContent(
            "<style>" ++ spin ++ " #box { width: 100px; height: 50px }</style>" ++
            "<div id=\"spin\"></div><div id=\"box\"></div><script>" ++
            "globalThis.__entries = 0;" ++
            "new ResizeObserver(() => { globalThis.__entries++; }).observe(document.getElementById('box'));" ++
            "</script>",
        );
        if (ok) {
            ok = sleepDrivingLoop(client, 300);
        }
        if (ok) {
            if (resolves := resolvesOver(client, 2000)) {
                if (entries := evalI64(client, "globalThis.__entries")) {
                    ok = resolves <= 4 && entries == 1;
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
    }

    // Case 3: a ResizeObserver still sees a size that only an animation changes
    if (ok) {
        ok = client.setContent(
            "<style>" ++
            "@keyframes grow { from { width: 100px } to { width: 300px } } " ++
            "#box { height: 20px; animation: grow 2s linear infinite alternate }" ++
            "</style><div id=\"box\"></div><script>" ++
            "globalThis.__widths = [];" ++
            "new ResizeObserver((entries) => {" ++
            "  for (const e of entries) globalThis.__widths.push(Math.round(e.contentRect.width));" ++
            "}).observe(document.getElementById('box'));" ++
            "</script>",
        );
        if (ok) {
            const deadline = nowMs() + 10000;
            let done = false;
            while (nowMs() < deadline) {
                if (client.evalTrue("new Set(globalThis.__widths).size >= 3")) {
                    done = true;
                    break;
                }
                * = sleepDrivingLoop(client, 50);
            }
            if (done) {
                ok = client.evalTrue(
                    "globalThis.__widths.length > 0 && globalThis.__widths.every((w) => w >= 100 && w <= 300)",
                );
            } else {
                ok = false;
            }
        }
    }

    recordCase(res, "layout-resolve-pollers", ok);
}

// 8. link-media-scope
fn runLinkMediaScope(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.navigate(
        "data:text/html,<!doctype html><html><head>" ++
        "<link rel=\"stylesheet\" href=\"data:text/css,%23masthead%20%7B%20background-color%3A%20rgb(140%2C%2045%2C%2025)%3B%20%7D\" media=\"screen\">" ++
        "<link rel=\"stylesheet\" href=\"data:text/css,%23masthead%20%7B%20display%3A%20none%3B%20%7D\" media=\"print\">" ++
        "</head><body><div id=\"masthead\">masthead</div></body></html>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const el = document.getElementById('masthead');" ++
            "if (!el) return false;" ++
            "const cs = getComputedStyle(el);" ++
            "return cs.display === 'block' && cs.backgroundColor === 'rgb(140, 45, 25)';" ++
            "})()",
        );
    }
    recordCase(res, "link-media-scope", ok);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runCssomRuleInterfaces(&client, res);
    runCustomElementAttributes(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runCustomElementImportNode(&client, res);
    runEvalDuringNavigate(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runIframeDomReclaim(&client, res);
    runLayerBudget(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runLayoutResolvePollers(&client, res);
    runLinkMediaScope(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 25 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
