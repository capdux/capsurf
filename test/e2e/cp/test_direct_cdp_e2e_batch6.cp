// test/e2e/cp/test_direct_cdp_e2e_batch6.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 6 (4-thread concurrent, 32MB stack)

import { DirectCdpClient } from "./direct_cdp.cp";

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

fn extractJsonIntAfter(json: []const u8, key: []const u8): i64? {
    const idx = std.mem.indexOf(u8, json, key) ?? return null;
    let i = idx + key.len;
    while (i < json.len && (json[i] == ' ' || json[i] == '\t' || json[i] == '\n' || json[i] == '\r')) : (i += 1) {}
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

// 1. cssom-counter-style-rule
fn runCssomCounterStyleRule(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<!doctype html><html><head></head><body></body></html>");
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const trailingEscape = String.fromCharCode(92);" ++
            "const st = document.createElement('style');" ++
            "st.textContent = " ++
            "  '@counter-style thumbs {\\n' +" ++
            "  '  system: cyclic;\\n' +" ++
            "  '  symbols: \"X\" \"Y\";\\n' +" ++
            "  '  suffix: \") \";\\n' +" ++
            "  '  pad: \"P\" 3;\\n' +" ++
            "  '  additive-symbols: \"V\" 5, \"I\" 1;\\n' +" ++
            "  '  negative: \"(\" \")\";\\n' +" ++
            "  '  range: 0 infinite;\\n' +" ++
            "  '  fallback: decimal;\\n' +" ++
            "  '  speak-as: numbers;\\n' +" ++
            "  '  hasOwnProperty: ignored;\\n' +" ++
            "  '}\\n' +" ++
            "  '@counter-style none {}\\n' +" ++
            "  '@counter-style bogus-system { system: not-a-thing; symbols: \"X\"; }\\n' +" ++
            "  '@counter-style dangling' + trailingEscape + ' { system: cyclic; }\\n' +" ++
            "  '@counter-style dangling-value { system: cyclic' + trailingEscape + '; symbols: \"D\"; }';" ++
            "document.head.appendChild(st);" ++
            "const rr = st.sheet.cssRules;" ++
            "const errFn = (fn) => { try { fn(); return 'ok'; } catch (e) { return e.name || 'TypeError'; } };" ++
            "const rule = rr[0];" ++
            "const suffixBefore = rule.suffix;" ++
            "rule.system = 'extends decimal';" ++
            "const systemAfterBadSet = rule.system;" ++
            "rule.suffix = '';" ++
            "const suffixAfterBadSet = rule.suffix;" ++
            "rule.suffix = trailingEscape;" ++
            "const suffixAfterTrailingEscape = rule.suffix;" ++
            "rule.suffix = '\"!\"';" ++
            "const suffixAfterGoodSet = rule.suffix;" ++
            "const cssTextAfterSet = rule.cssText;" ++
            "const nameBefore = rule.name;" ++
            "rule.name = 'foo bar';" ++
            "const nameAfterInvalidSyntax = rule.name;" ++
            "rule.name = 'initial';" ++
            "const nameAfterReservedKeyword = rule.name;" ++
            "rule.name = trailingEscape;" ++
            "const nameAfterTrailingEscape = rule.name;" ++
            "rule.name = 'thumbs-up';" ++
            "const nameAfterValidSet = rule.name;" ++
            "return rr.length === 2 && " ++
            "  rr[0].constructor.name === 'CSSCounterStyleRule' && " ++
            "  rr[0].type === 11 && " ++
            "  rr[0].type === CSSRule.COUNTER_STYLE_RULE && " ++
            "  rr[0].pad === '3 \"P\"' && " ++
            "  rr[0].additiveSymbols === '5 \"V\", 1 \"I\"' && " ++
            "  rr[0].negative === '\"(\" \")\"' && " ++
            "  rr[0].range === '0 infinite' && " ++
            "  rr[0].fallback === 'decimal' && " ++
            "  rr[0].speakAs === 'numbers' && " ++
            "  nameBefore === 'thumbs' && " ++
            "  rr[1].name === 'bogus-system' && " ++
            "  rr[1].system === '' && " ++
            "  [...rr].every((r) => r.name !== 'dangling') && " ++
            "  [...rr].every((r) => r.name !== 'dangling-value') && " ++
            "  systemAfterBadSet === 'cyclic' && " ++
            "  suffixAfterBadSet === suffixBefore && " ++
            "  suffixAfterTrailingEscape !== suffixBefore && " ++
            "  suffixAfterGoodSet === '\"!\"' && " ++
            "  cssTextAfterSet.indexOf('suffix: \"!\"') !== -1 && " ++
            "  nameAfterInvalidSyntax === nameBefore && " ++
            "  nameAfterReservedKeyword === nameBefore && " ++
            "  nameAfterTrailingEscape !== nameBefore && " ++
            "  nameAfterValidSet === 'thumbs-up' && " ++
            "  errFn(() => st.sheet.insertRule('@counter-style none { system: cyclic; symbols: \"X\"; }')) === 'SyntaxError' && " ++
            "  Object.prototype.hasOwnProperty.call(window, 'CSSCounterStyleRule') === true && " ++
            "  (rr[0] instanceof window.CSSCounterStyleRule) === true;" ++
            "})()",
        );
    }
    recordCase(res, "cssom-counter-style-rule", ok);
}

// 2. cssom-page-rules
fn runCssomPageRules(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<!doctype html><html><head></head><body></body></html>");
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const st = document.createElement('style');" ++
            "st.textContent = " ++
            "  '@page { margin: 10px 20px; }\\n' +" ++
            "  '@page :left { @t\\\\6f p-left { margin-left: 5px; content: \"}\"; size: A4; } }\\n' +" ++
            "  '@page bogus:visited { margin: 1px; }\\n' +" ++
            "  '@page --dashed { margin: 1px; }\\n' +" ++
            "  '@page name1\\\\{\\\\}name2, Foo:first:LEFT {\\n' +" ++
            "  '  margin: 2px;\\n' +" ++
            "  '  @top-left { }\\n' +" ++
            "  '  @page nested { size: letter; }\\n' +" ++
            "  '  @font-face { font-family: x; }\\n' +" ++
            "  '  @import url(x.css);\\n' +" ++
            "  '  @bottom-right { margin-top: 3px }\\n' +" ++
            "  '}\\n' +" ++
            "  'h1 { display: block; }';" ++
            "document.head.appendChild(st);" ++
            "const h1 = document.createElement('h1');" ++
            "document.body.appendChild(h1);" ++
            "const rules = st.sheet.cssRules;" ++
            "const errFn = (fn) => { try { fn(); return 'ok'; } catch (e) { return e.name || 'TypeError'; } };" ++
            "const names = (rule) => Array.from(rule.cssRules).map((r) => r.name);" ++
            "const p0 = rules[0];" ++
            "const p1 = rules[1];" ++
            "const p2 = rules[2];" ++
            "const marginRule = p1.cssRules[0];" ++
            "const initialRuleCount = rules.length;" ++
            "const p1InitialSel = p1.selectorText;" ++
            "const p2InitialNames = names(p2);" ++
            "const p2InitialCssText = p2.cssText;" ++
            "const insertStyleRule = errFn(() => p2.insertRule('div {}'));" ++
            "const insertNestedPage = errFn(() => p2.insertRule('@page {}'));" ++
            "const insertMedia = errFn(() => p2.insertRule('@media print {}'));" ++
            "const insertTwo = errFn(() => p2.insertRule('@top-left {} @top-right {}'));" ++
            "p2.insertRule('@top-right { margin-top: 1px }', p2.cssRules.length);" ++
            "p2.insertRule('@top-left {}', 0);" ++
            "const afterInserts = names(p2);" ++
            "p2.deleteRule(0);" ++
            "const afterDelete = names(p2);" ++
            "p1.selectorText = 'bogus:visited';" ++
            "const invalidSelectorIgnored = p1.selectorText;" ++
            "p1.selectorText = '  A , b:FIRST ';" ++
            "const canonicalSelector = p1.selectorText;" ++
            "p1.selectorText = '';" ++
            "const emptySelector = p1.selectorText;" ++
            "const mirroredAfterMutation = st.textContent;" ++
            "const topLevelMargin = errFn(() => st.sheet.insertRule('@top-left {}'));" ++
            "const emptyComponent = errFn(() => st.sheet.insertRule('@page , {}'));" ++
            "const strayComma = errFn(() => st.sheet.insertRule('@page a, {}'));" ++
            "const i = st.sheet.insertRule('@page test1, Test2 { margin: 3px }', rules.length);" ++
            "const inserted = st.sheet.cssRules[i];" ++
            "return initialRuleCount === 4 && " ++
            "  p0.constructor.name === 'CSSPageRule' && " ++
            "  p0.type === CSSRule.PAGE_RULE && " ++
            "  p0.selectorText === '' && " ++
            "  JSON.stringify([p0.style.marginTop, p0.style.marginRight, p0.style.marginBottom, p0.style.marginLeft]) === '[\"10px\",\"20px\",\"10px\",\"20px\"]' && " ++
            "  p0.cssText === '@page { margin: 10px 20px; }' && " ++
            "  p1InitialSel === ':left' && " ++
            "  p1.cssRules.length === 1 && " ++
            "  marginRule.constructor.name === 'CSSMarginRule' && " ++
            "  marginRule.type === CSSRule.MARGIN_RULE && " ++
            "  marginRule.name === 'top-left' && " ++
            "  marginRule.parentRule === p1 && " ++
            "  marginRule.parentStyleSheet === st.sheet && " ++
            "  marginRule.style.marginLeft === '5px' && " ++
            "  marginRule.style.content === '\"}\"' && " ++
            "  marginRule.style.size === '' && " ++
            "  marginRule.cssText === '@top-left { margin-left: 5px; content: \"}\"; }' && " ++
            "  p2.selectorText === 'name1\\\\{\\\\}name2, Foo:first:left' && " ++
            "  p2.style.margin === '2px' && " ++
            "  JSON.stringify(p2InitialNames) === '[\"top-left\",\"bottom-right\"]' && " ++
            "  p2InitialCssText === '@page name1\\\\{\\\\}name2, Foo:first:left { margin: 2px; @top-left { } @bottom-right { margin-top: 3px; } }' && " ++
            "  insertStyleRule === 'SyntaxError' && " ++
            "  insertNestedPage === 'SyntaxError' && " ++
            "  insertMedia === 'SyntaxError' && " ++
            "  insertTwo === 'SyntaxError' && " ++
            "  JSON.stringify(afterInserts) === '[\"top-left\",\"top-left\",\"bottom-right\",\"top-right\"]' && " ++
            "  JSON.stringify(afterDelete) === '[\"top-left\",\"bottom-right\",\"top-right\"]' && " ++
            "  invalidSelectorIgnored === ':left' && " ++
            "  canonicalSelector === 'A, b:first' && " ++
            "  emptySelector === '' && " ++
            "  mirroredAfterMutation.includes('@top-left { margin-left: 5px; content: \"}\";') && " ++
            "  mirroredAfterMutation.includes('@page { @top-left') && " ++
            "  topLevelMargin === 'SyntaxError' && " ++
            "  emptyComponent === 'SyntaxError' && " ++
            "  strayComma === 'SyntaxError' && " ++
            "  inserted.constructor.name === 'CSSPageRule' && " ++
            "  inserted.selectorText === 'test1, Test2' && " ++
            "  inserted.style.margin === '3px' && " ++
            "  getComputedStyle(h1).getPropertyValue('page-orientation') === '' && " ++
            "  getComputedStyle(h1).display === 'block';" ++
            "})()",
        );
    }
    recordCase(res, "cssom-page-rules", ok);
}

// 3. css-supports-condition
fn runCssSupportsCondition(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<!doctype html><html><head></head><body></body></html>");
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const S = (x) => CSS.supports(x);" ++
            "const grammarOk = " ++
            "  S('(display: grid) and (display: flex)') === true && " ++
            "  S('(display: grid) or (display: bogus)') === true && " ++
            "  S('not (display: bogus)') === true && " ++
            "  S('((display: grid) and ((display: flex) or (display: block)))') === true && " ++
            "  S('(display: grid) and (display: flex) or (display: block)') === false && " ++
            "  S('not random-function(foo)') === false && " ++
            "  S('(display: grid) or random-function(foo)') === true && " ++
            "  S('(display: grid) and random-function(foo)') === false && " ++
            "  S('selector(:has(a))') === true && " ++
            "  S('selector(!!)') === false && " ++
            "  S('(--x: 1)') === true && " ++
            "  S('(background: url(http://a/b.png))') === true;" ++
            "const style = document.createElement('div').style;" ++
            "const checks = [" ++
            "  ['color', 'color']," ++
            "  ['background-color', 'backgroundColor']," ++
            "  ['-webkit-transform', 'webkitTransform']," ++
            "  ['-moz-animation', 'MozAnimation']," ++
            "];" ++
            "style.setProperty('--declared', 'yes');" ++
            "const checksOk = checks.every(([property, attribute]) => {" ++
            "  const supported = CSS.supports(property, 'inherit');" ++
            "  return (property in style) === supported && (attribute in style) === supported;" ++
            "});" ++
            "const membersOk = ['cssText', 'length', 'setProperty', 'getPropertyValue', 'removeProperty', 'item']" ++
            "  .every((member) => member in style) && (Symbol.iterator in style);" ++
            "return grammarOk && checksOk && " ++
            "  ('mozAnimation' in style) === false && " ++
            "  ('webkit-transform' in style) === false && " ++
            "  ('notAProperty' in style) === false && " ++
            "  ('--missing' in style) === false && " ++
            "  ('--declared' in style) === false && " ++
            "  membersOk;" ++
            "})()",
        );
    }
    recordCase(res, "css-supports-condition", ok);
}

// 4. cssom-insert-rule-cascade
fn runCssomInsertRuleCascade(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<!doctype html><html><head></head><body></body></html>");
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const st = document.createElement('style');" ++
            "document.head.appendChild(st);" ++
            "const d = document.createElement('div');" ++
            "d.className = 'target';" ++
            "document.body.appendChild(d);" ++
            "const color = () => getComputedStyle(d).color;" ++
            "st.sheet.insertRule('.target { color: rgb(1, 2, 3); }', 0);" ++
            "const first = color();" ++
            "for (let i = 0; i < 50; i++) st.sheet.insertRule('.filler' + i + ' { color: red; }', st.sheet.cssRules.length);" ++
            "st.sheet.insertRule('.target { color: rgb(4, 5, 6); }', st.sheet.cssRules.length);" ++
            "const last = color();" ++
            "st.sheet.deleteRule(st.sheet.cssRules.length - 1);" ++
            "const afterDelete = color();" ++
            "st.sheet.insertRule('.target { color: rgb(7, 8, 9); }', st.sheet.cssRules.length);" ++
            "st.remove();" ++
            "const afterRemove = color();" ++
            "return first === 'rgb(1, 2, 3)' && " ++
            "  last === 'rgb(4, 5, 6)' && " ++
            "  afterDelete === 'rgb(1, 2, 3)' && " ++
            "  afterRemove === 'rgb(0, 0, 0)';" ++
            "})()",
        );
    }
    recordCase(res, "cssom-insert-rule-cascade", ok);
}

// 5. dom-attribute-namespace-wire
fn runDomAttributeNamespaceWire(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = true;

    // Part A: DOM.describeNode exposes qualified attributes without internal namespace metadata
    if (ok) {
        ok = client.setContent(
            "<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\">" ++
            "<path xlink:href=\"#source\"></path></svg>",
        );
    }
    if (ok) {
        const doc_json = client.send("DOM.getDocument", "{\"depth\":-1}") catch "";
        if (doc_json.len == 0) {
            ok = false;
        } else {
            defer client.alloc.free(doc_json);
            if (root_id := extractJsonIntAfter(doc_json, "\"nodeId\":")) {
                let qbuf: [128]u8 = [0; 128];
                const qparams = std.fmt.bufPrint(
                    &qbuf,
                    "{{\"nodeId\":{d},\"selector\":\"path\"}}",
                    .{root_id},
                ) catch "";
                if (qparams.len == 0) {
                    ok = false;
                } else {
                    const q_json = client.send("DOM.querySelector", qparams) catch "";
                    if (q_json.len == 0) {
                        ok = false;
                    } else {
                        defer client.alloc.free(q_json);
                        if (path_id := extractJsonIntAfter(q_json, "\"nodeId\":")) {
                            if (path_id <= 0) {
                                ok = false;
                            } else {
                                let dbuf: [128]u8 = [0; 128];
                                const dparams = std.fmt.bufPrint(&dbuf, "{{\"nodeId\":{d}}}", .{path_id}) catch "";
                                if (dparams.len == 0) {
                                    ok = false;
                                } else {
                                    const desc_json = client.send("DOM.describeNode", dparams) catch "";
                                    if (desc_json.len == 0) {
                                        ok = false;
                                    } else {
                                        defer client.alloc.free(desc_json);
                                        if (std.mem.indexOf(u8, desc_json, "\"xlink:href\"") == null ||
                                            std.mem.indexOf(u8, desc_json, "\"attributeNamespaces\"") != null)
                                        {
                                            ok = false;
                                        }
                                    }
                                }
                            }
                        } else {
                            ok = false;
                        }
                    }
                }
            } else {
                ok = false;
            }
        }
    }

    // Part B: DOM.getDocument omits internal namespace metadata in shadow roots
    if (ok) {
        ok = client.setContent("<div id=host></div>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const host = document.querySelector('#host');" ++
            "if (!(host instanceof HTMLElement)) return false;" ++
            "host.attachShadow({ mode: 'open' }).innerHTML = " ++
            "  '<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\">' +" ++
            "  '<path xlink:href=\"#source\"></path></svg>';" ++
            "return true;" ++
            "})()",
        );
    }
    if (ok) {
        const doc_json = client.send("DOM.getDocument", "{\"depth\":-1}") catch "";
        if (doc_json.len == 0) {
            ok = false;
        } else {
            defer client.alloc.free(doc_json);
            const has_path = std.mem.indexOf(u8, doc_json, "\"path\"") != null ||
                std.mem.indexOf(u8, doc_json, "\"PATH\"") != null;
            if (!has_path || std.mem.indexOf(u8, doc_json, "\"attributeNamespaces\"") != null) {
                ok = false;
            }
        }
    }

    // Part C: DOM.enable + dynamic SVG insertion omits internal attribute namespace metadata
    if (ok) {
        ok = client.setContent("<body></body>");
    }
    if (ok) {
        const en_res = client.send("DOM.enable", "{}") catch "";
        if (en_res.len == 0) {
            ok = false;
        } else {
            client.alloc.free(en_res);
        }
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const host = document.createElement('div');" ++
            "host.innerHTML = " ++
            "  '<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\">' +" ++
            "  '<path xlink:href=\"#source\"></path></svg>';" ++
            "document.body.appendChild(host);" ++
            "return true;" ++
            "})()",
        );
    }
    if (ok) {
        const doc_json = client.send("DOM.getDocument", "{\"depth\":-1}") catch "";
        if (doc_json.len == 0) {
            ok = false;
        } else {
            defer client.alloc.free(doc_json);
            if (std.mem.indexOf(u8, doc_json, "\"xlink:href\"") == null ||
                std.mem.indexOf(u8, doc_json, "\"attributeNamespaces\"") != null)
            {
                ok = false;
            }
        }
    }

    // Part D: the first setAttributeNS write retains its namespace
    if (ok) {
        ok = client.setContent("<p>Namespace mutation</p>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const element = document.createElement('div');" ++
            "element.setAttributeNS('urn:test', 'p:name', 'yes');" ++
            "const attribute = element.getAttributeNode('p:name');" ++
            "return element.getAttributeNS('urn:test', 'name') === 'yes' && " ++
            "  (attribute ? attribute.namespaceURI : null) === 'urn:test' && " ++
            "  (attribute ? attribute.localName : null) === 'name';" ++
            "})()",
        );
    }

    recordCase(res, "dom-attribute-namespace-wire", ok);
}

// 6. dom-rect
fn runDomRect(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<div id=\"box\" style=\"width: 30px; height: 20px\"></div>" ++
        "<script>" ++
        "  const r = new DOMRect(10, 20, -4, 5);" ++
        "  const before = [r.left, r.right, r.top, r.bottom];" ++
        "  r.width = 6;" ++
        "  const box = document.getElementById('box').getBoundingClientRect();" ++
        "  window.__rect = JSON.stringify({" ++
        "    before, after: [r.left, r.right]," ++
        "    json: new DOMRectReadOnly(1, 2, 3, 4).toJSON()," ++
        "    from: DOMRect.fromRect({ x: 7 }).x," ++
        "    tag: Object.prototype.toString.call(new DOMRectReadOnly())," ++
        "    readOnly: (() => { const ro = new DOMRectReadOnly(1); ro.x = 9; return ro.x; })()," ++
        "    layout: [box instanceof DOMRect, box instanceof DOMRectReadOnly, box.width, box.height]," ++
        "  });" ++
        "  const list = document.getElementById('box').getClientRects();" ++
        "  const range = document.createRange();" ++
        "  range.selectNodeContents(document.getElementById('box'));" ++
        "  const rangeList = range.getClientRects();" ++
        "  const attempt = (f) => { try { f(); return 'none'; } catch (e) { return e.constructor.name; } };" ++
        "  window.__shape = JSON.stringify({" ++
        "    ownKeys: [Object.keys(r), Object.keys(list)]," ++
        "    protoKeys: Object.keys(DOMRectReadOnly.prototype)," ++
        "    list: [list instanceof DOMRectList, list.length, list.item(0) === list[0], list.item(1)," ++
        "      Object.prototype.toString.call(list), [...list].length]," ++
        "    range: [rangeList instanceof DOMRectList, rangeList.length," ++
        "      range.getBoundingClientRect() instanceof DOMRect," ++
        "      document.createRange().getBoundingClientRect() instanceof DOMRect]," ++
        "    fromRect: [Object.hasOwn(DOMRect, 'fromRect'), DOMRectReadOnly.fromRect.length," ++
        "      DOMRect.fromRect() instanceof DOMRect]," ++
        "    illegal: [" ++
        "      attempt(() => new DOMRectList())," ++
        "      attempt(() => Object.getOwnPropertyDescriptor(DOMRectReadOnly.prototype, 'x').get.call({}))," ++
        "      attempt(() => DOMRectList.prototype.item.call({}, 0))," ++
        "    ]," ++
        "  });" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const shapeOk = window.__shape === JSON.stringify({" ++
            "  ownKeys: [[], ['0']]," ++
            "  protoKeys: ['x', 'y', 'width', 'height', 'top', 'right', 'bottom', 'left', 'toJSON']," ++
            "  list: [true, 1, true, null, '[object DOMRectList]', 1]," ++
            "  range: [true, 1, true, true]," ++
            "  fromRect: [true, 0, true]," ++
            "  illegal: ['TypeError', 'TypeError', 'TypeError']," ++
            "});" ++
            "const rectOk = window.__rect === JSON.stringify({" ++
            "  before: [6, 10, 20, 25]," ++
            "  after: [10, 16]," ++
            "  json: { x: 1, y: 2, width: 3, height: 4, top: 2, right: 4, bottom: 6, left: 1 }," ++
            "  from: 7," ++
            "  tag: '[object DOMRectReadOnly]'," ++
            "  readOnly: 1," ++
            "  layout: [true, true, 30, 20]," ++
            "});" ++
            "return shapeOk && rectOk;" ++
            "})()",
        );
    }
    recordCase(res, "dom-rect", ok);
}

// 7. css-counters
fn runCssCounters(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(600, 400);
    if (ok) {
        ok = client.setContent(
            "<style>" ++
            "  body { margin: 0; font: 16px monospace; }" ++
            "  #toc h3 { margin: 0; }" ++
            "  #nested ol, #nested li { list-style: none; }" ++
            "  #roman { list-style-type: upper-roman; }" ++
            "  #toc { counter-reset: chapter; }" ++
            "  #toc h3 { counter-increment: chapter; }" ++
            "  #toc h3::before { content: \"Ch \" counter(chapter) \": \"; }" ++
            "  #nested { counter-reset: item; }" ++
            "  #nested ol { counter-reset: item; }" ++
            "  #nested li { counter-increment: item; }" ++
            "  #nested li::before { content: counters(item, \".\") \" \"; }" ++
            "  #attr::after { content: \" [\" attr(data-tag) \"]\"; }" ++
            "</style>" ++
            "<div id=\"toc\"><h3>Intro</h3><h3>Body</h3><h3>End</h3></div>" ++
            "<ol id=\"nested\"><li>a<ol><li>b</li><li>c</li></ol></li><li>d</li></ol>" ++
            "<ol id=\"roman\" start=\"4\"><li id=\"rv\">four</li></ol>" ++
            "<ol reversed><li>three</li><li>two</li><li>one</li></ol>" ++
            "<div id=\"attr\" data-tag=\"badge\">label</div>",
        );
    }
    if (ok) {
        const test_shot = client.send("Page.captureScreenshot", "{\"format\":\"png\"}") catch "";
        if (test_shot.len <= 2000) {
            if (test_shot.len > 0) client.alloc.free(test_shot);
            ok = false;
        } else {
            defer client.alloc.free(test_shot);
            ok = client.setContent(
                "<style>" ++
                "  body { margin: 0; font: 16px monospace; }" ++
                "  #toc h3 { margin: 0; }" ++
                "  #nested ol, #nested li { list-style: none; }" ++
                "  #roman { list-style-type: upper-roman; }" ++
                "  #toc h3:nth-child(1)::before { content: \"Ch 1: \"; }" ++
                "  #toc h3:nth-child(2)::before { content: \"Ch 2: \"; }" ++
                "  #toc h3:nth-child(3)::before { content: \"Ch 3: \"; }" ++
                "  #nested > li:nth-child(1)::before { content: \"1 \"; }" ++
                "  #nested ol li:nth-child(1)::before { content: \"1.1 \"; }" ++
                "  #nested ol li:nth-child(2)::before { content: \"1.2 \"; }" ++
                "  #nested > li:nth-child(2)::before { content: \"2 \"; }" ++
                "  #attr::after { content: \" [badge]\"; }" ++
                "</style>" ++
                "<div id=\"toc\"><h3>Intro</h3><h3>Body</h3><h3>End</h3></div>" ++
                "<ol id=\"nested\"><li>a<ol><li>b</li><li>c</li></ol></li><li>d</li></ol>" ++
                "<ol id=\"roman\" start=\"4\"><li id=\"rv\">four</li></ol>" ++
                "<ol><li value=\"3\">three</li><li value=\"2\">two</li><li value=\"1\">one</li></ol>" ++
                "<div id=\"attr\" data-tag=\"badge\">label</div>",
            );
            if (ok) {
                const ref_shot = client.send("Page.captureScreenshot", "{\"format\":\"png\"}") catch "";
                if (ref_shot.len == 0) {
                    ok = false;
                } else {
                    defer client.alloc.free(ref_shot);
                    ok = std.mem.eql(u8, test_shot, ref_shot);
                }
            }
        }
    }
    recordCase(res, "css-counters", ok);
}

// 8. current-script-microtask
fn runCurrentScriptMicrotask(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<!doctype html><html>" ++
        "<head><meta charset=\"utf-8\" /><title>kitesurf currentScript microtask fixture</title></head>" ++
        "<body>" ++
        "<script async src=\"data:text/javascript," ++
        "/*cs-micro-a*/(function(){" ++
        "var out=(globalThis.__csOut=globalThis.__csOut||{});" ++
        "function describe(el){if(!el)return null;return{src:el.getAttribute?el.getAttribute('src'):null,isScriptEl:typeof HTMLScriptElement==='function'&&el instanceof HTMLScriptElement};}" ++
        "out.syncRead=describe(document.currentScript);" ++
        "Promise.resolve().then(function(){out.microtaskRead=describe(document.currentScript);});" ++
        "var resolveGate;globalThis.__csGate=new Promise(function(r){resolveGate=r;});globalThis.__csOpenGate=resolveGate;" ++
        "globalThis.__csGate.then(function(){}).then(function(){}).then(function(){}).then(function(){}).then(function(){out.deepRead=describe(document.currentScript);});" ++
        "setTimeout(function(){out.macrotaskRead=describe(document.currentScript);document.title='CSMICRO:'+JSON.stringify(out);},0);" ++
        "})();\"></script>" ++
        "<script async src=\"data:text/javascript," ++
        "/*cs-micro-b*/(function(){" ++
        "var out=(globalThis.__csOut=globalThis.__csOut||{});" ++
        "out.bSyncRead=document.currentScript?document.currentScript.getAttribute('src'):null;" ++
        "if(globalThis.__csOpenGate)globalThis.__csOpenGate();" ++
        "})();\"></script>" ++
        "</body></html>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(async function(){" ++
            "const deadline = Date.now() + 5000;" ++
            "while (!document.title.startsWith('CSMICRO:') && Date.now() < deadline) {" ++
            "  await new Promise((r) => setTimeout(r, 10));" ++
            "}" ++
            "if (!document.title.startsWith('CSMICRO:')) return false;" ++
            "const out = JSON.parse(document.title.slice('CSMICRO:'.length));" ++
            "return out.syncRead && out.syncRead.isScriptEl === true && " ++
            "  typeof out.syncRead.src === 'string' && out.syncRead.src.indexOf('cs-micro-a') !== -1 && " ++
            "  typeof out.bSyncRead === 'string' && out.bSyncRead.indexOf('cs-micro-b') !== -1 && " ++
            "  out.microtaskRead && out.microtaskRead.isScriptEl === true && " ++
            "  typeof out.microtaskRead.src === 'string' && out.microtaskRead.src.indexOf('cs-micro-a') !== -1 && " ++
            "  out.deepRead && out.deepRead.isScriptEl === true && " ++
            "  typeof out.deepRead.src === 'string' && out.deepRead.src.indexOf('cs-micro-b') !== -1 && " ++
            "  out.macrotaskRead === null;" ++
            "})()",
        );
    }
    recordCase(res, "current-script-microtask", ok);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runCssomCounterStyleRule(&client, res);
    runCssomPageRules(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runCssSupportsCondition(&client, res);
    runCssomInsertRuleCascade(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runDomAttributeNamespaceWire(&client, res);
    runDomRect(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runCssCounters(&client, res);
    runCurrentScriptMicrotask(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 6 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
