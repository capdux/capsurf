// test/e2e/cp/test_direct_cdp_e2e_batch32.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 32 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 uncovered pure DOM/JS/Layout/CDP suites:
//   1. html-parser (test/e2e/html-parser.e2e.test.ts)
//   2. inset-box-shadow (test/e2e/inset-box-shadow.e2e.test.ts)
//   3. fragment-initial-load (test/e2e/fragment-initial-load.e2e.test.ts)
//   4. interface-own-properties (test/e2e/interface-own-properties.e2e.test.ts)
//   5. pdf-break-properties (test/e2e/pdf-break-properties.e2e.test.ts)
//   6. pdf-page-margins (test/e2e/pdf-page-margins.e2e.test.ts)
//   7. inserted-script-cap (test/e2e/inserted-script-cap.e2e.test.ts)
//   8. web-animations (test/e2e/web-animations.e2e.test.ts)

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

fn capturePdfBytes(client: *DirectCdpClient, alloc: std.mem.Allocator, params_json: []const u8): ([]u8)? {
    const res = client.send("Page.printToPDF", params_json) catch return null;
    defer client.alloc.free(res);
    if (std.mem.indexOf(u8, res, "\"error\"") != null) return null;
    const b64 = extractJsonString(res, "data") ?? return null;
    const dec_len = std.base64.standard.Decoder.calcSizeForSlice(b64) catch return null;
    const out = alloc.alloc(u8, dec_len) catch return null;
    std.base64.standard.Decoder.decode(out, b64) catch {
        alloc.free(out);
        return null;
    };
    return out;
}

fn isPdfWordChar(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

fn countPdfPages(pdf: []const u8): u32 {
    let count: u32 = 0;
    let i: usize = 0;
    while (i + 10 <= pdf.len) : (i += 1) {
        if (std.mem.eql(u8, pdf[i .. i + 5], "/Type")) {
            let j = i + 5;
            while (j < pdf.len && (pdf[j] == ' ' || pdf[j] == '\t' || pdf[j] == '\r' || pdf[j] == '\n')) : (j += 1) {}
            if (j + 5 <= pdf.len && std.mem.eql(u8, pdf[j .. j + 5], "/Page")) {
                if (j + 5 == pdf.len || (!isPdfWordChar(pdf[j + 5]) && pdf[j + 5] != 's')) {
                    count += 1;
                }
            }
        }
    }
    return count;
}

fn buildDataUrlEncoded(alloc: std.mem.Allocator, prefix: []const u8, body: []const u8, suffix: []const u8): ([]u8)? {
    let out: std.ArrayList(u8) = .empty;
    errdefer out.deinit(alloc);
    out.appendSlice(alloc, prefix) catch return null;
    const hex = "0123456789ABCDEF";
    for (b of body) {
        if ((b >= 'A' && b <= 'Z') || (b >= 'a' && b <= 'z') || (b >= '0' && b <= '9') ||
            b == '-' || b == '_' || b == '.' || b == '!' || b == '~' || b == '*' || b == '\'' || b == '(' || b == ')')
        {
            out.append(alloc, b) catch return null;
        } else {
            out.append(alloc, '%') catch return null;
            out.append(alloc, hex[@as(usize, (b >> 4) & 0x0f)]) catch return null;
            out.append(alloc, hex[@as(usize, b & 0x0f)]) catch return null;
        }
    }
    out.appendSlice(alloc, suffix) catch return null;
    return out.toOwnedSlice(alloc) catch null;
}

fn buildDataUrlBase64(alloc: std.mem.Allocator, html: []const u8): ([]u8)? {
    const prefix = "data:text/html;base64,";
    const enc_len = std.base64.standard.Encoder.calcSize(html.len);
    const out = alloc.alloc(u8, prefix.len + enc_len) catch return null;
    @memcpy(out[0..prefix.len], prefix);
    * = std.base64.standard.Encoder.encode(out[prefix.len..], html);
    return out;
}

// 1. html-parser (test/e2e/html-parser.e2e.test.ts)
fn runHtmlParser(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<html><body><h1>Hello</h1></body></html>");
    if (ok) {
        ok = client.evalTrue("document.querySelector('h1').textContent === 'Hello'");
    }
    if (ok) {
        ok = client.setContent("<div><b>Bold <i>Italic</b> Still Italic?</i></div>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const t = document.querySelector('b').textContent;" ++
            "return t.indexOf('Bold ') !== -1 && t.indexOf('Italic') !== -1;" ++
            "})()",
        );
    }
    recordCase(res, "html-parser", ok);
}

// 2. inset-box-shadow (test/e2e/inset-box-shadow.e2e.test.ts)
fn runInsetBoxShadow(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 640);
    const html =
        "<!doctype html><html><body style=\"margin:0;background:#fff\">" ++
        "<div id=\"stack\" style=\"position:relative;margin:10px;height:200px;background:#ff5e1f;border-radius:12px;" ++
        "  box-shadow: 1px 6px 6px 0 #fff3 inset, 0 0 0px 0 #ffffff59 inset, 0 4px 12px 0 #00000005, 0 0 0px 0 #00000005, 0 2px 12px 0 #00000008\"></div>" ++
        "<div id=\"single\" style=\"position:relative;margin:10px;height:200px;background:#ff5e1f;border-radius:12px;" ++
        "  box-shadow: 1px 6px 6px 0 #fff3 inset\"></div>" ++
        "<div id=\"control\" style=\"position:relative;margin:10px;height:100px;background:#ff5e1f;border-radius:12px\"></div>" ++
        "</body></html>";

    if (ok) {
        if (url := buildDataUrlEncoded(client.alloc, "data:text/html,", html, "")) {
            defer client.alloc.free(url);
            ok = client.navigate(url);
        } else {
            ok = false;
        }
    }
    if (ok) {
        if (png_bytes := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(png_bytes);
            if (png := decodePng(client.alloc, png_bytes)) {
                defer client.alloc.free(png.rgba);
                const ys: [3]u32 = [110, 320, 480];
                for (y of ys) {
                    if (400 >= png.width || y >= png.height) {
                        ok = false;
                        break;
                    }
                    const idx = (@as(usize, y) * @as(usize, png.width) + 400) * 4;
                    const r = @as(i32, png.rgba[idx]);
                    const g = @as(i32, png.rgba[idx + 1]);
                    const b = @as(i32, png.rgba[idx + 2]);
                    const a = png.rgba[idx + 3];
                    if (a != 255) ok = false;
                    const diff = @abs(r - 255) + @abs(g - 94) + @abs(b - 31);
                    if (diff >= 30) ok = false;
                }
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    recordCase(res, "inset-box-shadow", ok);
}

// 3. fragment-initial-load (test/e2e/fragment-initial-load.e2e.test.ts)
fn runFragmentInitialLoad(client: *DirectCdpClient, res: *SuiteResult) {
    const html =
        "<!doctype html><html><body>" ++
        "<div style=\"height:2000px\"></div>" ++
        "<div id=\"target\" style=\"height:100px\">target</div>" ++
        "</body></html>";
    let ok = false;
    if (url := buildDataUrlEncoded(client.alloc, "data:text/html;charset=utf-8,", html, "#target")) {
        defer client.alloc.free(url);
        ok = client.navigate(url);
    }
    if (ok) {
        * = usleep(300_000);
        ok = client.evalTrue(
            "(function(){" ++
            "const target = document.getElementById('target');" ++
            "const top = target ? target.getBoundingClientRect().top : -1;" ++
            "return location.hash === '#target' && window.scrollY > 0 && top >= 0 && top < 900;" ++
            "})()",
        );
    }
    recordCase(res, "fragment-initial-load", ok);
}

// 4. interface-own-properties (test/e2e/interface-own-properties.e2e.test.ts)
fn runInterfaceOwnProperties(client: *DirectCdpClient, res: *SuiteResult) {
    const html =
        "<div id=a><span></span>text</div><script>" ++
        "  (function () {" ++
        "    var a = document.getElementById('a');" ++
        "    var make = {" ++
        "      treeWalker: function () { return document.createTreeWalker(a, NodeFilter.SHOW_ELEMENT); }," ++
        "      nodeIterator: function () { return document.createNodeIterator(a); }," ++
        "      validity: function () { return document.createElement('input').validity; }," ++
        "      xpathResult: function () { return document.evaluate('//span', document, null, 0, null); }," ++
        "      xpathExpression: function () { return document.createExpression('//span'); }," ++
        "      range: function () { var r = document.createRange(); r.selectNodeContents(a); return r; }," ++
        "      staticRange: function () { return new StaticRange({ startContainer: a, startOffset: 0, endContainer: a, endOffset: 1 }); }," ++
        "      selection: function () { var s = getSelection(); s.selectAllChildren(a); return s; }," ++
        "      formData: function () { var f = new FormData(); f.append('k', 'v'); return f; }," ++
        "      mutationObserver: function () { return new MutationObserver(function () {}); }," ++
        "      implementation: function () { return document.implementation; }," ++
        "      dataTransfer: function () { return new DataTransfer(); }," ++
        "      dataTransferItems: function () { return new DataTransfer().items; }," ++
        "      dataTransferItem: function () { return new DataTransfer().items.add('x', 'text/plain'); }," ++
        "      mutationRecord: function () {" ++
        "        var observer = new MutationObserver(function () {});" ++
        "        observer.observe(a, { attributes: true });" ++
        "        a.setAttribute('data-x', '1');" ++
        "        return observer.takeRecords()[0];" ++
        "      }" ++
        "    };" ++
        "    var ownKeys = {};" ++
        "    for (var k in make) ownKeys[k] = Object.getOwnPropertyNames(make[k]());" ++
        "    var walker = make.treeWalker();" ++
        "    var iterator = make.nodeIterator();" ++
        "    var span = a.firstChild;" ++
        "    var walked = walker.firstChild() === span;" ++
        "    var xpathFirst = make.xpathResult().iterateNext() === span;" ++
        "    iterator.nextNode();" ++
        "    iterator.nextNode();" ++
        "    a.removeChild(span);" ++
        "    globalThis.__ownReport = JSON.stringify({" ++
        "      ownKeys: ownKeys," ++
        "      walker: [walker.root === a, walker.whatToShow, walker.filter, walked," ++
        "        Object.prototype.hasOwnProperty.call(TreeWalker.prototype, 'root')]," ++
        "      iterator: [iterator.referenceNode === a, iterator.pointerBeforeReferenceNode]," ++
        "      validity: [make.validity().valid, make.validity() instanceof ValidityState]," ++
        "      range: [make.range() instanceof AbstractRange, make.staticRange() instanceof AbstractRange," ++
        "        make.range().endOffset, make.staticRange().collapsed," ++
        "        (function () { try { new AbstractRange(); return 'none'; } catch (e) { return e.constructor.name; } })()]," ++
        "      record: [make.mutationRecord().type, make.mutationRecord().attributeName," ++
        "        (function () { try { new MutationRecord(); return 'none'; } catch (e) { return e.constructor.name; } })()]," ++
        "      internals: [Selection, DOMParser].map(function (C) {" ++
        "        return Object.getOwnPropertyNames(C.prototype).filter(function (k) { return k[0] === '_'; });" ++
        "      })," ++
        "      implementation: [make.implementation().createHTMLDocument('t').title," ++
        "        make.implementation().createDocumentType('html', '', '').ownerDocument === document]," ++
        "      selection: [make.selection().focusOffset, make.selection().getRangeAt(0).endOffset]," ++
        "      formData: [make.formData().get('k'), Array.from(make.formData().keys())," ++
        "        (function () { try { FormData.prototype.get.call({}, 'k'); return 'none'; } catch (e) { return e.constructor.name; } })()," ++
        "        FormData.length, FormData.prototype.append.length]," ++
        "      xpath: [xpathFirst, typeof XPathResult._make, typeof XPathExpression._make]," ++
        "      styleDeclaration: (function () {" ++
        "        var el = document.createElement('div');" ++
        "        el.style.color = 'red';" ++
        "        el.style.setProperty('margin-top', '1px');" ++
        "        var sheet = new CSSStyleSheet();" ++
        "        sheet.insertRule('p { color: blue }');" ++
        "        var decls = [el.style, sheet.cssRules[0].style, getComputedStyle(a)];" ++
        "        return [decls.map(function (d) { return Object.getPrototypeOf(d) === CSSStyleDeclaration.prototype; })," ++
        "          el.style.setProperty === el.style.setProperty," ++
        "          CSSStyleDeclaration.prototype.getPropertyValue.call(el.style, 'color')," ++
        "          sheet.cssRules[0].style.parentRule === sheet.cssRules[0]," ++
        "          Object.keys(el.style), el.style.length, el.style.cssText];" ++
        "      })()," ++
        "      styleSheet: (function () {" ++
        "        var st = document.createElement('style');" ++
        "        st.textContent = 'p { color: red }';" ++
        "        document.head.appendChild(st);" ++
        "        var constructed = new CSSStyleSheet({ disabled: true });" ++
        "        constructed.replaceSync('a { color: blue } b { color: green }');" ++
        "        var sheets = [st.sheet, constructed];" ++
        "        var result = [Object.getPrototypeOf(CSSStyleSheet.prototype) === StyleSheet.prototype," ++
        "          sheets.map(function (s) { return Object.getOwnPropertyNames(s); })," ++
        "          sheets.map(function (s) { return s.cssRules === s.cssRules && s.media instanceof MediaList; })," ++
        "          st.sheet.ownerNode === st, st.sheet.cssRules.length, constructed.cssRules.length," ++
        "          constructed.disabled, constructed.ownerNode," ++
        "          (function () { try { new StyleSheet(); return 'none'; } catch (e) { return e.constructor.name; } })()];" ++
        "        st.remove();" ++
        "        return result;" ++
        "      })()," ++
        "      mediaList: (function () {" ++
        "        var m = new CSSStyleSheet().media;" ++
        "        m.appendMedium('screen');" ++
        "        m.appendMedium('print');" ++
        "        m.deleteMedium('screen');" ++
        "        m.appendMedium('tv');" ++
        "        return [m instanceof MediaList, Array.isArray(m), m.length, m[1], String(m)," ++
        "          Object.getOwnPropertyNames(m), typeof MediaList.prototype.appendMedium," ++
        "          (function () { try { return [...m].join(); } catch (e) { return e.constructor.name; } })()," ++
        "          m[Symbol.iterator] === Array.prototype.values];" ++
        "      })()," ++
        "      tokenList: (function () {" ++
        "        var list = document.createElement('div').classList;" ++
        "        list.add('a', 'b');" ++
        "        return [typeof DOMTokenList.prototype.add, list.add === list.add, list.value," ++
        "          list.toggle('a'), String(list), list.replace('b', 'c'), list[0]," ++
        "          list.forEach === Array.prototype.forEach," ++
        "          list[Symbol.iterator] === Array.prototype[Symbol.iterator]];" ++
        "      })()," ++
        "      dataTransfer: (function () {" ++
        "        var dt = make.dataTransfer();" ++
        "        dt.dropEffect = 'copy';" ++
        "        var item = dt.items.add('x', 'text/plain');" ++
        "        return [dt.dropEffect, dt.effectAllowed, dt.items.length, item.kind, item.type," ++
        "          (function () { try { Object.getOwnPropertyDescriptor(DataTransfer.prototype, 'dropEffect').get.call({}); return 'none'; } catch (e) { return e.constructor.name; } })()," ++
        "          DataTransferItem.length, DataTransferItemList.prototype.add.length," ++
        "          [DataTransferItem, DataTransferItemList].map(function (C) {" ++
        "            try { new C(); return 'none'; } catch (e) { return e.constructor.name; }" ++
        "          })];" ++
        "      })()" ++
        "    });" ++
        "  })();" ++
        "</script>";

    let ok = client.setContent(html);
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "if (!globalThis.__ownReport) return false;" ++
            "const r = JSON.parse(globalThis.__ownReport);" ++
            "const expKeys = ['treeWalker','nodeIterator','validity','xpathResult','xpathExpression'," ++
            "  'mutationObserver','mutationRecord','range','staticRange','selection','formData'," ++
            "  'implementation','dataTransfer','dataTransferItems','dataTransferItem'];" ++
            "for (const k of expKeys) {" ++
            "  if (!Array.isArray(r.ownKeys[k]) || r.ownKeys[k].length !== 0) return false;" ++
            "}" ++
            "return JSON.stringify(r.styleDeclaration) === '[[true,true,true],true,\"red\",true,[\"color\",\"marginTop\"],2,\"color: red; margin-top: 1px;\"]' &&" ++
            "  JSON.stringify(r.styleSheet) === '[true,[[],[]],[true,true],true,1,2,true,null,\"TypeError\"]' &&" ++
            "  JSON.stringify(r.mediaList) === '[true,false,2,\"tv\",\"print, tv\",[\"0\",\"1\"],\"function\",\"print,tv\",true]' &&" ++
            "  JSON.stringify(r.tokenList) === '[\"function\",true,\"a b\",false,\"b\",true,\"c\",true,true]' &&" ++
            "  JSON.stringify(r.dataTransfer) === '[\"copy\",\"uninitialized\",1,\"string\",\"text/plain\",\"TypeError\",0,1,[\"TypeError\",\"TypeError\"]]' &&" ++
            "  JSON.stringify(r.internals) === '[[],[]]' &&" ++
            "  JSON.stringify(r.selection) === '[1,1]' &&" ++
            "  JSON.stringify(r.implementation) === '[\"t\",true]' &&" ++
            "  JSON.stringify(r.formData) === '[\"v\",[\"k\"],\"TypeError\",0,2]' &&" ++
            "  JSON.stringify(r.range) === '[true,true,1,false,\"TypeError\"]' &&" ++
            "  JSON.stringify(r.record) === '[\"attributes\",\"data-x\",\"TypeError\"]' &&" ++
            "  JSON.stringify(r.walker) === '[true,1,null,true,true]' &&" ++
            "  JSON.stringify(r.iterator) === '[true,false]' &&" ++
            "  JSON.stringify(r.validity) === '[true,true]' &&" ++
            "  JSON.stringify(r.xpath) === '[true,\"undefined\",\"undefined\"]';" ++
            "})()",
        );
    }
    recordCase(res, "interface-own-properties", ok);
}

// 5. pdf-break-properties (test/e2e/pdf-break-properties.e2e.test.ts)
fn runPdfBreakProperties(client: *DirectCdpClient, res: *SuiteResult) {
    const zero_margin = "{\"marginTop\":0,\"marginBottom\":0,\"marginLeft\":0,\"marginRight\":0,\"paperWidth\":8.5,\"paperHeight\":11}";

    let ok = client.setContent(
        "<style>" ++
        "  body { margin: 0; font: 16px/1.5 sans-serif; }" ++
        "  section { height: 400px; break-before: page; background: #eee; }" ++
        "  section:first-of-type { break-before: auto; }" ++
        "  .keep { height: 300px; break-inside: avoid; background: #cde; }" ++
        "</style>" ++
        "<section>one</section>" ++
        "<section>two</section>" ++
        "<section>three</section>" ++
        "<div class=\"keep\">keep-together</div>",
    );
    if (ok) {
        if (pdf1 := capturePdfBytes(client, client.alloc, zero_margin)) {
            defer client.alloc.free(pdf1);
            if (countPdfPages(pdf1) != 3) ok = false;
        } else {
            ok = false;
        }
    }

    if (ok) {
        ok = client.setContent(
            "<style>" ++
            "  body { margin: 0; }" ++
            "  .filler { height: 500px; background: #eee; }" ++
            "  .keep { height: 600px; break-inside: avoid; background: #cde; }" ++
            "  .keep + .keep { background: #dec; }" ++
            "</style>" ++
            "<div class=\"filler\"></div>" ++
            "<div class=\"keep\"></div>" ++
            "<div class=\"keep\"></div>",
        );
    }
    if (ok) {
        if (pdf2 := capturePdfBytes(client, client.alloc, zero_margin)) {
            defer client.alloc.free(pdf2);
            if (countPdfPages(pdf2) != 3) ok = false;
        } else {
            ok = false;
        }
    }
    recordCase(res, "pdf-break-properties", ok);
}

// 6. pdf-page-margins (test/e2e/pdf-page-margins.e2e.test.ts)
fn buildMarginDocHtml(alloc: std.mem.Allocator, page_rule: []const u8): ([]u8)? {
    let out: std.ArrayList(u8) = .empty;
    errdefer out.deinit(alloc);
    out.appendSlice(alloc, "<!doctype html><html><head><style>") catch return null;
    out.appendSlice(alloc, page_rule) catch return null;
    out.appendSlice(alloc, "\nbody { margin: 0; font: 16px sans-serif }</style></head><body>") catch return null;
    let i: usize = 0;
    while (i < 40) : (i += 1) {
        let p_buf: [64]u8 = undefined;
        const p = std.fmt.bufPrint(&p_buf, "<p style=\"height:100px;margin:0\">block {d}</p>", .{i}) catch return null;
        out.appendSlice(alloc, p) catch return null;
    }
    out.appendSlice(alloc, "</body></html>") catch return null;
    return out.toOwnedSlice(alloc) catch null;
}

fn pdfMarginPageCount(client: *DirectCdpClient, page_rule: []const u8): u32 {
    const html = buildMarginDocHtml(client.alloc, page_rule) ?? return 0;
    defer client.alloc.free(html);
    const url = buildDataUrlBase64(client.alloc, html) ?? return 0;
    defer client.alloc.free(url);
    if (!client.navigate(url)) return 0;
    const pdf = capturePdfBytes(client, client.alloc, "{\"paperWidth\":8.5,\"paperHeight\":11}") ?? return 0;
    defer client.alloc.free(pdf);
    return countPdfPages(pdf);
}

fn runPdfPageMargins(client: *DirectCdpClient, res: *SuiteResult) {
    const c1 = pdfMarginPageCount(client, "");
    const c2 = pdfMarginPageCount(client, "@page { margin: 2in }");
    recordCase(res, "pdf-page-margins", c1 == 4 && c2 == 7);
}

// 7. inserted-script-cap (test/e2e/inserted-script-cap.e2e.test.ts)
fn runInsertedScriptCap(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<!doctype html><title>t</title><script>" ++
        "  window.__ran = 0;" ++
        "  window.__loaded = 0;" ++
        "  for (var i = 0; i < 1030; i++) {" ++
        "    var s = document.createElement('script');" ++
        "    s.src = 'data:text/javascript,window.__ran%2B%2B//' + i;" ++
        "    s.onload = function () { window.__loaded++; };" ++
        "    document.head.appendChild(s);" ++
        "  }" ++
        "</script>",
    );
    if (ok) {
        let settled = false;
        let polls: u32 = 0;
        while (polls < 200) : (polls += 1) {
            if (client.evalTrue("window.__loaded === 1024 && window.__ran === 1024")) {
                settled = true;
                break;
            }
            * = usleep(50_000);
        }
        ok = settled;
    }
    recordCase(res, "inserted-script-cap", ok);
}

// 8. web-animations (test/e2e/web-animations.e2e.test.ts)
fn runWebAnimations(client: *DirectCdpClient, res: *SuiteResult) {
    // Part 1: paused animations compute the values Chrome computes
    let ok = client.setContent(
        "<script>" ++
        "  const mk = () => { const d = document.createElement('div'); document.body.appendChild(d); return d; };" ++
        "  const probe = (kf, opts, t) => {" ++
        "    const el = mk(); const a = el.animate(kf, opts); a.pause(); a.currentTime = t;" ++
        "    const cs = getComputedStyle(el);" ++
        "    return { color: cs.color, opacity: cs.opacity, width: cs.width, ps: a.playState, ct: a.currentTime," ++
        "      prog: a.effect.getComputedTiming().progress };" ++
        "  };" ++
        "  window.__probes = {" ++
        "    xlike: probe({ color: ['#4a8e2c', '#c3d1f0'], transform: ['rotate(0deg)', 'rotate(217deg)']," ++
        "      easing: 'cubic-bezier(0.25,0.1,0.6,0.9)' }, 4096, 2050)," ++
        "    opacityMid: probe([{ opacity: 0 }, { opacity: 1 }], { duration: 1000, easing: 'ease-in' }, 300)," ++
        "    widthKeyframes: probe([{ width: '10px' }, { width: '50px', offset: 0.25 }, { width: '110px' }], 1000, 500)," ++
        "    beforeNoFill: probe({ opacity: [0.2, 0.8] }, { duration: 1000, delay: 500 }, 100)," ++
        "    beforeBackwards: probe({ opacity: [0.2, 0.8] }, { duration: 1000, delay: 500, fill: 'backwards' }, 100)," ++
        "    alternate: probe({ opacity: [0, 1] }, { duration: 1000, iterations: 3, direction: 'alternate' }, 1250)," ++
        "    afterForwards: probe({ opacity: [0, 1] }, { duration: 1000, fill: 'forwards' }, 5000)" ++
        "  };" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const p = globalThis.__probes;" ++
            "if (!p) return false;" ++
            "return p.xlike.color === 'rgb(144, 180, 157)' && p.xlike.opacity === '1' && typeof p.xlike.width === 'string' && p.xlike.ps === 'paused' && p.xlike.ct === 2050 && p.xlike.prog === 0.50048828125 &&" ++
            "  p.opacityMid.color === 'rgb(0, 0, 0)' && p.opacityMid.opacity === '0.129577' && p.opacityMid.ps === 'paused' && p.opacityMid.ct === 300 && Math.abs(p.opacityMid.prog - 0.12957676074547098) < 1e-6 &&" ++
            "  p.widthKeyframes.color === 'rgb(0, 0, 0)' && p.widthKeyframes.opacity === '1' && p.widthKeyframes.width === '70px' && p.widthKeyframes.ps === 'paused' && p.widthKeyframes.ct === 500 && p.widthKeyframes.prog === 0.5 &&" ++
            "  p.beforeNoFill.opacity === '1' && p.beforeNoFill.ps === 'paused' && p.beforeNoFill.ct === 100 && p.beforeNoFill.prog === null &&" ++
            "  p.beforeBackwards.opacity === '0.2' && p.beforeBackwards.ps === 'paused' && p.beforeBackwards.ct === 100 && p.beforeBackwards.prog === 0 &&" ++
            "  p.alternate.opacity === '0.75' && p.alternate.ps === 'paused' && p.alternate.ct === 1250 && p.alternate.prog === 0.75 &&" ++
            "  p.afterForwards.opacity === '1' && p.afterForwards.ps === 'paused' && p.afterForwards.ct === 5000 && p.afterForwards.prog === 1;" ++
            "})()",
        );
    }

    // Part 2: caller sees the same values & cancel()
    if (ok) {
        ok = client.setContent("<div id=t>x</div>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const el = document.getElementById('t');" ++
            "const a = el.animate({ color: ['#4a8e2c', '#c3d1f0'], transform: ['rotate(0deg)', 'rotate(217deg)'], easing: 'cubic-bezier(0.25,0.1,0.6,0.9)' }, 4096);" ++
            "a.pause(); a.currentTime = 2050;" ++
            "const color = getComputedStyle(el).color;" ++
            "a.cancel();" ++
            "return color === 'rgb(144, 180, 157)' && getComputedStyle(el).color === 'rgb(0, 0, 0)' && el.getAnimations().length === 0;" ++
            "})()",
        );
    }

    // Part 3: running animation advances, finishes, and lets go of its effect
    if (ok) {
        ok = client.setContent("<div id=t>x</div>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(async function(){" ++
            "const el = document.getElementById('t');" ++
            "const events = [];" ++
            "const a = el.animate([{ opacity: 0 }, { opacity: 1 }], 300);" ++
            "a.onfinish = (e) => events.push('finish:' + e.currentTime);" ++
            "const listed = document.getAnimations().length;" ++
            "const states = [a.playState];" ++
            "await new Promise((r) => setTimeout(r, 100));" ++
            "const mid = Number(getComputedStyle(el).opacity);" ++
            "const resolved = await a.finished;" ++
            "await new Promise((r) => setTimeout(r, 0));" ++
            "states.push(a.playState);" ++
            "return listed === 1 && states[0] === 'running' && states[1] === 'finished' &&" ++
            "  mid > 0 && mid < 1 && resolved === a &&" ++
            "  events.length === 1 && events[0] === 'finish:300' &&" ++
            "  getComputedStyle(el).opacity === '1' && a.currentTime === 300 && el.getAnimations().length === 0;" ++
            "})()",
        );
    }

    // Part 4: bad timing and keyframes throw what Chrome throws
    if (ok) {
        ok = client.setContent("<div id=t>x</div>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const el = document.getElementById('t');" ++
            "const name = (f) => { try { f(); return 'ok'; } catch (e) { return typeof e === 'object' && e !== null ? String(Reflect.get(e, 'name')) : String(e); } };" ++
            "const easing = name(() => el.animate({ opacity: [0, 1] }, { duration: 100, easing: 'bogus' }));" ++
            "const duration = name(() => el.animate({ opacity: [0, 1] }, { duration: -1 }));" ++
            "const offsets = name(() => el.animate([{ opacity: 0, offset: 0.8 }, { opacity: 1, offset: 0.2 }], 100));" ++
            "const fill = name(() => Reflect.apply(el.animate, el, [{ opacity: [0, 1] }, { duration: 100, fill: 'sideways' }]));" ++
            "const valid = name(() => el.animate({ opacity: [0, 1] }, { duration: 100, easing: 'steps(4, end)' }));" ++
            "return easing === 'TypeError' && duration === 'TypeError' && offsets === 'TypeError' && fill === 'TypeError' && valid === 'ok';" ++
            "})()",
        );
    }

    // Part 5: EFFECT_TARGET_CHANGES (clear-effect, clear-target, retarget, replace)
    if (ok) {
        ok = client.setContent("<div id=old></div><div id=new></div>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const oldTarget = document.getElementById('old');" ++
            "const newTarget = document.getElementById('new');" ++
            "const keyframes = [{ opacity: 0.2 }, { opacity: 0.8 }];" ++
            "const run = (mut, expNext) => {" ++
            "  const animation = oldTarget.animate(keyframes, { duration: 1000 });" ++
            "  animation.pause(); animation.currentTime = 500;" ++
            "  const before = getComputedStyle(oldTarget).opacity;" ++
            "  const effect = animation.effect;" ++
            "  if (!(effect instanceof KeyframeEffect)) return false;" ++
            "  if (mut === 'clear-effect') animation.effect = null;" ++
            "  else if (mut === 'clear-target') effect.target = null;" ++
            "  else if (mut === 'retarget') effect.target = newTarget;" ++
            "  else if (mut === 'replace') animation.effect = new KeyframeEffect(newTarget, keyframes, { duration: 1000 });" ++
            "  const res = before === '0.5' && getComputedStyle(oldTarget).opacity === '1' && getComputedStyle(newTarget).opacity === expNext;" ++
            "  animation.cancel();" ++
            "  return res;" ++
            "};" ++
            "return run('clear-effect', '1') && run('clear-target', '1') && run('retarget', '0.5') && run('replace', '0.5');" ++
            "})()",
        );
    }

    recordCase(res, "web-animations", ok);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runHtmlParser(&client, res);
    runInsetBoxShadow(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runFragmentInitialLoad(&client, res);
    runInterfaceOwnProperties(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runPdfBreakProperties(&client, res);
    runPdfPageMargins(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runInsertedScriptCap(&client, res);
    runWebAnimations(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 32 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
