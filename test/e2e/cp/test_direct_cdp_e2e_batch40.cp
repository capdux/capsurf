// test/e2e/cp/test_direct_cdp_e2e_batch40.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 40 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 uncovered pure DOM/CSS/Layout/JS/CDP suites:
//   1. abspos-escapes-overflow-clip (test/e2e/abspos-escapes-overflow-clip.e2e.test.ts)
//   2. ancestor-dir-lang-restyle (test/e2e/ancestor-dir-lang-restyle.e2e.test.ts)
//   3. attributes-live-namednodemap (test/e2e/attributes-live-namednodemap.e2e.test.ts)
//   4. check-visibility (test/e2e/check-visibility.e2e.test.ts)
//   5. css-supports-condition (test/e2e/css-supports-condition.e2e.test.ts)
//   6. cssom-insert-rule-cascade (test/e2e/cssom-insert-rule-cascade.e2e.test.ts)
//   7. dom-rect (test/e2e/dom-rect.e2e.test.ts)
//   8. offset-geometry (test/e2e/offset-geometry.e2e.test.ts + html/offset-geometry.html)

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

fn findRedBbox(png: DecodedPng, y_min: u32, y_max: u32): (BBox)? {
    let min_x: u32 = png.width;
    let min_y: u32 = png.height;
    let max_x: u32 = 0;
    let max_y: u32 = 0;
    let found = false;

    const end_y = if (y_max < png.height) y_max else png.height;
    let y: u32 = y_min;
    while (y < end_y) : (y += 1) {
        let x: u32 = 0;
        while (x < png.width) : (x += 1) {
            const idx = (@as(usize, y) * @as(usize, png.width) + @as(usize, x)) * 4;
            const r = png.rgba[idx];
            const g = png.rgba[idx + 1];
            const b = png.rgba[idx + 2];
            if (r > 150 && g < 80 && b < 80) {
                found = true;
                if (x < min_x) min_x = x;
                if (y < min_y) min_y = y;
                if (x > max_x) max_x = x;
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
// 1. abspos-escapes-overflow-clip (test/e2e/abspos-escapes-overflow-clip.e2e.test.ts)
// ============================================================================
fn paintAbsposShell(client: *DirectCdpClient, clip_css: []const u8, box_css: []const u8): (BBox)? {
    let buf: [1024]u8 = undefined;
    const html = std.fmt.bufPrint(
        &buf,
        "<!doctype html>\n" ++
        "<meta charset=\"utf-8\">\n" ++
        "<style>\n" ++
        "  html, body, .clip {{ margin: 0; height: 100% }}\n" ++
        "  body {{ background: #fff }}\n" ++
        "  .clip {{ {s} }}\n" ++
        "  .box {{ background: #e00; {s} }}\n" ++
        "</style>\n" ++
        "<div class=\"clip\"><div class=\"box\"></div></div>",
        .{ clip_css, box_css },
    ) catch return null;
    if (!client.setContent(html)) return null;
    const png_bytes = captureScreenshotPng(client, client.alloc) ?? return null;
    defer client.alloc.free(png_bytes);
    const png = decodePng(client.alloc, png_bytes) ?? return null;
    defer client.alloc.free(png.rgba);
    return findRedBbox(png, 0, 200);
}

fn runAbsposEscapesOverflowClip(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(400, 200);
    const abs_css = "position: absolute; left: 0; top: 0; width: 300px; height: 40px";
    const pinned_css = "position: absolute; inset: 0";

    if (ok) {
        if (b := paintAbsposShell(client, "width: 120px; overflow: hidden", abs_css)) {
            ok = (b.x == 0 && b.w == 300);
        } else {
            ok = false;
        }
    }
    if (ok) {
        if (b := paintAbsposShell(client, "width: 120px; overflow: hidden", pinned_css)) {
            ok = (b.x == 0 && b.y == 0 && b.w == 400 && b.h == 200);
        } else {
            ok = false;
        }
    }
    if (ok) {
        if (b := paintAbsposShell(client, "width: 120px; overflow: hidden; position: relative", abs_css)) {
            ok = (b.w == 120);
        } else {
            ok = false;
        }
    }
    if (ok) {
        if (b := paintAbsposShell(client, "width: 120px; overflow: hidden", "width: 300px; height: 40px")) {
            ok = (b.w == 120);
        } else {
            ok = false;
        }
    }
    if (ok) {
        if (b := paintAbsposShell(client, "width: 120px; overflow: hidden", "position: fixed; left: 0; top: 0; width: 300px; height: 40px")) {
            ok = (b.w == 300);
        } else {
            ok = false;
        }
    }
    if (ok) {
        if (b := paintAbsposShell(client, "width: 120px", abs_css)) {
            ok = (b.w == 300);
        } else {
            ok = false;
        }
    }
    recordCase(res, "abspos-escapes-overflow-clip", ok);
}

// ============================================================================
// 2. ancestor-dir-lang-restyle (test/e2e/ancestor-dir-lang-restyle.e2e.test.ts)
// ============================================================================
const ANCESTOR_DIR_LANG_MARKUP =
    "<style>\n" ++
    "  #rtl:dir(rtl) + span, #ltr:dir(ltr) + span,\n" ++
    "  #self:dir(rtl) + span, #fr:lang(fr) + span { background: lime; }\n" ++
    "</style>\n" ++
    "<div id=\"a\"><div><div id=\"rtl\"></div><span id=\"rtl-s\">x</span></div></div>\n" ++
    "<div id=\"b\" dir=\"rtl\"><div><div id=\"ltr\"></div><span id=\"auto-s\">x</span></div></div>\n" ++
    "<div><div id=\"self\"></div><span id=\"self-s\">x</span></div>\n" ++
    "<div id=\"c\" lang=\"en\"><div><div id=\"fr\"></div><span id=\"fr-s\">x</span></div></div>";

const ANCESTOR_DIR_PAINT_MARKUP =
    "<!doctype html><style>\n" ++
    "  html, body { margin: 0 }\n" ++
    "  #outer { direction: ltr }\n" ++
    "  #subject:dir(rtl) + span { background-color: lime }\n" ++
    "  #target { font: 16px/24px sans-serif }\n" ++
    "</style>\n" ++
    "<div id=\"outer\" style=\"-webkit-locale: 'en'\">\n" ++
    "  <div><div id=\"subject\"></div><span id=\"target\">&nbsp;latin</span></div>\n" ++
    "</div>\n" ++
    "<script>\n" ++
    "  const outer = document.getElementById(\"outer\");\n" ++
    "  outer.offsetTop;\n" ++
    "  outer.setAttribute(\"dir\", \"rtl\");\n" ++
    "</script>";

fn runAncestorDirLangRestyle(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(ANCESTOR_DIR_LANG_MARKUP);
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const LIME = \"rgb(0, 255, 0)\";\n" ++
            "  const bg = (id) => getComputedStyle(document.getElementById(id)).backgroundColor;\n" ++
            "  const before = [bg(\"rtl-s\"), bg(\"auto-s\"), bg(\"self-s\"), bg(\"fr-s\")];\n" ++
            "  if (before.includes(LIME)) return false;\n" ++
            "  document.getElementById(\"a\")?.setAttribute(\"dir\", \"rtl\");\n" ++
            "  document.getElementById(\"b\")?.setAttribute(\"dir\", \"auto\");\n" ++
            "  document.getElementById(\"self\")?.setAttribute(\"dir\", \"rtl\");\n" ++
            "  document.getElementById(\"c\")?.setAttribute(\"lang\", \"fr\");\n" ++
            "  return bg(\"rtl-s\") === LIME && bg(\"auto-s\") === LIME && bg(\"self-s\") === LIME && bg(\"fr-s\") === LIME;\n" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.setContent(ANCESTOR_DIR_PAINT_MARKUP);
    }
    if (ok) {
        if (png_bytes := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(png_bytes);
            if (png := decodePng(client.alloc, png_bytes)) {
                defer client.alloc.free(png.rgba);
                const pixel = (10 * @as(usize, png.width) + 1) * 4;
                if (pixel + 4 <= png.rgba.len) {
                    ok = (png.rgba[pixel] == 0 && png.rgba[pixel + 1] == 255 && png.rgba[pixel + 2] == 0 && png.rgba[pixel + 3] == 255);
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
    recordCase(res, "ancestor-dir-lang-restyle", ok);
}

// ============================================================================
// 3. attributes-live-namednodemap (test/e2e/attributes-live-namednodemap.e2e.test.ts)
// ============================================================================
const ATTRIBUTES_LIVE_MARKUP =
    "<div id=\"t\" class=\"c\" data-x=\"1\">x</div>\n" ++
    "<script>\n" ++
    "  const el = document.getElementById(\"t\");\n" ++
    "  const out = {};\n" ++
    "  const attrs = el.attributes;\n" ++
    "  out.initial = Array.prototype.map.call(attrs, (a) => a.name);\n" ++
    "  out.initialLength = attrs.length;\n" ++
    "  el.removeAttribute(\"id\");\n" ++
    "  out.afterRemoveLength = attrs.length;\n" ++
    "  out.afterRemoveFirst = attrs[0] && attrs[0].name;\n" ++
    "  out.afterRemoveGetNamed = attrs.getNamedItem(\"id\");\n" ++
    "  out.afterRemoveItem = Array.prototype.map.call(attrs, (a) => a.name);\n" ++
    "  el.setAttribute(\"data-y\", \"z\");\n" ++
    "  out.afterAddLength = attrs.length;\n" ++
    "  out.afterAddGetNamed = attrs.getNamedItem(\"data-y\") && attrs.getNamedItem(\"data-y\").value;\n" ++
    "  out.afterAddKeys = Object.keys(attrs).length;\n" ++
    "  let iterations = 0;\n" ++
    "  out.drainError = null;\n" ++
    "  try {\n" ++
    "    while (attrs.length) {\n" ++
    "      if (++iterations > 20) break;\n" ++
    "      el.removeAttributeNode(attrs[0]);\n" ++
    "    }\n" ++
    "  } catch (e) {\n" ++
    "    out.drainError = String(e && e.name);\n" ++
    "  }\n" ++
    "  out.drainIterations = iterations;\n" ++
    "  out.remaining = attrs.length;\n" ++
    "  out.elementAttrNames = Array.prototype.map.call(el.attributes, (a) => a.name);\n" ++
    "  window.__out = out;\n" ++
    "</script>";

fn runAttributesLiveNamedNodeMap(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(ATTRIBUTES_LIVE_MARKUP);
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const r = window.__out;\n" ++
            "  if (!r) return false;\n" ++
            "  return JSON.stringify(r.initial) === JSON.stringify([\"id\", \"class\", \"data-x\"]) &&\n" ++
            "    r.initialLength === 3 &&\n" ++
            "    r.afterRemoveLength === 2 &&\n" ++
            "    r.afterRemoveFirst === \"class\" &&\n" ++
            "    r.afterRemoveGetNamed === null &&\n" ++
            "    JSON.stringify(r.afterRemoveItem) === JSON.stringify([\"class\", \"data-x\"]) &&\n" ++
            "    r.afterAddLength === 3 &&\n" ++
            "    r.afterAddGetNamed === \"z\" &&\n" ++
            "    r.afterAddKeys === 3 &&\n" ++
            "    r.drainError === null &&\n" ++
            "    r.drainIterations === 3 &&\n" ++
            "    r.remaining === 0 &&\n" ++
            "    JSON.stringify(r.elementAttrNames) === \"[]\";\n" ++
            "})()",
        );
    }
    recordCase(res, "attributes-live-namednodemap", ok);
}

// ============================================================================
// 4. check-visibility (test/e2e/check-visibility.e2e.test.ts)
// ============================================================================
const CHECK_VISIBILITY_MARKUP =
    "<div id=\"shown\">a</div>\n" ++
    "<div style=\"display: none\"><span id=\"underNone\">b</span></div>\n" ++
    "<div id=\"contents\" style=\"display: contents\">c</div>\n" ++
    "<div style=\"opacity: 0\"><span id=\"clear\">d</span></div>\n" ++
    "<div id=\"hidden\" style=\"visibility: hidden\">e</div>\n" ++
    "<script>\n" ++
    "  const $ = (id) => document.getElementById(id);\n" ++
    "  window.__vis = JSON.stringify([\n" ++
    "    $(\"shown\").checkVisibility(),\n" ++
    "    $(\"underNone\").checkVisibility(),\n" ++
    "    $(\"contents\").checkVisibility(),\n" ++
    "    $(\"clear\").checkVisibility(),\n" ++
    "    $(\"clear\").checkVisibility({ checkOpacity: true }),\n" ++
    "    $(\"hidden\").checkVisibility(),\n" ++
    "    $(\"hidden\").checkVisibility({ checkVisibilityCSS: true }),\n" ++
    "    document.createElement(\"div\").checkVisibility(),\n" ++
    "  ]);\n" ++
    "</script>";

fn runCheckVisibility(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(CHECK_VISIBILITY_MARKUP);
    if (ok) {
        ok = client.evalTrue(
            "window.__vis === JSON.stringify([true, false, false, true, false, true, false, false])",
        );
    }
    recordCase(res, "check-visibility", ok);
}

// ============================================================================
// 5. css-supports-condition (test/e2e/css-supports-condition.e2e.test.ts)
// ============================================================================
fn runCssSupportsCondition(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<!doctype html><body></body>");
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const S = (x) => CSS.supports(x);\n" ++
            "  const r = {\n" ++
            "    and: S(\"(display: grid) and (display: flex)\"),\n" ++
            "    or: S(\"(display: grid) or (display: bogus)\"),\n" ++
            "    not: S(\"not (display: bogus)\"),\n" ++
            "    nested: S(\"((display: grid) and ((display: flex) or (display: block)))\"),\n" ++
            "    mixedNoParens: S(\"(display: grid) and (display: flex) or (display: block)\"),\n" ++
            "    notUnknown: S(\"not random-function(foo)\"),\n" ++
            "    orUnknown: S(\"(display: grid) or random-function(foo)\"),\n" ++
            "    andUnknown: S(\"(display: grid) and random-function(foo)\"),\n" ++
            "    selHas: S(\"selector(:has(a))\"),\n" ++
            "    selGarbage: S(\"selector(!!)\"),\n" ++
            "    custom: S(\"(--x: 1)\"),\n" ++
            "    urlVal: S(\"(background: url(http://a/b.png))\"),\n" ++
            "  };\n" ++
            "  return r.and === true && r.or === true && r.not === true && r.nested === true &&\n" ++
            "    r.mixedNoParens === false && r.notUnknown === false && r.orUnknown === true &&\n" ++
            "    r.andUnknown === false && r.selHas === true && r.selGarbage === false &&\n" ++
            "    r.custom === true && r.urlVal === true;\n" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const style = document.createElement(\"div\").style;\n" ++
            "  const checks = [\n" ++
            "    [\"color\", \"color\"],\n" ++
            "    [\"background-color\", \"backgroundColor\"],\n" ++
            "    [\"-webkit-transform\", \"webkitTransform\"],\n" ++
            "    [\"-moz-animation\", \"MozAnimation\"],\n" ++
            "  ];\n" ++
            "  style.setProperty(\"--declared\", \"yes\");\n" ++
            "  for (const [property, attribute] of checks) {\n" ++
            "    const supported = CSS.supports(property, \"inherit\");\n" ++
            "    if ((property in style) !== supported) return false;\n" ++
            "    if ((attribute in style) !== supported) return false;\n" ++
            "  }\n" ++
            "  return (\"mozAnimation\" in style) === false &&\n" ++
            "    (\"webkit-transform\" in style) === false &&\n" ++
            "    (\"notAProperty\" in style) === false &&\n" ++
            "    (\"--missing\" in style) === false &&\n" ++
            "    (\"--declared\" in style) === false &&\n" ++
            "    [\"cssText\", \"length\", \"setProperty\", \"getPropertyValue\", \"removeProperty\", \"item\"].every((m) => m in style) &&\n" ++
            "    (Symbol.iterator in style);\n" ++
            "})()",
        );
    }
    recordCase(res, "css-supports-condition", ok);
}

// ============================================================================
// 6. cssom-insert-rule-cascade (test/e2e/cssom-insert-rule-cascade.e2e.test.ts)
// ============================================================================
fn runCssomInsertRuleCascade(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<!doctype html><head></head><body></body>");
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const st = document.createElement(\"style\");\n" ++
            "  document.head.appendChild(st);\n" ++
            "  const d = document.createElement(\"div\");\n" ++
            "  d.className = \"target\";\n" ++
            "  document.body.appendChild(d);\n" ++
            "  const color = () => getComputedStyle(d).color;\n" ++
            "  st.sheet.insertRule(\".target { color: rgb(1, 2, 3); }\", 0);\n" ++
            "  const first = color();\n" ++
            "  for (let i = 0; i < 50; i++) st.sheet.insertRule(\".filler\" + i + \" { color: red; }\", st.sheet.cssRules.length);\n" ++
            "  st.sheet.insertRule(\".target { color: rgb(4, 5, 6); }\", st.sheet.cssRules.length);\n" ++
            "  const last = color();\n" ++
            "  st.sheet.deleteRule(st.sheet.cssRules.length - 1);\n" ++
            "  const afterDelete = color();\n" ++
            "  st.sheet.insertRule(\".target { color: rgb(7, 8, 9); }\", st.sheet.cssRules.length);\n" ++
            "  st.remove();\n" ++
            "  const afterRemove = color();\n" ++
            "  return first === \"rgb(1, 2, 3)\" && last === \"rgb(4, 5, 6)\" &&\n" ++
            "    afterDelete === \"rgb(1, 2, 3)\" && afterRemove === \"rgb(0, 0, 0)\";\n" ++
            "})()",
        );
    }
    recordCase(res, "cssom-insert-rule-cascade", ok);
}

// ============================================================================
// 7. dom-rect (test/e2e/dom-rect.e2e.test.ts)
// ============================================================================
const DOM_RECT_MARKUP =
    "<div id=\"box\" style=\"width: 30px; height: 20px\"></div>\n" ++
    "<script>\n" ++
    "  const r = new DOMRect(10, 20, -4, 5);\n" ++
    "  const before = [r.left, r.right, r.top, r.bottom];\n" ++
    "  r.width = 6;\n" ++
    "  const box = document.getElementById(\"box\").getBoundingClientRect();\n" ++
    "  window.__rect = JSON.stringify({\n" ++
    "    before, after: [r.left, r.right],\n" ++
    "    json: new DOMRectReadOnly(1, 2, 3, 4).toJSON(),\n" ++
    "    from: DOMRect.fromRect({ x: 7 }).x,\n" ++
    "    tag: Object.prototype.toString.call(new DOMRectReadOnly()),\n" ++
    "    readOnly: (() => { const ro = new DOMRectReadOnly(1); ro.x = 9; return ro.x; })(),\n" ++
    "    layout: [box instanceof DOMRect, box instanceof DOMRectReadOnly, box.width, box.height],\n" ++
    "  });\n" ++
    "  const list = document.getElementById(\"box\").getClientRects();\n" ++
    "  const range = document.createRange();\n" ++
    "  range.selectNodeContents(document.getElementById(\"box\"));\n" ++
    "  const rangeList = range.getClientRects();\n" ++
    "  const attempt = (f) => { try { f(); return \"none\"; } catch (e) { return e.constructor.name; } };\n" ++
    "  window.__shape = JSON.stringify({\n" ++
    "    ownKeys: [Object.keys(r), Object.keys(list)],\n" ++
    "    protoKeys: Object.keys(DOMRectReadOnly.prototype),\n" ++
    "    list: [list instanceof DOMRectList, list.length, list.item(0) === list[0], list.item(1),\n" ++
    "      Object.prototype.toString.call(list), [...list].length],\n" ++
    "    range: [rangeList instanceof DOMRectList, rangeList.length,\n" ++
    "      range.getBoundingClientRect() instanceof DOMRect,\n" ++
    "      document.createRange().getBoundingClientRect() instanceof DOMRect],\n" ++
    "    fromRect: [Object.hasOwn(DOMRect, \"fromRect\"), DOMRectReadOnly.fromRect.length,\n" ++
    "      DOMRect.fromRect() instanceof DOMRect],\n" ++
    "    illegal: [\n" ++
    "      attempt(() => new DOMRectList()),\n" ++
    "      attempt(() => Object.getOwnPropertyDescriptor(DOMRectReadOnly.prototype, \"x\").get.call({})),\n" ++
    "      attempt(() => DOMRectList.prototype.item.call({}, 0)),\n" ++
    "    ],\n" ++
    "  });\n" ++
    "</script>";

fn runDomRect(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(DOM_RECT_MARKUP);
    if (ok) {
        ok = client.evalTrue(
            "window.__shape === JSON.stringify({\n" ++
            "  ownKeys: [[], [\"0\"]],\n" ++
            "  protoKeys: [\"x\", \"y\", \"width\", \"height\", \"top\", \"right\", \"bottom\", \"left\", \"toJSON\"],\n" ++
            "  list: [true, 1, true, null, \"[object DOMRectList]\", 1],\n" ++
            "  range: [true, 1, true, true],\n" ++
            "  fromRect: [true, 0, true],\n" ++
            "  illegal: [\"TypeError\", \"TypeError\", \"TypeError\"],\n" ++
            "})",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "window.__rect === JSON.stringify({\n" ++
            "  before: [6, 10, 20, 25],\n" ++
            "  after: [10, 16],\n" ++
            "  json: { x: 1, y: 2, width: 3, height: 4, top: 2, right: 4, bottom: 6, left: 1 },\n" ++
            "  from: 7,\n" ++
            "  tag: \"[object DOMRectReadOnly]\",\n" ++
            "  readOnly: 1,\n" ++
            "  layout: [true, true, 30, 20],\n" ++
            "})",
        );
    }
    recordCase(res, "dom-rect", ok);
}

// ============================================================================
// 8. offset-geometry (test/e2e/offset-geometry.e2e.test.ts + html/offset-geometry.html)
// ============================================================================
const OFFSET_GEOMETRY_HTML =
    "<style>\n" ++
    "  #rel { position: relative; margin-top: 12px; border: 4px solid #999; padding: 6px; width: 300px; height: 200px }\n" ++
    "  #inner { margin-top: 10px; margin-left: 20px; width: 100px; height: 40px; background: #ccf }\n" ++
    "  #abs { position: absolute; top: 25px; left: 35px; width: 50px; height: 20px; background: #fcc }\n" ++
    "  #scroller { overflow: scroll; height: 100px; position: relative; margin-top: 8px }\n" ++
    "  #spacer { height: 200px }\n" ++
    "  #after { height: 30px; background: #cfc }\n" ++
    "  #fixed { position: fixed; top: 5px; left: 7px; width: 40px; height: 16px }\n" ++
    "  table { border-collapse: collapse; margin-top: 8px }\n" ++
    "  td { padding: 3px; border: 1px solid #000 }\n" ++
    "</style>\n" ++
    "<div id=\"first\" style=\"height: 50px\">first</div>\n" ++
    "<div id=\"rel\">\n" ++
    "  <div id=\"inner\">inner</div>\n" ++
    "  <div id=\"abs\">abs</div>\n" ++
    "</div>\n" ++
    "<div id=\"scroller\">\n" ++
    "  <div id=\"spacer\"></div>\n" ++
    "  <div id=\"after\">after</div>\n" ++
    "</div>\n" ++
    "<div id=\"fixed\">fixed</div>\n" ++
    "<div id=\"contents\" style=\"display: contents\"><span>flattened</span></div>\n" ++
    "<table><tr><td id=\"cell\"><span id=\"incell\">x</span></td></tr></table>";

fn runOffsetGeometry(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(OFFSET_GEOMETRY_HTML);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const $ = (id) => document.getElementById(id);\n" ++
            "  const parentId = (el) => el.offsetParent ? (el.offsetParent.id || el.offsetParent.tagName) : null;\n" ++
            "  const r = {\n" ++
            "    first: [parentId($(\"first\")), $(\"first\").offsetTop, $(\"first\").offsetLeft],\n" ++
            "    rel: [parentId($(\"rel\")), $(\"rel\").offsetTop, $(\"rel\").offsetLeft],\n" ++
            "    inner: [parentId($(\"inner\")), $(\"inner\").offsetTop, $(\"inner\").offsetLeft],\n" ++
            "    abs: [parentId($(\"abs\")), $(\"abs\").offsetTop, $(\"abs\").offsetLeft],\n" ++
            "    after: [parentId($(\"after\")), $(\"after\").offsetTop, $(\"after\").offsetLeft],\n" ++
            "    fixed: [parentId($(\"fixed\")), $(\"fixed\").offsetTop, $(\"fixed\").offsetLeft],\n" ++
            "    contents: [parentId($(\"contents\")), $(\"contents\").offsetTop, $(\"contents\").offsetLeft],\n" ++
            "    cell: parentId($(\"cell\")),\n" ++
            "    incell: parentId($(\"incell\")),\n" ++
            "    body: [document.body.offsetParent, document.body.offsetTop],\n" ++
            "    html: [document.documentElement.offsetParent],\n" ++
            "  };\n" ++
            "  return JSON.stringify(r) === JSON.stringify({\n" ++
            "    first: [\"BODY\", 8, 8],\n" ++
            "    rel: [\"BODY\", 70, 8],\n" ++
            "    inner: [\"rel\", 16, 26],\n" ++
            "    abs: [\"rel\", 25, 35],\n" ++
            "    after: [\"scroller\", 200, 0],\n" ++
            "    fixed: [null, 5, 7],\n" ++
            "    contents: [null, 0, 0],\n" ++
            "    cell: \"TABLE\",\n" ++
            "    incell: \"cell\",\n" ++
            "    body: [null, 0],\n" ++
            "    html: [null],\n" ++
            "  });\n" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const mk = (html) => {\n" ++
            "    const host = document.createElement(\"div\");\n" ++
            "    host.innerHTML = html;\n" ++
            "    document.body.appendChild(host);\n" ++
            "    return host;\n" ++
            "  };\n" ++
            "  const s = mk('<div id=\"st\" style=\"width:40px;height:20px;top:50px;left:50px\"></div>');\n" ++
            "  const stBefore = s.firstElementChild.getBoundingClientRect();\n" ++
            "  const r = mk('<div style=\"width:100px;height:100px\"><div id=\"rp\" style=\"position:relative;top:-50%;width:40px;height:20px\"></div></div>');\n" ++
            "  const rpRect = r.firstElementChild.firstElementChild.getBoundingClientRect();\n" ++
            "  const rTop = r.firstElementChild.getBoundingClientRect().top;\n" ++
            "  const a = mk('<div style=\"width:100px\"><div id=\"ra\" style=\"position:relative;top:-50%;width:40px;height:20px\"></div></div>');\n" ++
            "  const raRect = a.firstElementChild.firstElementChild.getBoundingClientRect();\n" ++
            "  const aTop = a.firstElementChild.getBoundingClientRect().top;\n" ++
            "  const staticUnmoved = stBefore.left === s.getBoundingClientRect().left && stBefore.top === s.getBoundingClientRect().top;\n" ++
            "  const relPctShift = Math.round(rpRect.top - rTop);\n" ++
            "  const relAutoShift = Math.round(raRect.top - aTop);\n" ++
            "  s.remove(); r.remove(); a.remove();\n" ++
            "  return staticUnmoved && relPctShift === -50 && relAutoShift === 0;\n" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const scroller = document.getElementById(\"scroller\");\n" ++
            "  const after = document.getElementById(\"after\");\n" ++
            "  const beforeRect = after.getBoundingClientRect().top;\n" ++
            "  scroller.scrollTop = 150;\n" ++
            "  return after.offsetTop === 200 && after.getBoundingClientRect().top !== beforeRect;\n" ++
            "})()",
        );
    }
    recordCase(res, "offset-geometry", ok);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runAbsposEscapesOverflowClip(&client, res);
    runAncestorDirLangRestyle(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runAttributesLiveNamedNodeMap(&client, res);
    runCheckVisibility(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runCssSupportsCondition(&client, res);
    runCssomInsertRuleCascade(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runDomRect(&client, res);
    runOffsetGeometry(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 40 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
