import { CdpClient, checkCase, decodePng, shouldRunCase } from "./batch41_helpers";

fn parseFourInts(s: []const u8): ([4]i32)? {
    let out: [4]i32 = [ 0, 0, 0, 0 ];
    let it = std.mem.splitScalar(u8, s, ',');
    let idx: usize = 0;
    while (part := it.next()) {
        if (idx >= 4) break;
        out[idx] = std.fmt.parseInt(i32, part, 10) catch return null;
        idx += 1;
    }
    if (idx != 4) return null;
    return out;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_inline_metrics_regressions] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const suite = "e2e_inline_metrics_regressions";

    const c1 = "excludes an abs-pos child's glyphs from its inline ancestor's rect";
    if (shouldRunCase(case_filter, c1)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  #root { position: relative; width: 400px; font-size: 16px; line-height: 20px }" ++
            "  #abs { position: absolute; left: 0; top: 0; font-size: 40px; line-height: 40px }" ++
            "</style>" ++
            "<div id=\"root\"><label id=\"label\">Hi<span id=\"abs\">wide wide wide</span></label></div>";
        const ok = client.loadLayoutPage(html) && client.evalTrue(
            "(() => {" ++
            "  const l = document.getElementById('label').getBoundingClientRect();" ++
            "  const c = document.getElementById('abs').getBoundingClientRect();" ++
            "  return l.width > 0 && l.width < c.width && l.height < c.height && c.width > 0 && c.height > 0;" ++
            "})()",
        );
        checkCase(suite, *passed, *failed, c1, ok);
    }

    const c2a = "reports 0x0 for a label holding only an sr-only absolute child";
    if (shouldRunCase(case_filter, c2a)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  #pad { height: 40px }" ++
            "  #root { position: relative; width: 200px; font-size: 16px; line-height: 19.2px }" ++
            "  #abs {" ++
            "    position: absolute; width: 1px; height: 1px;" ++
            "    overflow: hidden; clip: rect(0 0 0 0); white-space: nowrap;" ++
            "  }" ++
            "</style>" ++
            "<div id=\"pad\"></div><div id=\"root\"><label id=\"label\"><span id=\"abs\">Download</span></label></div>";
        const ok = client.loadLayoutPage(html) && client.evalTrue(
            "(() => {" ++
            "  const l = document.getElementById('label').getBoundingClientRect();" ++
            "  const c = document.getElementById('abs').getBoundingClientRect();" ++
            "  return l.width === 0 && l.height === 0 && Math.round(c.width) === 1 && Math.round(c.height) === 1;" ++
            "})()",
        );
        checkCase(suite, *passed, *failed, c2a, ok);
    }

    const c2b = "reports 0x0 for a label holding only an sr-only fixed child";
    if (shouldRunCase(case_filter, c2b)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  #pad { height: 40px }" ++
            "  #root { position: relative; width: 200px; font-size: 16px; line-height: 19.2px }" ++
            "  #abs {" ++
            "    position: fixed; width: 1px; height: 1px;" ++
            "    overflow: hidden; clip: rect(0 0 0 0); white-space: nowrap;" ++
            "  }" ++
            "</style>" ++
            "<div id=\"pad\"></div><div id=\"root\"><label id=\"label\"><span id=\"abs\">Download</span></label></div>";
        const ok = client.loadLayoutPage(html) && client.evalTrue(
            "(() => {" ++
            "  const l = document.getElementById('label').getBoundingClientRect();" ++
            "  const c = document.getElementById('abs').getBoundingClientRect();" ++
            "  return l.width === 0 && l.height === 0 && Math.round(c.width) === 1 && Math.round(c.height) === 1;" ++
            "})()",
        );
        checkCase(suite, *passed, *failed, c2b, ok);
    }

    const c3 = "excludes a nested abs-pos ancestor but still measures its inner child";
    if (shouldRunCase(case_filter, c3)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  #root { position: relative; width: 400px; font-size: 16px; line-height: 20px }" ++
            "  #abs { position: absolute; left: 0; top: 0; font-size: 40px }" ++
            "</style>" ++
            "<div id=\"root\"><label id=\"label\">Hi<span id=\"abs\"><span id=\"inner\">wide wide wide</span></span></label></div>";
        const ok = client.loadLayoutPage(html) && client.evalTrue(
            "(() => {" ++
            "  const l = document.getElementById('label').getBoundingClientRect();" ++
            "  const c = document.getElementById('inner').getBoundingClientRect();" ++
            "  return l.width > 0 && l.width < c.width && l.height < c.height && c.width > 0 && c.height > 0;" ++
            "})()",
        );
        checkCase(suite, *passed, *failed, c3, ok);
    }

    const c4 = "keeps nonzero dimensions for a label holding an in-flow control";
    if (shouldRunCase(case_filter, c4)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  #root { width: 200px; font-size: 16px; line-height: 19.2px }" ++
            "</style>" ++
            "<div id=\"root\"><label id=\"label\"><span id=\"inflow\">Download</span></label></div>";
        const ok = client.loadLayoutPage(html) && client.evalTrue(
            "(() => {" ++
            "  const l = document.getElementById('label').getBoundingClientRect();" ++
            "  const c = document.getElementById('inflow').getBoundingClientRect();" ++
            "  return l.width > 0 && l.height > 0 && c.width > 0 && c.height > 0;" ++
            "})()",
        );
        checkCase(suite, *passed, *failed, c4, ok);
    }

    const c5 = "measures inline wrappers whose only content is an atomic inline";
    if (shouldRunCase(case_filter, c5)) {
        const html =
            "<!doctype html>" ++
            "<style>html, body { margin: 0 }</style>" ++
            "<a id=\"image-link\" href=\"#\"><img width=\"50\" height=\"50\"></a>" ++
            "<span id=\"button-wrapper\"><button>Go</button></span>" ++
            "<label id=\"input-wrapper\"><input></label>";
        const ok = client.loadLayoutPage(html) && client.evalTrue(
            "(() => {" ++
            "  return ['image-link', 'button-wrapper', 'input-wrapper'].every((id) => {" ++
            "    const r = document.getElementById(id).getBoundingClientRect();" ++
            "    return r.width > 0 && r.height > 0;" ++
            "  });" ++
            "})()",
        );
        checkCase(suite, *passed, *failed, c5, ok);
    }

    const c6 = "collapses a wrapper whose only inline content is out-of-flow";
    if (shouldRunCase(case_filter, c6)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  #root { width: 200px; font-size: 16px; line-height: 19.2px }" ++
            "  #abs { position: absolute }" ++
            "  #after { height: 1px; background: #f00 }" ++
            "</style>" ++
            "<div id=\"root\"><label><span id=\"abs\">Download</span></label></div><div id=\"after\"></div>";
        const ok = client.loadLayoutPage(html) && client.evalTrue(
            "(() => {" ++
            "  const root = document.getElementById('root').getBoundingClientRect();" ++
            "  const after = document.getElementById('after').getBoundingClientRect();" ++
            "  return Math.round(root.height) === 0 && Math.round(after.y) === 0;" ++
            "})()",
        );
        checkCase(suite, *passed, *failed, c6, ok);
    }

    const c7 = "keeps the line box when the same wrapper's child is in flow";
    if (shouldRunCase(case_filter, c7)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  #root { width: 200px; font-size: 16px; line-height: 19.2px }" ++
            "  #after { height: 1px; background: #f00 }" ++
            "</style>" ++
            "<div id=\"root\"><label><span id=\"inflow\">Download</span></label></div><div id=\"after\"></div>";
        const ok = client.loadLayoutPage(html) && client.evalTrue(
            "(() => {" ++
            "  const root = document.getElementById('root').getBoundingClientRect();" ++
            "  const after = document.getElementById('after').getBoundingClientRect();" ++
            "  return Math.round(root.height) === 19 && Math.round(after.y) === 19;" ++
            "})()",
        );
        checkCase(suite, *passed, *failed, c7, ok);
    }

    const c8 = "keeps the static position of the abs-pos child of a collapsed wrapper";
    if (shouldRunCase(case_filter, c8)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  #pad { height: 7px }" ++
            "  #root { position: relative; width: 200px; font-size: 16px; line-height: 19.2px }" ++
            "  #abs { position: absolute; width: 30px; height: 12px; background: #f00 }" ++
            "</style>" ++
            "<div id=\"pad\"></div><div id=\"root\"><label><span id=\"abs\"></span></label></div>";
        const ok = client.loadLayoutPage(html) && client.evalTrue(
            "(() => {" ++
            "  const root = document.getElementById('root').getBoundingClientRect();" ++
            "  const abs = document.getElementById('abs').getBoundingClientRect();" ++
            "  return Math.round(root.y) === 7 && Math.round(root.height) === 0" ++
            "    && Math.round(abs.x) === 0 && Math.round(abs.y) === 7" ++
            "    && Math.round(abs.width) === 30 && Math.round(abs.height) === 12;" ++
            "})()",
        );
        checkCase(suite, *passed, *failed, c8, ok);
    }

    const c9 = "does not carry a phantom line into the blocks after a collapsed wrapper";
    if (shouldRunCase(case_filter, c9)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  div { width: 200px; font-size: 16px; line-height: 20px }" ++
            "  #abs { position: absolute }" ++
            "</style>" ++
            "<div id=\"first\">first</div><div id=\"mid\"><label><span id=\"abs\">Download</span></label></div><div id=\"last\">last</div>";
        const ok = client.loadLayoutPage(html) && client.evalTrue(
            "(() => {" ++
            "  const y = (id) => Math.round(document.getElementById(id).getBoundingClientRect().y);" ++
            "  const mid = document.getElementById('mid').getBoundingClientRect();" ++
            "  return y('first') === 0 && y('mid') === 20 && Math.round(mid.height) === 0 && y('last') === 20 && y('abs') === 20;" ++
            "})()",
        );
        checkCase(suite, *passed, *failed, c9, ok);
    }

    const c10 = "still generates a line box for a forced break before an abs-pos child";
    if (shouldRunCase(case_filter, c10)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  #root { width: 200px; font-size: 16px; line-height: 20px }" ++
            "  #abs { position: absolute }" ++
            "</style>" ++
            "<div id=\"root\">text<br><br><span id=\"abs\">Download</span></div>";
        const ok = client.loadLayoutPage(html) && client.evalTrue(
            "Math.round(document.getElementById('root').getBoundingClientRect().height) === 40",
        );
        checkCase(suite, *passed, *failed, c10, ok);
    }

    const c11 = "keeps the line box of an out-of-flow line that ends in a forced break";
    if (shouldRunCase(case_filter, c11)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  div { width: 200px; font-size: 16px; line-height: 20px }" ++
            "  .abs { position: absolute }" ++
            "</style>" ++
            "<div id=\"mid\">text<br><span class=\"abs\">Download</span><br>x</div>" ++
            "<div id=\"first\"><span class=\"abs\">Download</span><br>x</div>";
        const ok = client.loadLayoutPage(html) && client.evalTrue(
            "Math.round(document.getElementById('mid').getBoundingClientRect().height) === 60 && " ++
            "Math.round(document.getElementById('first').getBoundingClientRect().height) === 40",
        );
        checkCase(suite, *passed, *failed, c11, ok);
    }

    const c12 = "includes the parent font strut in an inline line box";
    if (shouldRunCase(case_filter, c12)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  #root { width: 200px; font-size: 16px; line-height: 19.2px }" ++
            "  #root > a { font-size: 14px }" ++
            "  #after { height: 1px; background: #f00 }" ++
            "</style>" ++
            "<div id=\"root\"><a href=\"#\">Text</a></div><div id=\"after\"></div>";
        const ok = client.loadLayoutPage(html) && client.evalTrue(
            "(() => {" ++
            "  const rh = Math.round(document.getElementById('root').getBoundingClientRect().height);" ++
            "  const ay = Math.round(document.getElementById('after').getBoundingClientRect().y);" ++
            "  return rh === 19 && ay === rh;" ++
            "})()",
        );
        checkCase(suite, *passed, *failed, c12, ok);
    }

    const c13 = "keeps a fractional line-height unrounded across lines";
    if (shouldRunCase(case_filter, c13)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  #root { width: 200px; font-size: 16px; line-height: 1.2 }" ++
            "  #after { height: 1px; background: #f00 }" ++
            "</style>" ++
            "<div id=\"root\">Line one<br>Line two<br>Line three<br>Line four<br>Line five<br>Line six<br>Line seven<br>Line eight<br>Line nine<br>Line ten</div><div id=\"after\"></div>";
        const ok = client.loadLayoutPage(html) && client.evalTrue(
            "(() => {" ++
            "  const rh = Math.round(document.getElementById('root').getBoundingClientRect().height);" ++
            "  const ay = Math.round(document.getElementById('after').getBoundingClientRect().y);" ++
            "  return rh === 192 && ay === rh;" ++
            "})()",
        );
        checkCase(suite, *passed, *failed, c13, ok);
    }

    const c14 = "shifts wrapped box-only lines down by the parent-font strut";
    if (shouldRunCase(case_filter, c14)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  #root { width: 40px; font-size: 16px; line-height: normal }" ++
            "  #root > span { display: inline-block; width: 30px; height: 20px }" ++
            "  #after { height: 1px; background: #f00 }" ++
            "</style>" ++
            "<div id=\"root\"><span></span><span></span></div><div id=\"after\"></div>";
        const ok = client.loadLayoutPage(html) && client.evalTrue(
            "(() => {" ++
            "  const rh = Math.round(document.getElementById('root').getBoundingClientRect().height);" ++
            "  const [b1, b2] = Array.from(document.querySelectorAll('#root > span'));" ++
            "  if (!b1 || !b2) return false;" ++
            "  const b1y = Math.round(b1.getBoundingClientRect().y);" ++
            "  const b2y = Math.round(b2.getBoundingClientRect().y);" ++
            "  const ay = Math.round(document.getElementById('after').getBoundingClientRect().y);" ++
            "  return rh === 50 && b2y > b1y + 20 && ay === rh;" ++
            "})()",
        );
        checkCase(suite, *passed, *failed, c14, ok);
    }

    const c15 = "keeps an abs-pos inline child on its wrapped line, not the container top";
    if (shouldRunCase(case_filter, c15)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  #root { width: 40px; font-size: 16px; line-height: normal; position: relative }" ++
            "  #root > span { display: inline-block; width: 30px; height: 20px }" ++
            "  #abs { position: absolute; display: inline-block; width: 10px; height: 10px }" ++
            "</style>" ++
            "<div id=\"root\"><span></span><span></span><span id=\"abs\"></span></div>";
        const ok = client.loadLayoutPage(html) && client.evalTrue(
            "(() => {" ++
            "  const rh = Math.round(document.getElementById('root').getBoundingClientRect().height);" ++
            "  const [, span2] = Array.from(document.querySelectorAll('#root > span'));" ++
            "  if (!span2) return false;" ++
            "  const s2y = Math.round(span2.getBoundingClientRect().y);" ++
            "  const ay = Math.round(document.getElementById('abs').getBoundingClientRect().y);" ++
            "  return rh === 50 && ay === s2y && ay === 25;" ++
            "})()",
        );
        checkCase(suite, *passed, *failed, c15, ok);
    }

    const c16 = "positions an inset abs-pos child against a bordered inline root's padding box";
    if (shouldRunCase(case_filter, c16)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  #root { position: relative; border: 10px solid; width: 200px }" ++
            "  #abs { position: absolute; right: 0; top: 0; width: 20px; height: 20px }" ++
            "</style>" ++
            "<div id=\"root\"><span id=\"abs\"></span>text</div>";
        const ok = client.loadLayoutPage(html) && client.evalTrue(
            "(() => {" ++
            "  const r = document.getElementById('abs').getBoundingClientRect();" ++
            "  return Math.round(r.x) === 190 && Math.round(r.y) === 10;" ++
            "})()",
        );
        checkCase(suite, *passed, *failed, c16, ok);
    }

    const c17 = "includes the parent font strut around an inline block";
    if (shouldRunCase(case_filter, c17)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  #root { width: 300px; font-size: 16px; line-height: 25.6px }" ++
            "  #link { display: inline-block; padding: 8px }" ++
            "  #box { display: inline-block; width: 36px; height: 36px }" ++
            "  #after { height: 1px; background: #f00 }" ++
            "</style>" ++
            "<div id=\"root\"><a id=\"link\" href=\"#\"><span id=\"box\"></span></a></div><div id=\"after\"></div>";
        const ok = client.loadLayoutPage(html) && client.evalTrue(
            "(() => {" ++
            "  const rh = Math.round(document.getElementById('root').getBoundingClientRect().height);" ++
            "  const lh = Math.round(document.getElementById('link').getBoundingClientRect().height);" ++
            "  const ay = Math.round(document.getElementById('after').getBoundingClientRect().y);" ++
            "  return lh > 52 && ay === rh;" ++
            "})()",
        );
        checkCase(suite, *passed, *failed, c17, ok);
    }

    const c18 = "aligns a short inline box to the parent font strut";
    if (shouldRunCase(case_filter, c18)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  #root { width: 200px; font-size: 16px; line-height: normal }" ++
            "  #icon { display: inline-block; width: 10px; height: 10px; background: #f00 }" ++
            "</style>" ++
            "<div id=\"root\"><span id=\"icon\"></span></div>";
        const ok = client.loadLayoutPage(html) && client.evalTrue(
            "(() => {" ++
            "  const root = document.getElementById('root').getBoundingClientRect();" ++
            "  const icon = document.getElementById('icon').getBoundingClientRect();" ++
            "  return icon.y > root.y && icon.bottom <= root.bottom;" ++
            "})()",
        );
        checkCase(suite, *passed, *failed, c18, ok);
    }

    const c19 = "preserves a block line-height around an inline SVG";
    if (shouldRunCase(case_filter, c19)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  #root { width: 200px; line-height: 60px }" ++
            "  #item { float: left }" ++
            "  svg { width: 16px; height: 13px }" ++
            "</style>" ++
            "<div id=\"root\"><div id=\"item\"><a href=\"#\"><svg id=\"icon\" viewBox=\"0 0 16 13\"><path d=\"M0 0h16v13H0z\" /></svg></a></div></div>";
        const ok = client.loadLayoutPage(html) && client.evalTrue(
            "(() => {" ++
            "  const item = document.getElementById('item').getBoundingClientRect();" ++
            "  const icon = document.getElementById('icon').getBoundingClientRect();" ++
            "  const ix = Math.round(icon.x), iy = Math.round(icon.y), iw = Math.round(icon.width), ih = Math.round(icon.height);" ++
            "  return Math.round(item.x) === 0 && Math.round(item.y) === 0 && Math.round(item.width) === 16 && Math.round(item.height) === 60" ++
            "    && ix === 0 && iy >= 22 && iy <= 23 && iw === 16 && ih === 13;" ++
            "})()",
        );
        checkCase(suite, *passed, *failed, c19, ok);
    }

    const c20 = "preserves the parent line-height around a replaced inline box";
    if (shouldRunCase(case_filter, c20)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  #root { width: 200px; line-height: 60px }" ++
            "  canvas { width: 10px; height: 10px }" ++
            "</style>" ++
            "<div id=\"root\"><canvas id=\"canvas\" width=\"10\" height=\"10\"></canvas></div>";
        const ok = client.loadLayoutPage(html) && client.evalTrue(
            "(() => {" ++
            "  const rh = Math.round(document.getElementById('root').getBoundingClientRect().height);" ++
            "  const c = document.getElementById('canvas').getBoundingClientRect();" ++
            "  return rh === 60 && c.y >= 0 && c.bottom <= rh;" ++
            "})()",
        );
        checkCase(suite, *passed, *failed, c20, ok);
    }

    const c21 = "uses the natural font line-height around a replaced inline box";
    if (shouldRunCase(case_filter, c21)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  .root { width: 200px; font: 100px/normal serif }" ++
            "  canvas { width: 10px; height: 10px }" ++
            "</style>" ++
            "<div id=\"text\" class=\"root\">x</div>" ++
            "<div id=\"replaced\" class=\"root\"><canvas width=\"10\" height=\"10\"></canvas></div>";
        const ok = client.loadLayoutPage(html) && client.evalTrue(
            "document.fonts.ready.then(() => {" ++
            "  const h0 = Math.round(document.getElementById('text').getBoundingClientRect().height);" ++
            "  const h1 = Math.round(document.getElementById('replaced').getBoundingClientRect().height);" ++
            "  return h1 === h0;" ++
            "})",
        );
        checkCase(suite, *passed, *failed, c21, ok);
    }

    const c22 = "keeps the parent strut on a mixed text and box-only line";
    if (shouldRunCase(case_filter, c22)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  #root { width: 40px; font-size: 16px; line-height: normal }" ++
            "  #root > span { display: inline-block; width: 30px; height: 20px }" ++
            "</style>" ++
            "<div id=\"root\">text<br><span id=\"box\"></span></div>";
        const ok = client.loadLayoutPage(html) && client.evalTrue(
            "(() => {" ++
            "  const rh = Math.round(document.getElementById('root').getBoundingClientRect().height);" ++
            "  const by = Math.round(document.getElementById('box').getBoundingClientRect().y);" ++
            "  return rh === 47 && by === 22;" ++
            "})()",
        );
        checkCase(suite, *passed, *failed, c22, ok);
    }

    const c23 = "does not expand an explicit compact line height to natural metrics";
    if (shouldRunCase(case_filter, c23)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  #root { width: 200px; font-size: 16px; line-height: 0 }" ++
            "  #root > span { display: inline-block; width: 10px; height: 10px }" ++
            "</style>" ++
            "<div id=\"root\"><span></span></div>";
        const ok = client.loadLayoutPage(html) && client.evalTrue(
            "Math.round(document.getElementById('root').getBoundingClientRect().height) === 10",
        );
        checkCase(suite, *passed, *failed, c23, ok);
    }

    const c24a = "keeps a short mixed inline block on the parent strut";
    if (shouldRunCase(case_filter, c24a)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  #root { width: 40px; font-size: 16px; line-height: normal }" ++
            "  #root > span { display: inline-block; width: 10px; height: 10px }" ++
            "</style>" ++
            "<div id=\"root\">text<br><span id=\"box\"></span></div>";
        const ok = client.loadLayoutPage(html) && client.evalTrue(
            "(() => {" ++
            "  const rh = Math.round(document.getElementById('root').getBoundingClientRect().height);" ++
            "  const by = Math.round(document.getElementById('box').getBoundingClientRect().y);" ++
            "  return rh === 44 && by === 29;" ++
            "})()",
        );
        checkCase(suite, *passed, *failed, c24a, ok);
    }

    const c24b = "keeps a short mixed replaced box on the parent strut";
    if (shouldRunCase(case_filter, c24b)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  #root { width: 40px; font-size: 16px; line-height: normal }" ++
            "  canvas { width: 10px; height: 10px }" ++
            "</style>" ++
            "<div id=\"root\">text<br><canvas id=\"box\" width=\"10\" height=\"10\"></canvas></div>";
        const ok = client.loadLayoutPage(html) && client.evalTrue(
            "(() => {" ++
            "  const rh = Math.round(document.getElementById('root').getBoundingClientRect().height);" ++
            "  const by = Math.round(document.getElementById('box').getBoundingClientRect().y);" ++
            "  return rh === 44 && by === 29;" ++
            "})()",
        );
        checkCase(suite, *passed, *failed, c24b, ok);
    }

    const c25a = "preserves an explicit line-height on a mixed inline block line";
    if (shouldRunCase(case_filter, c25a)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  #root { width: 40px; font-size: 16px; line-height: 60px }" ++
            "  #root > span { display: inline-block; width: 10px; height: 10px }" ++
            "</style>" ++
            "<div id=\"root\">text<br><span id=\"box\"></span></div>";
        const ok = client.loadLayoutPage(html) && client.evalTrue(
            "(() => {" ++
            "  const rh = Math.round(document.getElementById('root').getBoundingClientRect().height);" ++
            "  const by = Math.round(document.getElementById('box').getBoundingClientRect().y);" ++
            "  return rh === 120 && by === 86;" ++
            "})()",
        );
        checkCase(suite, *passed, *failed, c25a, ok);
    }

    const c25b = "preserves an explicit line-height on a mixed replaced box line";
    if (shouldRunCase(case_filter, c25b)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  #root { width: 40px; font-size: 16px; line-height: 60px }" ++
            "  canvas { width: 10px; height: 10px }" ++
            "</style>" ++
            "<div id=\"root\">text<br><canvas id=\"box\" width=\"10\" height=\"10\"></canvas></div>";
        const ok = client.loadLayoutPage(html) && client.evalTrue(
            "(() => {" ++
            "  const rh = Math.round(document.getElementById('root').getBoundingClientRect().height);" ++
            "  const by = Math.round(document.getElementById('box').getBoundingClientRect().y);" ++
            "  return rh === 120 && by === 86;" ++
            "})()",
        );
        checkCase(suite, *passed, *failed, c25b, ok);
    }

    const c26 = "keeps accumulated strut offsets between mixed box-only lines";
    if (shouldRunCase(case_filter, c26)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  #root { width: 40px; font-size: 16px; line-height: 60px }" ++
            "  #root > span { display: inline-block; width: 10px; height: 10px }" ++
            "</style>" ++
            "<div id=\"root\">text<br><span id=\"first\"></span><br><span id=\"second\"></span></div>";
        const ok = client.loadLayoutPage(html) && client.evalTrue(
            "(() => {" ++
            "  const rh = Math.round(document.getElementById('root').getBoundingClientRect().height);" ++
            "  const fy = Math.round(document.getElementById('first').getBoundingClientRect().y);" ++
            "  const sy = Math.round(document.getElementById('second').getBoundingClientRect().y);" ++
            "  return rh === 180 && fy === 86 && sy === 146;" ++
            "})()",
        );
        checkCase(suite, *passed, *failed, c26, ok);
    }

    const c27 = "rounds natural font metrics so a normal line-height keeps Chrome's baseline";
    if (shouldRunCase(case_filter, c27)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  #text, #ref { font-size: 16px; line-height: normal }" ++
            "  #ref { line-height: 22px }" ++
            "</style>" ++
            "<div id=\"text\"><span id=\"a\">Text</span></div>" ++
            "<div id=\"ref\"><span id=\"b\">Text</span></div>";
        const ok = client.loadLayoutPage(html) && client.evalTrue(
            "(() => {" ++
            "  const r = (id) => document.getElementById(id).getBoundingClientRect();" ++
            "  const textHeight = r('text').height;" ++
            "  const spanOffset = r('a').y - r('text').y;" ++
            "  const refSpanOffset = r('b').y - r('ref').y;" ++
            "  return textHeight === 22 && Math.abs(spanOffset - refSpanOffset) < 0.0005;" ++
            "})()",
        );
        checkCase(suite, *passed, *failed, c27, ok);
    }

    const c28 = "paints an outside list marker on the first line's baseline";
    if (shouldRunCase(case_filter, c28)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  ol, ul { font-size: 16px; line-height: normal }" ++
            "</style>" ++
            "<ol id=\"block\"><li>Two<div></div></ol>" ++
            "<ol id=\"inline\"><li>Two</ol>";
        let ok = client.loadLayoutPage(html);
        if (ok) {
            if (png_bytes := client.captureScreenshotPng(alloc)) {
                defer alloc.free(png_bytes);
                if (png := decodePng(alloc, png_bytes)) {
                    let dec_buf = png;
                    defer dec_buf.deinit(alloc);
                    let str_buf: [128]u8 = undefined;
                    if (coords_str := client.evalString(
                        "(() => {" ++
                        "  const r = (id) => document.getElementById(id).getBoundingClientRect();" ++
                        "  const b = r('block'), i = r('inline');" ++
                        "  return [Math.round(b.y), Math.round(b.bottom), Math.round(i.y), Math.round(i.bottom)].join(',');" ++
                        "})()",
                        &str_buf,
                    )) {
                        if (coords := parseFourInts(coords_str)) {
                            const block_ink = dec_buf.firstInk(coords[0], coords[1]);
                            const inline_ink = dec_buf.firstInk(coords[2], coords[3]);
                            ok = block_ink > 0 && block_ink == inline_ink;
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
        }
        checkCase(suite, *passed, *failed, c28, ok);
    }

    const c29 = "gives a line holding only an abs-pos placeholder zero height";
    if (shouldRunCase(case_filter, c29)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  #root { position: relative; width: 100px; font-size: 16px; line-height: normal }" ++
            "  #abs { position: absolute; width: 10px; height: 10px }" ++
            "  #zero { width: 100px; line-height: 0; position: relative }" ++
            "  #after { height: 1px }" ++
            "</style>" ++
            "<div id=\"root\"><span><span id=\"abs\"></span></span></div>" ++
            "<div id=\"zero\"><span><div id=\"abs2\" style=\"position: absolute; width: 10px; height: 10px\"></div></span></div>" ++
            "<div id=\"after\"></div>";
        const ok = client.loadLayoutPage(html) && client.evalTrue(
            "(() => {" ++
            "  const r = (id) => document.getElementById(id).getBoundingClientRect();" ++
            "  return r('root').height === 0 && r('zero').height === 0 && r('abs2').y === 0 && r('after').y === 0;" ++
            "})()",
        );
        checkCase(suite, *passed, *failed, c29, ok);
    }

    const c30 = "does not push vertical-align: top boxes below the strut descent";
    if (shouldRunCase(case_filter, c30)) {
        const html =
            "<!doctype html>" ++
            "<style>" ++
            "  html, body { margin: 0 }" ++
            "  #root { width: 100px; font-size: 16px; line-height: normal }" ++
            "  #root > span { display: inline-block; width: 40px; height: 40px; vertical-align: top }" ++
            "</style>" ++
            "<div id=\"root\"><span></span><span></span></div>";
        const ok = client.loadLayoutPage(html) && client.evalTrue(
            "(() => {" ++
            "  const root = document.getElementById('root').getBoundingClientRect();" ++
            "  const [a, b] = Array.from(document.querySelectorAll('#root > span')).map((el) => el.getBoundingClientRect());" ++
            "  if (!a || !b) return false;" ++
            "  return root.height === 40 && a.y === 0 && b.y === 0;" ++
            "})()",
        );
        checkCase(suite, *passed, *failed, c30, ok);
    }

    std.debug.print("[{s}] Summary: passed={d}, failed={d}\n", .{ suite, passed, failed });
    return failed == 0;
}
