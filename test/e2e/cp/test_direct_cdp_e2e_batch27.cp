// test/e2e/cp/test_direct_cdp_e2e_batch27.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 27 (4-thread concurrent, 32MB stack)
// Covers 8 pure DOM/JS/Layout/CDP suites:
//   1. computed-style-cache.e2e.test.ts
//   2. computed-style-reads.e2e.test.ts
//   3. computed-style-used-values.e2e.test.ts
//   4. computed-transform-matrix.e2e.test.ts
//   5. computed-custom-property.e2e.test.ts
//   6. style-declaration-object-members.e2e.test.ts
//   7. constraint-validity.e2e.test.ts
//   8. collection-named-shadowing.e2e.test.ts

import { DirectCdpClient } from "./direct_cdp.cp";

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

fn extractJsonUint(json: []const u8, key: []const u8): (u64)? {
    let pat_buf: [128]u8 = undefined;
    const pat = std.fmt.bufPrint(&pat_buf, "\"{s}\":", .{key}) catch return null;
    const pos = std.mem.indexOf(u8, json, pat) orelse return null;
    let i = pos + pat.len;
    while (i < json.len && (json[i] == ' ' || json[i] == '\t')) : (i += 1) {}
    const start = i;
    while (i < json.len && json[i] >= '0' && json[i] <= '9') : (i += 1) {}
    if (i == start) return null;
    return std.fmt.parseInt(u64, json[start..i], 10) catch null;
}

fn getPaintPrepares(client: *DirectCdpClient): (u64)? {
    const res = client.send("Kitesurf.getMemoryStats", "{}") catch return null;
    defer client.alloc.free(res);
    return extractJsonUint(res, "prepares");
}

// 1. computed-style-cache.e2e.test.ts
fn runComputedStyleCache(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<style>" ++
        "  #t { width: 10px; color: rgb(1, 2, 3); }" ++
        "  #t::before { content: \"x\"; width: 90px; color: rgb(9, 9, 9); }" ++
        "  #t.go { width: 70px; }" ++
        "</style>" ++
        "<div id=\"t\">x</div>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const t = document.getElementById('t');" ++
            "  if (!t) return false;" ++
            "  const before = getComputedStyle(t).width;" ++
            "  t.style.width = '50px';" ++
            "  const afterInline = getComputedStyle(t).width;" ++
            "  t.style.width = '60px';" ++
            "  const afterSecond = getComputedStyle(t).width;" ++
            "  const colorAfterWrites = getComputedStyle(t).color;" ++
            "  t.style.width = '';" ++
            "  const elemWidth = getComputedStyle(t).width;" ++
            "  const pseudoWidth = getComputedStyle(t, '::before').width;" ++
            "  const elemWidthAgain = getComputedStyle(t).width;" ++
            "  const pseudoColor = getComputedStyle(t, '::before').color;" ++
            "  return before === '10px' &&" ++
            "    afterInline === '50px' &&" ++
            "    afterSecond === '60px' &&" ++
            "    colorAfterWrites === 'rgb(1, 2, 3)' &&" ++
            "    elemWidth === '10px' &&" ++
            "    pseudoWidth === '90px' &&" ++
            "    elemWidthAgain === '10px' &&" ++
            "    pseudoColor === 'rgb(9, 9, 9)';" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {" ++
            "  const t = document.getElementById('t');" ++
            "  if (!t) return false;" ++
            "  const seed = getComputedStyle(t).width;" ++
            "  t.classList.add('go');" ++
            "  await new Promise((resolve) => setTimeout(resolve, 0));" ++
            "  return seed === '10px' && getComputedStyle(t).width === '70px';" ++
            "})()",
        );
    }
    recordCase(res, "computed-style-cache", ok);
}

// 2. computed-style-reads.e2e.test.ts
fn runComputedStyleReads(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<div id=ed contenteditable><p id=p>abcdef</p></div>");
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  return typeof getComputedStyle(document.getElementById('p')).display === 'string';" ++
            "})()",
        );
    }
    let before_prepares: u64 = 0;
    if (ok) {
        if (p0 := getPaintPrepares(client)) {
            before_prepares = p0;
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const p = document.getElementById('p');" ++
            "  const text = p.firstChild;" ++
            "  let out = '';" ++
            "  for (let i = 0; i < 20; i++) {" ++
            "    getSelection().collapse(text, i % 6);" ++
            "    out = getComputedStyle(p).display;" ++
            "  }" ++
            "  return out === 'block';" ++
            "})()",
        );
    }
    if (ok) {
        if (p1 := getPaintPrepares(client)) {
            ok = p1 == before_prepares;
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = client.setContent(
            "<style>" ++
            "  #flex { display: flex; width: 400px; color: rgb(10, 20, 30) }" ++
            "  #item { width: 50%; margin: 5% auto; padding: 2%; border: 1px solid currentcolor; text-decoration: underline }" ++
            "  #sticky { position: sticky; top: 10px; transform-origin: 20% 30% }" ++
            "  #hidden { display: none }" ++
            "  #grid { display: grid; grid-template-columns: 1fr 2fr; width: 300px }" ++
            "</style>" ++
            "<div id=flex><span id=item>item</span><div id=sticky>sticky</div></div>" ++
            "<div id=hidden><b id=inner>x</b></div>" ++
            "<div id=grid><i>a</i><i>b</i></div>" ++
            "<p id=para style=\"white-space: pre-wrap; font-weight: 700\">text</p>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const out = [];" ++
            "  for (const id of ['flex', 'item', 'sticky', 'hidden', 'inner', 'grid', 'para']) {" ++
            "    const el = document.getElementById(id);" ++
            "    const full = getComputedStyle(el);" ++
            "    for (const name of Array.from(full)) {" ++
            "      const want = full.getPropertyValue(name);" ++
            "      const kebab = getComputedStyle(el).getPropertyValue(name);" ++
            "      const camelName = name.replace(/-([a-z])/g, (_, c) => c.toUpperCase());" ++
            "      const camel = Reflect.get(getComputedStyle(el), camelName);" ++
            "      if (kebab !== want) out.push(id + ' ' + name);" ++
            "      if (!name.startsWith('-') && camel !== want) out.push(id + ' ' + name + ' camel');" ++
            "    }" ++
            "  }" ++
            "  return out.length === 0;" ++
            "})()",
        );
    }
    recordCase(res, "computed-style-reads", ok);
}

// 3. computed-style-used-values.e2e.test.ts
fn runComputedStyleUsedValues(client: *DirectCdpClient, res: *SuiteResult) {
    // 3.1 percentage/calc margin and padding resolve to used px values
    let ok = client.setContent(
        "<div style=\"width:200px\">" ++
        "  <div id=\"target\" style=\"width:0px;font-size:40px;" ++
        "    margin-right:20%;padding-left:calc(10% + 40px)\"></div>" ++
        "</div>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const s = getComputedStyle(document.getElementById('target'));" ++
            "  return s.marginRight === '40px' && s.paddingLeft === '60px';" ++
            "})()",
        );
    }

    // 3.2 explicit length margin survives over-constrained box unchanged
    if (ok) {
        ok = client.setContent(
            "<div style=\"width:200px\">" ++
            "  <div id=\"target\" style=\"width:0px;margin-left:0px;margin-right:20px\"></div>" ++
            "</div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "getComputedStyle(document.getElementById('target')).marginRight === '20px'",
        );
    }

    // 3.3 width/height auto and min-content resolve to the used size
    if (ok) {
        ok = client.setContent(
            "<div style=\"width:200px\">" ++
            "  <div id=\"target\" style=\"width:0px;height:0px\">" ++
            "    <div id=\"child\" style=\"width:60px;height:80px\"></div>" ++
            "  </div>" ++
            "</div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const target = document.getElementById('target');" ++
            "  target.style.width = 'auto';" ++
            "  const inlineAuto = getComputedStyle(target).width;" ++
            "  target.style.width = 'min-content';" ++
            "  const minContent = getComputedStyle(target).width;" ++
            "  return inlineAuto === '200px' && minContent === '60px';" ++
            "})()",
        );
    }

    // 3.4 Typed OM keeps the computed width while CSSOM exposes its used value
    if (ok) {
        ok = client.setContent(
            "<div style=\"width:200px\"><div id=\"target\" style=\"width:25%\"></div></div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const target = document.getElementById('target');" ++
            "  const typed = target.computedStyleMap().get('width');" ++
            "  return getComputedStyle(target).width === '50px' &&" ++
            "    typed.value === 25 && typed.unit === 'percent';" ++
            "})()",
        );
    }

    // 3.5 used width respects border-box sizing and min/max constraints
    if (ok) {
        ok = client.setContent(
            "<div style=\"width:200px\">" ++
            "  <div id=\"border-box\" style=\"box-sizing:border-box;width:50%;padding:10px;border:5px solid\"></div>" ++
            "  <div id=\"clamped\" style=\"width:200px;max-width:100px\"></div>" ++
            "</div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "getComputedStyle(document.getElementById('border-box')).width === '100px' && " ++
            "getComputedStyle(document.getElementById('clamped')).width === '100px'",
        );
    }

    // 3.6 non-replaced inline properties do not read zeroed layout fields
    if (ok) {
        ok = client.setContent(
            "<div style=\"width:200px\"><span id=\"target\" style=\"width:50%;margin-left:10%\">x</span></div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const style = getComputedStyle(document.getElementById('target'));" ++
            "  return style.width === '50%' && style.marginLeft === '10%';" ++
            "})()",
        );
    }

    // 3.7 min-width/min-height auto resolves to 0px outside flex/grid
    if (ok) {
        ok = client.setContent("<div id=\"target\" style=\"min-width:auto;min-height:auto\"></div>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const s = getComputedStyle(document.getElementById('target'));" ++
            "  return s.minWidth === '0px' && s.minHeight === '0px';" ++
            "})()",
        );
    }

    // 3.8 sticky insets resolve against the correct per-axis scrollport
    if (ok) {
        ok = client.setContent(
            "<div style=\"overflow:hidden;width:200px;height:150px\">" ++
            "  <div style=\"overflow:hidden clip;width:120px;height:80px\">" ++
            "    <div id=\"target\" style=\"position:sticky;" ++
            "      inset:50% calc(20% + 5px) calc(20% + 5px) 60%\"></div>" ++
            "  </div>" ++
            "</div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const s = getComputedStyle(document.getElementById('target'));" ++
            "  return s.top === '75px' && s.right === '29px' &&" ++
            "    s.bottom === '35px' && s.left === '72px';" ++
            "})()",
        );
    }

    // 3.9 computed style resolves layout-backed length percentages
    if (ok) {
        ok = client.setContent(
            "<div id=\"container\" style=\"width: 400px\">" ++
            "  <div id=\"target\" style=\"margin-left: min(20px, 10%); width: calc(60% - 20px)\"></div>" ++
            "</div>" ++
            "<div style=\"width: 200px\">" ++
            "  <div id=\"auto-block\"></div>" ++
            "  <span id=\"inline\" style=\"width: calc(50% - 10px)\"></span>" ++
            "  <p><span id=\"inline-margin\" style=\"margin-left: 17px\">inline</span>" ++
            "  <span id=\"inline-block-margin\" style=\"display: inline-block; margin-left: 19px\">inline-block</span></p>" ++
            "  <p><img id=\"float-margin\" style=\"float: right; margin-left: 23px\">float text</p>" ++
            "</div>" ++
            "<div style=\"display: table\">" ++
            "  <div id=\"table-row\" style=\"display: table-row; margin-left: min(20px, 10%)\"></div>" ++
            "</div>" ++
            "<div id=\"border-box\" style=\"box-sizing: border-box; width: 100px; padding: 10px; border: 5px solid\"></div>" ++
            "<div id=\"subpixel\" style=\"width: 161.25px\"></div>" ++
            "<div id=\"constrained\" style=\"width: 200px; max-width: 100px\"></div>" ++
            "<div id=\"contents\" style=\"display: contents; width: auto\"></div>" ++
            "<div id=\"hidden\" style=\"display: none; margin-left: min(20px, 10%); width: calc(60% - 20px)\"></div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const container = document.getElementById('container');" ++
            "  const target = document.getElementById('target');" ++
            "  const autoBlock = document.getElementById('auto-block');" ++
            "  const inline = document.getElementById('inline');" ++
            "  const inlineMargin = document.getElementById('inline-margin');" ++
            "  const inlineBlockMargin = document.getElementById('inline-block-margin');" ++
            "  const floatMargin = document.getElementById('float-margin');" ++
            "  const tableRow = document.getElementById('table-row');" ++
            "  const borderBox = document.getElementById('border-box');" ++
            "  const subpixel = document.getElementById('subpixel');" ++
            "  const constrained = document.getElementById('constrained');" ++
            "  const contents = document.getElementById('contents');" ++
            "  const hidden = document.getElementById('hidden');" ++
            "  if (!container || !target || !autoBlock || !inline || !inlineMargin ||" ++
            "      !inlineBlockMargin || !floatMargin || !tableRow || !borderBox ||" ++
            "      !subpixel || !constrained || !contents || !hidden) return false;" ++
            "  const before = getComputedStyle(target);" ++
            "  const initML = before.marginLeft;" ++
            "  const initW = before.width;" ++
            "  container.style.width = '100px';" ++
            "  const after = getComputedStyle(target);" ++
            "  const afterML = after.marginLeft;" ++
            "  const afterW = after.width;" ++
            "  const hiddenStyle = getComputedStyle(hidden);" ++
            "  const autoStr = autoBlock.computedStyleMap().get('width').toString();" ++
            "  target.style.width = '25%';" ++
            "  const pctStr = target.computedStyleMap().get('width').toString();" ++
            "  return initML === '20px' && initW === '220px' &&" ++
            "    afterML === '10px' && afterW === '40px' &&" ++
            "    getComputedStyle(autoBlock).width === '200px' &&" ++
            "    getComputedStyle(inline).width === 'calc(50% - 10px)' &&" ++
            "    getComputedStyle(inlineMargin).marginLeft === '17px' &&" ++
            "    getComputedStyle(inlineBlockMargin).marginLeft === '19px' &&" ++
            "    getComputedStyle(floatMargin).marginLeft === '23px' &&" ++
            "    getComputedStyle(tableRow).marginLeft === 'min(20px, 10%)' &&" ++
            "    getComputedStyle(borderBox).width === '100px' &&" ++
            "    getComputedStyle(subpixel).width === '161.25px' &&" ++
            "    getComputedStyle(constrained).width === '100px' &&" ++
            "    getComputedStyle(contents).width === 'auto' &&" ++
            "    autoStr === 'auto' && pctStr === '25%' &&" ++
            "    hiddenStyle.marginLeft === 'min(20px, 10%)' &&" ++
            "    hiddenStyle.width === 'calc(60% - 20px)';" ++
            "})()",
        );
    }

    recordCase(res, "computed-style-used-values", ok);
}

// 4. computed-transform-matrix.e2e.test.ts
fn runComputedTransformMatrix(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<div id=host></div>");
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const cases = {" ++
            "    r30: 'rotate(30deg)'," ++
            "    r90: 'rotate(90deg)'," ++
            "    r180: 'rotate(180deg)'," ++
            "    r0: 'rotate(0deg)'," ++
            "    big: 'scale(1234567.5)'," ++
            "    pct: 'translateX(50%) translateY(10%)'," ++
            "    skew: 'skewX(10deg)'," ++
            "    td: 'translateZ(10px)'," ++
            "    rx: 'rotateX(45deg)'," ++
            "    rx360: 'rotateX(360deg)'," ++
            "    rx720: 'rotateX(720deg)'," ++
            "    axis360: 'rotate3d(1, 1, 0, 360deg)'," ++
            "    rx180: 'rotateX(180deg)'," ++
            "    none: 'none'," ++
            "    tiny: 'matrix(0.0000123456, 0, 0, 1, 0, 0)'," ++
            "    neg0: 'matrix(-0, 0, 0, 1, 0, 0)'" ++
            "  };" ++
            "  const want = {" ++
            "    r30: 'matrix(0.866025, 0.5, -0.5, 0.866025, 0, 0)'," ++
            "    r90: 'matrix(0, 1, -1, 0, 0, 0)'," ++
            "    r180: 'matrix(-1, 0, 0, -1, 0, 0)'," ++
            "    r0: 'matrix(1, 0, 0, 1, 0, 0)'," ++
            "    big: 'matrix(1.23457e+06, 0, 0, 1.23457e+06, 0, 0)'," ++
            "    pct: 'matrix(1, 0, 0, 1, 100, 10)'," ++
            "    skew: 'matrix(1, 0, 0.176327, 1, 0, 0)'," ++
            "    td: 'matrix3d(1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 10, 1)'," ++
            "    rx: 'matrix3d(1, 0, 0, 0, 0, 0.707107, 0.707107, 0, 0, -0.707107, 0.707107, 0, 0, 0, 0, 1)'," ++
            "    rx360: 'matrix(1, 0, 0, 1, 0, 0)'," ++
            "    rx720: 'matrix(1, 0, 0, 1, 0, 0)'," ++
            "    axis360: 'matrix(1, 0, 0, 1, 0, 0)'," ++
            "    rx180: 'matrix3d(1, 0, 0, 0, 0, -1, 0, 0, 0, 0, -1, 0, 0, 0, 0, 1)'," ++
            "    none: 'none'," ++
            "    tiny: 'matrix(1.23456e-05, 0, 0, 1, 0, 0)'," ++
            "    neg0: 'matrix(0, 0, 0, 1, 0, 0)'" ++
            "  };" ++
            "  for (const [key, transform] of Object.entries(cases)) {" ++
            "    const el = document.createElement('div');" ++
            "    el.style.cssText = 'width:200px;height:100px;transform:' + transform;" ++
            "    document.body.appendChild(el);" ++
            "    const got = getComputedStyle(el).transform;" ++
            "    el.remove();" ++
            "    if (got !== want[key]) return false;" ++
            "  }" ++
            "  const hidden = document.createElement('div');" ++
            "  hidden.style.cssText = 'display:none;transform:translateX(50%) rotate(30deg)';" ++
            "  document.body.appendChild(hidden);" ++
            "  return getComputedStyle(hidden).transform === 'none';" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.setContent("<div id=t>x</div>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const el = document.getElementById('t');" ++
            "  if (!el) return false;" ++
            "  const a = el.animate({" ++
            "    color: ['#205080', '#d0a040']," ++
            "    transform: ['rotate(0deg)', 'rotate(143deg)']," ++
            "    easing: 'cubic-bezier(0.3,0.15,0.55,0.85)'" ++
            "  }, 3000);" ++
            "  a.pause();" ++
            "  a.currentTime = 1370;" ++
            "  const cs = getComputedStyle(el);" ++
            "  return (cs.color + cs.transform) === 'rgb(123, 121, 95)matrix(0.275583, 0.961277, -0.961277, 0.275583, 0, 0)';" ++
            "})()",
        );
    }
    recordCase(res, "computed-transform-matrix", ok);
}

// 5. computed-custom-property.e2e.test.ts
fn runComputedCustomProperty(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<style>" ++
        "  #outer { --font-size: 17px; --gap: 4px; }" ++
        "  #inner { --scaled: calc(var(--gap) * 2); --own:  hello  world ; }" ++
        "</style><div id=outer><span id=inner>x</span></div>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const byId = (id) => document.getElementById(id);" ++
            "  const cs = getComputedStyle(byId('inner'));" ++
            "  const bulkFirst = getComputedStyle(byId('outer'));" ++
            "  void bulkFirst.cssText;" ++
            "  return cs.getPropertyValue('--font-size') === '17px' &&" ++
            "    cs.getPropertyValue('--own') === 'hello  world' &&" ++
            "    cs.getPropertyValue('--scaled') === 'calc(4px * 2)' &&" ++
            "    cs.getPropertyValue('--nope') === '' &&" ++
            "    bulkFirst.getPropertyValue('--gap') === '4px' &&" ++
            "    parseInt(cs.getPropertyValue('--font-size')) === 17;" ++
            "})()",
        );
    }
    recordCase(res, "computed-custom-property", ok);
}

// 6. style-declaration-object-members.e2e.test.ts
fn runStyleDeclarationObjectMembers(client: *DirectCdpClient, res: *SuiteResult) {
    // 6.1 ownPropsHtml
    let ok = client.setContent(
        "<style>p { color: red }</style><p id=\"p\" style=\"color: blue\">x</p><script>" ++
        "  (function () {" ++
        "    function run(f) { try { return f(); } catch (e) { return e.name; } }" ++
        "    function reflect(style) {" ++
        "      Object.defineProperty(style, 'pageProp', { value: 1 });" ++
        "      return [" ++
        "        run(function () { return Object.getOwnPropertyNames(style).indexOf('pageProp') >= 0; })," ++
        "        run(function () { return Object.getOwnPropertyDescriptor(style, 'pageProp').value; })," ++
        "        run(function () { return Object.keys(style).indexOf('pageProp') < 0; })," ++
        "        run(function () { return delete style.pageProp; })," ++
        "        run(function () { return style.pageProp; })" ++
        "      ];" ++
        "    }" ++
        "    var p = document.getElementById('p');" ++
        "    var frozen = p.style;" ++
        "    globalThis.__ownPropsReport = JSON.stringify({" ++
        "      computed: reflect(getComputedStyle(p))," ++
        "      inline: reflect(p.style)," ++
        "      rule: reflect(document.styleSheets[0].cssRules[0].style)," ++
        "      freeze: run(function () { Object.freeze(frozen); return 'frozen'; })," ++
        "      afterFreeze: run(function () {" ++
        "        frozen.color = 'green';" ++
        "        return [Object.isExtensible(frozen), frozen.color, Object.keys(frozen).indexOf('color') >= 0];" ++
        "      })" ++
        "    });" ++
        "  })();" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  if (!globalThis.__ownPropsReport) return false;" ++
            "  const r = JSON.parse(globalThis.__ownPropsReport);" ++
            "  const exp = '[true,1,true,false,1]';" ++
            "  return JSON.stringify(r.computed) === exp &&" ++
            "    JSON.stringify(r.inline) === exp &&" ++
            "    JSON.stringify(r.rule) === exp &&" ++
            "    r.freeze === 'TypeError' &&" ++
            "    JSON.stringify(r.afterFreeze) === '[true,\"green\",true]';" ++
            "})()",
        );
    }

    // 6.2 membersHtml
    if (ok) {
        ok = client.setContent(
            "<style>p { color: red }</style><p id=\"p\" style=\"color: blue\">x</p><script>" ++
            "  (function () {" ++
            "    function members(style) {" ++
            "      try { return [String(style), typeof style.valueOf, typeof style.hasOwnProperty('color'), style.isPrototypeOf(style)]; }" ++
            "      catch (e) { return e.name; }" ++
            "    }" ++
            "    var p = document.getElementById('p');" ++
            "    globalThis.__membersReport = JSON.stringify({" ++
            "      computed: members(getComputedStyle(p))," ++
            "      inline: members(p.style)," ++
            "      rule: members(document.styleSheets[0].cssRules[0].style)" ++
            "    });" ++
            "  })();" ++
            "</script>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  if (!globalThis.__membersReport) return false;" ++
            "  const r = JSON.parse(globalThis.__membersReport);" ++
            "  const exp = '[\"[object CSSStyleDeclaration]\",\"function\",\"boolean\",false]';" ++
            "  return JSON.stringify(r.computed) === exp &&" ++
            "    JSON.stringify(r.inline) === exp &&" ++
            "    JSON.stringify(r.rule) === exp;" ++
            "})()",
        );
    }

    // 6.3 itemHtml
    if (ok) {
        ok = client.setContent(
            "<style>p { color: red; margin-top: 1px }</style>" ++
            "<p id=\"p\" style=\"color: blue; margin-top: 2px\">x</p><script>" ++
            "  (function () {" ++
            "    function items(style) {" ++
            "      return [style.item('1'), style.item(1.5), style.item('x'), style.item(-1)];" ++
            "    }" ++
            "    var p = document.getElementById('p');" ++
            "    var computed = getComputedStyle(p);" ++
            "    globalThis.__itemReport = JSON.stringify({" ++
            "      inline: items(p.style)," ++
            "      rule: items(document.styleSheets[0].cssRules[0].style)," ++
            "      computed: [computed.item('1') === computed.item(1), computed.item(1.5) === computed.item(1), computed.item('x') === computed.item(0), computed.item(-1)]" ++
            "    });" ++
            "  })();" ++
            "</script>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  if (!globalThis.__itemReport) return false;" ++
            "  const r = JSON.parse(globalThis.__itemReport);" ++
            "  const exp = '[\"margin-top\",\"margin-top\",\"color\",\"\"]';" ++
            "  return JSON.stringify(r.inline) === exp &&" ++
            "    JSON.stringify(r.rule) === exp &&" ++
            "    JSON.stringify(r.computed) === '[true,true,true,\"\"]';" ++
            "})()",
        );
    }

    recordCase(res, "style-declaration-object-members", ok);
}

// 7. constraint-validity.e2e.test.ts
fn runConstraintValidity(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<input id=\"custom\" disabled>");
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const custom = document.querySelector('#custom');" ++
            "  custom.setCustomValidity('custom error');" ++
            "  return custom.willValidate === false &&" ++
            "    custom.validity.customError === true &&" ++
            "    custom.validity.valid === false &&" ++
            "    custom.checkValidity() === true;" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.setContent("<datalist id=\"list\"></datalist><div id=\"wrapper\"></div><input id=\"control\">");
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const control = document.querySelector('#control');" ++
            "  const list = document.querySelector('#list');" ++
            "  const wrapper = document.querySelector('#wrapper');" ++
            "  const result = [control.willValidate];" ++
            "  list.appendChild(control);" ++
            "  result.push(control.willValidate);" ++
            "  control.remove();" ++
            "  result.push(control.willValidate);" ++
            "  wrapper.appendChild(control);" ++
            "  list.appendChild(wrapper);" ++
            "  result.push(control.willValidate);" ++
            "  wrapper.remove();" ++
            "  result.push(control.willValidate);" ++
            "  return JSON.stringify(result) === '[true,false,true,false,true]';" ++
            "})()",
        );
    }
    recordCase(res, "constraint-validity", ok);
}

// 8. collection-named-shadowing.e2e.test.ts
fn runCollectionNamedShadowing(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<select id=\"s\"><option id=\"add\">a</option><option id=\"selectedIndex\" selected>b</option>" ++
        "<option id=\"plain\">c</option></select>" ++
        "<script>" ++
        "  (function () {" ++
        "    var options = document.getElementById('s').options;" ++
        "    globalThis.__shadowReport = JSON.stringify({" ++
        "      members: [typeof options.add, typeof options.remove, options.selectedIndex]," ++
        "      named: [options.plain === document.getElementById('plain')," ++
        "        options.namedItem('add') === document.getElementById('add')]," ++
        "      reflection: [Object.getOwnPropertyDescriptor(options, 'add')," ++
        "        Object.getOwnPropertyNames(options).filter(function (k) { return isNaN(k); })," ++
        "        Object.getOwnPropertyDescriptor(options, 'plain').value === document.getElementById('plain')," ++
        "        delete options.add, typeof options.add, delete options.plain]" ++
        "    });" ++
        "  })();" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  if (!globalThis.__shadowReport) return false;" ++
            "  const r = JSON.parse(globalThis.__shadowReport);" ++
            "  return JSON.stringify(r.members) === '[\"function\",\"function\",1]' &&" ++
            "    JSON.stringify(r.named) === '[true,true]' &&" ++
            "    JSON.stringify(r.reflection) === '[null,[\"plain\"],true,true,\"function\",false]';" ++
            "})()",
        );
    }
    recordCase(res, "collection-named-shadowing", ok);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runComputedStyleCache(&client, res);
    runComputedStyleReads(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runComputedStyleUsedValues(&client, res);
    runComputedTransformMatrix(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runComputedCustomProperty(&client, res);
    runStyleDeclarationObjectMembers(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runConstraintValidity(&client, res);
    runCollectionNamedShadowing(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 27 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
