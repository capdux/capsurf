import { CdpClient, checkCase, shouldRunCase } from "./batch11_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_cssom_rule_interfaces] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: CSSOM rules carry real interfaces, constraints and validation
    if (shouldRunCase(case_filter, "cssom-rules-carry-real-interfaces")) {
        const set_ok = client.setContent("<title>cssom rules</title>");
        const ok1 = set_ok && client.evalTrue(
            "(() => {" ++
            "  const st = document.createElement('style');" ++
            "  st.textContent = '@import url(\"a.css\") layer(base) print;\\n' +" ++
            "    'div > p { color: red; }\\n' +" ++
            "    '@media screen { .x { color: blue; } }\\n' +" ++
            "    '@font-palette-values --A { font-family: Bar; base-palette: 1; }';" ++
            "  document.head.appendChild(st);" ++
            "  const rr = st.sheet.cssRules;" ++
            "  const err = (fn) => { try { fn(); return 'ok'; } catch (e) { return e.name || 'TypeError'; } };" ++
            "  const res = {" ++
            "    names: Array.from(rr).map((x) => x.constructor.name)," ++
            "    types: Array.from(rr).map((x) => x.type)," ++
            "    importLayer: rr[0].layerName," ++
            "    selCanon: rr[1].selectorText," ++
            "    isGrouping: rr[2] instanceof CSSGroupingRule && rr[2] instanceof CSSRule," ++
            "    mediaChildParent: rr[2].cssRules[0].parentRule === rr[2]," ++
            "    paletteName: rr[3].name," ++
            "    typeConst: rr[1].type === CSSRule.STYLE_RULE," ++
            "    groupHierarchy: err(() => rr[2].insertRule('@import url(x.css);'))," ++
            "    insertArity: err(() => st.sheet.insertRule())," ++
            "    badSelector: err(() => st.sheet.insertRule('::before::selection { color: red; }'))," ++
            "    escapedSelector: err(() => st.sheet.insertRule('.foo\\\\( { color: green; }', st.sheet.cssRules.length))," ++
            "    deleteOob: err(() => new CSSStyleSheet().deleteRule(0))," ++
            "    sheetBrand: st.sheet instanceof CSSStyleSheet," ++
            "    declBrand: rr[1].style instanceof CSSStyleDeclaration" ++
            "  };" ++
            "  return JSON.stringify(res.names) === JSON.stringify(['CSSImportRule','CSSStyleRule','CSSMediaRule','CSSFontPaletteValuesRule'])" ++
            "    && JSON.stringify(res.types) === '[3,1,4,0]'" ++
            "    && res.importLayer === 'base'" ++
            "    && res.selCanon === 'div > p'" ++
            "    && res.isGrouping === true" ++
            "    && res.mediaChildParent === true" ++
            "    && res.paletteName === '--A'" ++
            "    && res.typeConst === true" ++
            "    && res.groupHierarchy === 'HierarchyRequestError'" ++
            "    && res.insertArity === 'TypeError'" ++
            "    && res.badSelector === 'SyntaxError'" ++
            "    && res.escapedSelector === 'ok'" ++
            "    && res.deleteOob === 'IndexSizeError'" ++
            "    && res.sheetBrand === true" ++
            "    && res.declBrand === true;" ++
            "})()",
        );
        checkCase(
            "e2e_cssom_rule_interfaces",
            *passed,
            *failed,
            "cssom-rules-carry-real-interfaces",
            ok1,
        );
    }

    // Case 2: stylesheet declarations stay in Stylo across CSSOM mutations
    if (shouldRunCase(case_filter, "stylesheet-declarations-stay-in-stylo")) {
        const set_ok = client.setContent("<title>cssom mutations</title>");
        const ok2 = set_ok && client.evalTrue(
            "(() => {" ++
            "  const st = document.createElement('style');" ++
            "  const base = document.createElement('base');" ++
            "  base.href = 'https://example.test/assets/';" ++
            "  document.head.appendChild(base);" ++
            "  st.textContent = ':root { --space: 12px; }\\n' +" ++
            "    '.box { margin: 10px; padding: var(--space); color: red; background-image: url(data:image/svg+xml;base64,abc); --Camel: 1; }\\n' +" ++
            "    '@font-face { src: url(old.woff2); font-display: swap; font-family: Test; src: url(test.woff2); font-display: bogus; }\\n' +" ++
            "    '@keyframes fade { from { opacity: .5 !important; color: blue; } }\\n' +" ++
            "    '@page { size: A4; background-image: url(data:image/svg+xml;base64,abc); @top-left { content: \"}\"; } }';" ++
            "  document.head.appendChild(st);" ++
            "  const box = document.createElement('div');" ++
            "  box.className = 'box';" ++
            "  document.body.appendChild(box);" ++
            "  const rules = st.sheet.cssRules;" ++
            "  const style = rules[1].style;" ++
            "  const initial = {" ++
            "    margin: style.margin," ++
            "    padding: style.padding," ++
            "    length: style.length," ++
            "    names: Array.from(style)," ++
            "    cssText: style.cssText," ++
            "    backgroundImage: style.backgroundImage," ++
            "    fontSrc: rules[2].style.src," ++
            "    fontDisplay: rules[2].style.fontDisplay," ++
            "    fontNames: Array.from(rules[2].style)," ++
            "    fontCssText: rules[2].style.cssText," ++
            "    keyframeOpacity: rules[3].cssRules[0].style.opacity," ++
            "    keyframePriority: rules[3].cssRules[0].style.getPropertyPriority('opacity')," ++
            "    pageSize: rules[4].style.size" ++
            "  };" ++
            "  style.setProperty('color', 'bogus');" ++
            "  style.setProperty('color', 'green', ' important ');" ++
            "  const colorAfterInvalidPriority = style.color;" ++
            "  style.setProperty('background-color', 'blue', 'important');" ++
            "  style.setProperty('background-image', 'url(b.png)');" ++
            "  rules[2].style.setProperty('font-weight', '400');" ++
            "  const removed = style.removeProperty('margin');" ++
            "  rules[3].cssRules[0].style.setProperty('opacity', '.2', 'important');" ++
            "  st.sheet.insertRule('.inserted { padding: var(--space); }', st.sheet.cssRules.length);" ++
            "  const inserted = st.sheet.cssRules[5].style;" ++
            "  st.sheet.insertRule('.mixed { margin-top: 1px !important; margin-right: 2px; margin-bottom: 3px; margin-left: 4px; }', st.sheet.cssRules.length);" ++
            "  const mixed = st.sheet.cssRules[6].style;" ++
            "  const mixedBefore = mixed.getPropertyValue('margin');" ++
            "  mixed.removeProperty('margin');" ++
            "  return initial.margin === '10px'" ++
            "    && initial.padding === 'var(--space)'" ++
            "    && initial.length === 5" ++
            "    && JSON.stringify(initial.names) === JSON.stringify(['margin','padding','color','background-image','--Camel'])" ++
            "    && initial.backgroundImage === 'url(\"data:image/svg+xml;base64,abc\")'" ++
            "    && initial.fontSrc === 'url(\"test.woff2\")'" ++
            "    && initial.fontDisplay === 'swap'" ++
            "    && JSON.stringify(initial.fontNames) === JSON.stringify(['font-display','font-family','src'])" ++
            "    && initial.keyframeOpacity === ''" ++
            "    && initial.keyframePriority === ''" ++
            "    && initial.pageSize === 'a4'" ++
            "    && initial.cssText.includes('margin: 10px')" ++
            "    && initial.cssText.includes('padding: var(--space)')" ++
            "    && style.color === 'red'" ++
            "    && style.backgroundColor === 'blue'" ++
            "    && style.getPropertyPriority('background-color') === 'important'" ++
            "    && style.backgroundImage.includes('b.png')" ++
            "    && colorAfterInvalidPriority === 'red'" ++
            "    && removed === '10px'" ++
            "    && style.margin === ''" ++
            "    && inserted.padding === 'var(--space)'" ++
            "    && inserted.cssText.includes('padding: var(--space)')" ++
            "    && st.textContent.includes('src: url(\"test.woff2\")')" ++
            "    && getComputedStyle(box).paddingTop === '12px'" ++
            "    && st.sheet.cssRules[2].style.src === 'url(\"test.woff2\")'" ++
            "    && initial.fontCssText.indexOf('font-display') < initial.fontCssText.indexOf('font-family')" ++
            "    && initial.fontCssText.indexOf('font-family') < initial.fontCssText.indexOf('src')" ++
            "    && initial.fontCssText.endsWith(';')" ++
            "    && st.sheet.cssRules[4].style.size === 'a4'" ++
            "    && st.sheet.cssRules[2].style.fontWeight === '400'" ++
            "    && st.sheet.cssRules[4].cssText.includes('@top-left { content: \"}\"; }')" ++
            "    && st.sheet.cssRules[3].cssRules[0].style.opacity === ''" ++
            "    && mixedBefore === ''" ++
            "    && mixed.margin === ''" ++
            "    && mixed.length === 0;" ++
            "})()",
        );
        checkCase(
            "e2e_cssom_rule_interfaces",
            *passed,
            *failed,
            "stylesheet-declarations-stay-in-stylo",
            ok2,
        );
    }

    std.debug.print(
        "[e2e_cssom_rule_interfaces] SUMMARY: {d}/{d} passed\n",
        .{ passed, passed + failed },
    );
    return failed == 0;
}
