import { CdpClient, checkCase, shouldRunCase } from "./batch76_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_cssom_counter_style_rule] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();

    if (shouldRunCase(case_filter, "counter_style_rule")) {
        const expr =
            "(() => {" ++
            "  const trailingEscape = String.fromCharCode(92);" ++
            "  const st = document.createElement('style');" ++
            "  st.textContent =" ++
            "    '@counter-style thumbs {\\n' +" ++
            "    '  system: cyclic;\\n' +" ++
            "    '  symbols: \"X\" \"Y\";\\n' +" ++
            "    '  suffix: \") \";\\n' +" ++
            "    '  pad: \"P\" 3;\\n' +" ++
            "    '  additive-symbols: \"V\" 5, \"I\" 1;\\n' +" ++
            "    '  negative: \"(\" \")\";\\n' +" ++
            "    '  range: 0 infinite;\\n' +" ++
            "    '  fallback: decimal;\\n' +" ++
            "    '  speak-as: numbers;\\n' +" ++
            "    '  hasOwnProperty: ignored;\\n' +" ++
            "    '}\\n' +" ++
            "    '@counter-style none {}\\n' +" ++
            "    '@counter-style bogus-system { system: not-a-thing; symbols: \"X\"; }\\n' +" ++
            "    '@counter-style dangling' + trailingEscape + ' { system: cyclic; }\\n' +" ++
            "    '@counter-style dangling-value { system: cyclic' + trailingEscape + '; symbols: \"D\"; }';" ++
            "  document.head.appendChild(st);" ++
            "  const rr = st.sheet.cssRules;" ++
            "  const err = (fn) => { try { fn(); return 'ok'; } catch (e) { return e.name || 'TypeError'; } };" ++
            "  const rule = rr[0];" ++
            "  const suffixBefore = rule.suffix;" ++
            "  rule.system = 'extends decimal';" ++
            "  const systemAfterBadSet = rule.system;" ++
            "  rule.suffix = '';" ++
            "  const suffixAfterBadSet = rule.suffix;" ++
            "  rule.suffix = trailingEscape;" ++
            "  const suffixAfterTrailingEscape = rule.suffix;" ++
            "  rule.suffix = '\"!\"';" ++
            "  const suffixAfterGoodSet = rule.suffix;" ++
            "  const cssTextAfterSet = rule.cssText;" ++
            "  const nameBefore = rule.name;" ++
            "  rule.name = 'foo bar';" ++
            "  const nameAfterInvalidSyntax = rule.name;" ++
            "  rule.name = 'initial';" ++
            "  const nameAfterReservedKeyword = rule.name;" ++
            "  rule.name = trailingEscape;" ++
            "  const nameAfterTrailingEscape = rule.name;" ++
            "  rule.name = 'thumbs-up';" ++
            "  const nameAfterValidSet = rule.name;" ++
            "  const actual = {" ++
            "    ruleCount: rr.length," ++
            "    name: rr[0].constructor.name," ++
            "    type: rr[0].type," ++
            "    typeConst: rr[0].type === CSSRule.COUNTER_STYLE_RULE," ++
            "    pad: rr[0].pad," ++
            "    additiveSymbols: rr[0].additiveSymbols," ++
            "    negative: rr[0].negative," ++
            "    range: rr[0].range," ++
            "    fallback: rr[0].fallback," ++
            "    speakAs: rr[0].speakAs," ++
            "    ruleName: nameBefore," ++
            "    bogusRuleName: rr[1].name," ++
            "    bogusSystemDropped: rr[1].system === ''," ++
            "    danglingNameDropped: [...rr].every(r => r.name !== 'dangling')," ++
            "    danglingDescriptorDropsRule: [...rr].every(r => r.name !== 'dangling-value')," ++
            "    systemRejectedAlgorithmChange: systemAfterBadSet === 'cyclic'," ++
            "    suffixRejectedInvalid: suffixAfterBadSet === suffixBefore," ++
            "    suffixCanonicalizesTrailingEscape: suffixAfterTrailingEscape !== suffixBefore," ++
            "    suffixAcceptedValid: suffixAfterGoodSet === '\"!\"'," ++
            "    cssTextReflectsSet: cssTextAfterSet.indexOf('suffix: \"!\"') !== -1," ++
            "    nameRejectedInvalidSyntax: nameAfterInvalidSyntax === nameBefore," ++
            "    nameRejectedReservedKeyword: nameAfterReservedKeyword === nameBefore," ++
            "    nameCanonicalizesTrailingEscape: nameAfterTrailingEscape !== nameBefore," ++
            "    nameAcceptedValid: nameAfterValidSet === 'thumbs-up'," ++
            "    insertInvalidNameThrows: err(() => st.sheet.insertRule('@counter-style none { system: cyclic; symbols: \"X\"; }'))," ++
            "    hasOwnGlobal: Object.prototype.hasOwnProperty.call(window, 'CSSCounterStyleRule')," ++
            "    globalIsCtor: rr[0] instanceof window.CSSCounterStyleRule," ++
            "  };" ++
            "  const expected = {" ++
            "    ruleCount: 2," ++
            "    name: 'CSSCounterStyleRule'," ++
            "    type: 11," ++
            "    typeConst: true," ++
            "    pad: '3 \"P\"'," ++
            "    additiveSymbols: '5 \"V\", 1 \"I\"'," ++
            "    negative: '\"(\" \")\"'," ++
            "    range: '0 infinite'," ++
            "    fallback: 'decimal'," ++
            "    speakAs: 'numbers'," ++
            "    ruleName: 'thumbs'," ++
            "    bogusRuleName: 'bogus-system'," ++
            "    bogusSystemDropped: true," ++
            "    danglingNameDropped: true," ++
            "    danglingDescriptorDropsRule: true," ++
            "    systemRejectedAlgorithmChange: true," ++
            "    suffixRejectedInvalid: true," ++
            "    suffixCanonicalizesTrailingEscape: true," ++
            "    suffixAcceptedValid: true," ++
            "    cssTextReflectsSet: true," ++
            "    nameRejectedInvalidSyntax: true," ++
            "    nameRejectedReservedKeyword: true," ++
            "    nameCanonicalizesTrailingEscape: true," ++
            "    nameAcceptedValid: true," ++
            "    insertInvalidNameThrows: 'SyntaxError'," ++
            "    hasOwnGlobal: true," ++
            "    globalIsCtor: true," ++
            "  };" ++
            "  return JSON.stringify(actual) === JSON.stringify(expected);" ++
            "})()";

        const ok = client.evalTrue(expr);
        checkCase("e2e_cssom_counter_style_rule", *passed, *failed, "counter_style_rule", ok);
    }

    client.close();
    std.debug.print("[e2e_cssom_counter_style_rule] SUMMARY: passed={d} failed={d}\n", .{ passed, failed });
    return failed == 0;
}

pub fn main() {
    if (!runSuite(19720, "/tmp/e2e-cp-19720", "")) {
        std.process.exit(1);
    }
}
