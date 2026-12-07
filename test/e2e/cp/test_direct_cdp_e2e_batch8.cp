// test/e2e/cp/test_direct_cdp_e2e_batch8.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 8 (4-thread concurrent, 32MB stack)

import { DirectCdpClient } from "./direct_cdp.cp";
import { inflate } from "cap:pack";

@c {
    struct Timespec {
        tv_sec: i64,
        tv_nsec: i64,
    }
    fn clock_gettime(clk_id: i32, tp: *Timespec): i32;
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

// 1. anchor-invalid-url-protocol
fn runAnchorInvalidUrlProtocol(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<p>Invalid URL components</p>");
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const href = 'http://example.com:80:';" ++
            "const anchor = document.createElement('a');" ++
            "const area = document.createElement('area');" ++
            "anchor.setAttribute('href', href);" ++
            "area.setAttribute('href', href);" ++
            "return anchor.protocol === ':' && area.protocol === ':';" ++
            "})()",
        );
    }
    recordCase(res, "anchor-invalid-url-protocol", ok);
}

// 2. ancestor-dir-lang-restyle
fn runAncestorDirLangRestyle(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<style>" ++
        "  #rtl:dir(rtl) + span, #ltr:dir(ltr) + span," ++
        "  #self:dir(rtl) + span, #fr:lang(fr) + span { background: lime; }" ++
        "</style>" ++
        "<div id=\"a\"><div><div id=\"rtl\"></div><span id=\"rtl-s\">x</span></div></div>" ++
        "<div id=\"b\" dir=\"rtl\"><div><div id=\"ltr\"></div><span id=\"auto-s\">x</span></div></div>" ++
        "<div><div id=\"self\"></div><span id=\"self-s\">x</span></div>" ++
        "<div id=\"c\" lang=\"en\"><div><div id=\"fr\"></div><span id=\"fr-s\">x</span></div></div>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const LIME = 'rgb(0, 255, 0)';" ++
            "const readBackgrounds = () => {" ++
            "  const bg = (id) => {" ++
            "    const el = document.getElementById(id);" ++
            "    if (!el) throw new Error('#' + id + ' missing from the fixture page');" ++
            "    return getComputedStyle(el).backgroundColor;" ++
            "  };" ++
            "  return { rtl: bg('rtl-s'), auto: bg('auto-s'), self: bg('self-s'), fr: bg('fr-s') };" ++
            "};" ++
            "const before = readBackgrounds();" ++
            "if (Object.values(before).includes(LIME)) return false;" ++
            "document.getElementById('a')?.setAttribute('dir', 'rtl');" ++
            "document.getElementById('b')?.setAttribute('dir', 'auto');" ++
            "document.getElementById('self')?.setAttribute('dir', 'rtl');" ++
            "document.getElementById('c')?.setAttribute('lang', 'fr');" ++
            "const after = readBackgrounds();" ++
            "return after.rtl === LIME && after.auto === LIME && after.self === LIME && after.fr === LIME;" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.setContent(
            "<!doctype html><style>" ++
            "  html, body { margin: 0 }" ++
            "  #outer { direction: ltr }" ++
            "  #subject:dir(rtl) + span { background-color: lime }" ++
            "  #target { font: 16px/24px sans-serif }" ++
            "</style>" ++
            "<div id=\"outer\" style=\"-webkit-locale: 'en'\">" ++
            "  <div><div id=\"subject\"></div><span id=\"target\">&nbsp;latin</span></div>" ++
            "</div>" ++
            "<script>" ++
            "  const outer = document.getElementById('outer');" ++
            "  outer.offsetTop;" ++
            "  outer.setAttribute('dir', 'rtl');" ++
            "</script>",
        );
        if (ok) {
            if (shot := captureScreenshotPng(client, client.alloc)) {
                defer client.alloc.free(shot);
                if (png := decodePng(client.alloc, shot)) {
                    defer client.alloc.free(png.rgba);
                    const pixel = (10 * @as(usize, png.width) + 1) * 4;
                    if (pixel + 4 <= png.rgba.len) {
                        ok = png.rgba[pixel] == 0 &&
                            png.rgba[pixel + 1] == 255 &&
                            png.rgba[pixel + 2] == 0 &&
                            png.rgba[pixel + 3] == 255;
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
    recordCase(res, "ancestor-dir-lang-restyle", ok);
}

// 3. attributes-live-namednodemap
fn runAttributesLiveNamednodemap(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<div id=\"t\" class=\"c\" data-x=\"1\">x</div>" ++
        "<script>" ++
        "  const el = document.getElementById('t');" ++
        "  const out = {};" ++
        "  const attrs = el.attributes;" ++
        "  out.initial = Array.prototype.map.call(attrs, (a) => a.name);" ++
        "  out.initialLength = attrs.length;" ++
        "  el.removeAttribute('id');" ++
        "  out.afterRemoveLength = attrs.length;" ++
        "  out.afterRemoveFirst = attrs[0] && attrs[0].name;" ++
        "  out.afterRemoveGetNamed = attrs.getNamedItem('id');" ++
        "  out.afterRemoveItem = Array.prototype.map.call(attrs, (a) => a.name);" ++
        "  el.setAttribute('data-y', 'z');" ++
        "  out.afterAddLength = attrs.length;" ++
        "  out.afterAddGetNamed = attrs.getNamedItem('data-y') && attrs.getNamedItem('data-y').value;" ++
        "  out.afterAddKeys = Object.keys(attrs).length;" ++
        "  let iterations = 0;" ++
        "  out.drainError = null;" ++
        "  try {" ++
        "    while (attrs.length) {" ++
        "      if (++iterations > 20) break;" ++
        "      el.removeAttributeNode(attrs[0]);" ++
        "    }" ++
        "  } catch (e) {" ++
        "    out.drainError = String(e && e.name);" ++
        "  }" ++
        "  out.drainIterations = iterations;" ++
        "  out.remaining = attrs.length;" ++
        "  out.elementAttrNames = Array.prototype.map.call(el.attributes, (a) => a.name);" ++
        "  window.__out = out;" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const r = window.__out;" ++
            "if (!r) return false;" ++
            "return JSON.stringify(r.initial) === '[\"id\",\"class\",\"data-x\"]' && " ++
            "  r.initialLength === 3 && " ++
            "  r.afterRemoveLength === 2 && " ++
            "  r.afterRemoveFirst === 'class' && " ++
            "  r.afterRemoveGetNamed === null && " ++
            "  JSON.stringify(r.afterRemoveItem) === '[\"class\",\"data-x\"]' && " ++
            "  r.afterAddLength === 3 && " ++
            "  r.afterAddGetNamed === 'z' && " ++
            "  r.afterAddKeys === 3 && " ++
            "  r.drainError === null && " ++
            "  r.drainIterations === 3 && " ++
            "  r.remaining === 0 && " ++
            "  JSON.stringify(r.elementAttrNames) === '[]';" ++
            "})()",
        );
    }
    recordCase(res, "attributes-live-namednodemap", ok);
}

// 4. check-visibility
fn runCheckVisibility(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<div id=\"shown\">a</div>" ++
        "<div style=\"display: none\"><span id=\"underNone\">b</span></div>" ++
        "<div id=\"contents\" style=\"display: contents\">c</div>" ++
        "<div style=\"opacity: 0\"><span id=\"clear\">d</span></div>" ++
        "<div id=\"hidden\" style=\"visibility: hidden\">e</div>" ++
        "<script>" ++
        "  const $ = (id) => document.getElementById(id);" ++
        "  window.__vis = JSON.stringify([" ++
        "    $('shown').checkVisibility()," ++
        "    $('underNone').checkVisibility()," ++
        "    $('contents').checkVisibility()," ++
        "    $('clear').checkVisibility()," ++
        "    $('clear').checkVisibility({ checkOpacity: true })," ++
        "    $('hidden').checkVisibility()," ++
        "    $('hidden').checkVisibility({ checkVisibilityCSS: true })," ++
        "    document.createElement('div').checkVisibility()" ++
        "  ]);" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){ return window.__vis === '[true,false,false,true,false,true,false,false]'; })()",
        );
    }
    recordCase(res, "check-visibility", ok);
}

// 5. classic-regex-globals
fn runClassicRegexGlobals(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<!doctype html><title>t</title>" ++
        "<script>" ++
        "  var xss = /[<>'\"]/, half = 4 / 2;" ++
        "  var experiments = {}, WIDTH, B = window.lib = { ready: true };" ++
        "  function later() { return /}/.test('}'); }" ++
        "</script>" ++
        "<script>" ++
        "  document.title = JSON.stringify([window.B === B, !!(window.B && window.B.ready), typeof window.later, 'WIDTH' in window, half]);" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){ return document.title === '[true,true,\"function\",true,2]'; })()",
        );
    }
    if (ok) {
        ok = client.setContent(
            "<!doctype html><title>t</title>" ++
            "<script>!function(){var of=g(4),x=of/2;function s(e){var t=e+1;return t/2}var k=5;function g(n){return n}}();</script>" ++
            "<script>var of=4;var a=of/2;function f(){return 1}var b=a/3;var c=1;</script>" ++
            "<script>" ++
            "  var s = document.createElement('script');" ++
            "  s.textContent = 'var o2 = { in: 4 }; var a2 = o2.in/2; function f2() { return 1 } var b2 = a2/3; window.ran2 = 1;';" ++
            "  document.head.appendChild(s);" ++
            "  (function done() {" ++
            "    if (!window.ran2) return setTimeout(done, 10);" ++
            "    document.title = JSON.stringify([typeof window.k, typeof window.f, typeof window.b, typeof window.f2, typeof window.b2]);" ++
            "  })();" ++
            "</script>",
        );
        if (ok) {
            ok = client.evalTrue(
                "(async function(){" ++
                "const deadline = Date.now() + 5000;" ++
                "while (!document.title.startsWith('[') && Date.now() < deadline) {" ++
                "  await new Promise((r) => setTimeout(r, 10));" ++
                "}" ++
                "return document.title === '[\"undefined\",\"function\",\"number\",\"function\",\"number\"]';" ++
                "})()",
            );
        }
    }
    if (ok) {
        ok = client.setContent(
            "<!doctype html><title>t</title>" ++
            "<script>var ratio = '50' / 2, R2 = 1; function afterDivision() { return ratio; }</script>" ++
            "<script>var q = '8' / 2; function scoped(n) { var h = n / 2; var local = h; return local; }</script>" ++
            "<script>" ++
            "  document.title = JSON.stringify([typeof window.afterDivision, window.R2, scoped(4), 'local' in window]);" ++
            "</script>",
        );
        if (ok) {
            ok = client.evalTrue(
                "(function(){ return document.title === '[\"function\",1,2,false]'; })()",
            );
        }
    }
    recordCase(res, "classic-regex-globals", ok);
}

// 6. dialog-methods
fn runDialogMethods(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<script>" ++
        "  (function () {" ++
        "    var out = { methods: [], cases: { closeEvents: 0 } };" ++
        "    function mk() {" ++
        "      var d = document.createElement('dialog');" ++
        "      document.body.appendChild(d);" ++
        "      return d;" ++
        "    }" ++
        "    var d1 = mk();" ++
        "    d1.show();" ++
        "    try { d1.show(); out.cases.showTwice = 'ok'; } catch (e) { out.cases.showTwice = e.name; }" ++
        "    var d2 = mk();" ++
        "    d2.showModal();" ++
        "    try { d2.showModal(); out.cases.showModalTwice = 'ok'; } catch (e) { out.cases.showModalTwice = e.name; }" ++
        "    var d3 = mk();" ++
        "    d3.showModal();" ++
        "    try { d3.show(); out.cases.showOnModal = 'ok'; } catch (e) { out.cases.showOnModal = e.name; }" ++
        "    var d4 = mk();" ++
        "    d4.show();" ++
        "    try { d4.showModal(); out.cases.showModalOnNonModal = 'ok'; } catch (e) { out.cases.showModalOnNonModal = e.name; }" ++
        "    var d5 = mk();" ++
        "    out.methods = [typeof d5.show, typeof d5.showModal, typeof d5.close, typeof d5.requestClose];" ++
        "    d5.show();" ++
        "    d5.addEventListener('close', function () {" ++
        "      out.cases.closeEvents += 1;" ++
        "      out.cases.afterClose = d5.open;" ++
        "      out.cases.returnValue = d5.returnValue;" ++
        "      globalThis.__dialogReport = JSON.stringify(out);" ++
        "    });" ++
        "    d5.close('done');" ++
        "    out.cases.closeSync = out.cases.closeEvents;" ++
        "  })();" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(async function(){" ++
            "const deadline = Date.now() + 5000;" ++
            "while (globalThis.__dialogReport === undefined && Date.now() < deadline) {" ++
            "  await new Promise((r) => setTimeout(r, 10));" ++
            "}" ++
            "if (globalThis.__dialogReport === undefined) return false;" ++
            "const r = JSON.parse(globalThis.__dialogReport);" ++
            "return JSON.stringify(r.methods) === '[\"function\",\"function\",\"function\",\"function\"]' && " ++
            "  r.cases && " ++
            "  r.cases.showTwice === 'ok' && " ++
            "  r.cases.showModalTwice === 'ok' && " ++
            "  r.cases.showOnModal === 'InvalidStateError' && " ++
            "  r.cases.showModalOnNonModal === 'InvalidStateError' && " ++
            "  r.cases.closeEvents === 1 && " ++
            "  r.cases.afterClose === false && " ++
            "  r.cases.returnValue === 'done' && " ++
            "  r.cases.closeSync === 0;" ++
            "})()",
        );
    }
    recordCase(res, "dialog-methods", ok);
}

// 7. document-collections
fn runDocumentCollections(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<script>" ++
        "  (function () {" ++
        "    var doc = document.implementation.createHTMLDocument('t');" ++
        "    doc.body.innerHTML = '<img id=\"i\"><a href=\"/x\">x</a><a name=\"n\">n</a><form></form><embed>';" ++
        "    var images = doc.images;" ++
        "    var names = ['images', 'links', 'forms', 'scripts', 'embeds', 'plugins', 'anchors', 'applets'];" ++
        "    var kinds = names.map(function (n) { return doc[n] instanceof HTMLCollection; });" ++
        "    doc.body.appendChild(doc.createElement('img'));" ++
        "    globalThis.__collectionsReport = JSON.stringify({" ++
        "      kinds: kinds," ++
        "      lengths: names.map(function (n) { return doc[n].length; })," ++
        "      live: images.length," ++
        "      named: images.namedItem('i') === doc.getElementById('i')" ++
        "    });" ++
        "  })();" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "if (!globalThis.__collectionsReport) return false;" ++
            "const r = JSON.parse(globalThis.__collectionsReport);" ++
            "return JSON.stringify(r.kinds) === '[true,true,true,true,true,true,true,true]' && " ++
            "  JSON.stringify(r.lengths) === '[2,1,1,0,1,1,1,0]' && " ++
            "  r.live === 2 && " ++
            "  r.named === true;" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.setContent("<title>names</title>");
        if (ok) {
            ok = client.evalTrue(
                "(function(){" ++
                "const names = [" ++
                "  'a' + String.fromCharCode(92) + 'b'," ++
                "  'q\"x'," ++
                "  String.fromCharCode(92) + '\"],*,[x=\"'," ++
                "  '😀'," ++
                "  'a\\nb'," ++
                "  'a\\rb'," ++
                "  'a' + String.fromCharCode(12) + 'b'," ++
                "  'ab'" ++
                "];" ++
                "const lookups = (doc) => {" ++
                "  for (const name of names.filter((n) => !n.includes('*'))) {" ++
                "    const input = doc.createElement('input');" ++
                "    input.setAttribute('name', name);" ++
                "    doc.body.appendChild(input);" ++
                "  }" ++
                "  return names.map((name) => Array.from(doc.getElementsByName(name), (el) => el.getAttribute('name')));" ++
                "};" ++
                "const r = {" ++
                "  live: lookups(document)," ++
                "  created: lookups(document.implementation.createHTMLDocument('t'))" ++
                "};" ++
                "const expected = names.map((name) => (name.includes('*') ? [] : [name]));" ++
                "const expJson = JSON.stringify(expected);" ++
                "return JSON.stringify(r.live) === expJson && JSON.stringify(r.created) === expJson;" ++
                "})()",
            );
        }
    }
    recordCase(res, "document-collections", ok);
}

// 8. document-node-members
fn runDocumentNodeMembers(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<script>" ++
        "  (function () {" ++
        "    var doc = document.implementation.createHTMLDocument('t');" ++
        "    doc.body.appendChild(doc.createTextNode('a'));" ++
        "    doc.body.appendChild(doc.createTextNode('b'));" ++
        "    doc.normalize();" ++
        "    var bare = new Document();" ++
        "    globalThis.__nodeReport = JSON.stringify({" ++
        "      root: [doc.getRootNode() === doc, bare.getRootNode({ composed: true }) === bare]," ++
        "      connected: [doc.isConnected, bare.isConnected]," ++
        "      normalized: [doc.body.childNodes.length, doc.body.textContent]" ++
        "    });" ++
        "  })();" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "if (!globalThis.__nodeReport) return false;" ++
            "const r = JSON.parse(globalThis.__nodeReport);" ++
            "return JSON.stringify(r.root) === '[true,true]' && " ++
            "  JSON.stringify(r.connected) === '[true,true]' && " ++
            "  JSON.stringify(r.normalized) === '[1,\"ab\"]';" ++
            "})()",
        );
    }
    recordCase(res, "document-node-members", ok);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runAnchorInvalidUrlProtocol(&client, res);
    runAncestorDirLangRestyle(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runAttributesLiveNamednodemap(&client, res);
    runCheckVisibility(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runClassicRegexGlobals(&client, res);
    runDialogMethods(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runDocumentCollections(&client, res);
    runDocumentNodeMembers(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 8 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
