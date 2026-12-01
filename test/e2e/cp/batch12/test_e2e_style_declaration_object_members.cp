import { CdpClient, checkCase, shouldRunCase } from "./batch12_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_style_declaration_object_members] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: style declarations reflect properties the page defines on them
    if (shouldRunCase(case_filter, "style-declarations-reflect-own-props")) {
        const set_ok = client.setContent(
            "<style>p { color: red }</style><p id=\"p\" style=\"color: blue\">x</p><script>" ++
            "  (function () {" ++
            "    function run(f) {" ++
            "      try { return f(); } catch (e) { return e.name; }" ++
            "    }" ++
            "    function reflect(style) {" ++
            "      Object.defineProperty(style, 'pageProp', { value: 1 });" ++
            "      return [" ++
            "        run(function () { return Object.getOwnPropertyNames(style).indexOf('pageProp') >= 0; })," ++
            "        run(function () { return Object.getOwnPropertyDescriptor(style, 'pageProp').value; })," ++
            "        run(function () { return Object.keys(style).indexOf('pageProp') < 0; })," ++
            "        run(function () { return delete style.pageProp; })," ++
            "        run(function () { return style.pageProp; })," ++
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
            "      })," ++
            "    });" ++
            "  })();" ++
            "</script>",
        );
        const ok1 = set_ok && client.evalTrue(
            "(() => {" ++
            "  const r = JSON.parse(globalThis.__ownPropsReport || '{}');" ++
            "  const exp = JSON.stringify([true, 1, true, false, 1]);" ++
            "  return JSON.stringify(r.computed) === exp" ++
            "    && JSON.stringify(r.inline) === exp" ++
            "    && JSON.stringify(r.rule) === exp" ++
            "    && r.freeze === 'TypeError'" ++
            "    && JSON.stringify(r.afterFreeze) === JSON.stringify([true, 'green', true]);" ++
            "})()",
        );
        checkCase(
            "e2e_style_declaration_object_members",
            *passed,
            *failed,
            "style-declarations-reflect-own-props",
            ok1,
        );
    }

    // Case 2: style declarations keep Object.prototype's members
    if (shouldRunCase(case_filter, "style-declarations-object-prototype-members")) {
        const set_ok = client.setContent(
            "<style>p { color: red }</style><p id=\"p\" style=\"color: blue\">x</p><script>" ++
            "  (function () {" ++
            "    function members(style) {" ++
            "      try {" ++
            "        return [String(style), typeof style.valueOf, typeof style.hasOwnProperty('color'), style.isPrototypeOf(style)];" ++
            "      } catch (e) {" ++
            "        return e.name;" ++
            "      }" ++
            "    }" ++
            "    var p = document.getElementById('p');" ++
            "    globalThis.__membersReport = JSON.stringify({" ++
            "      computed: members(getComputedStyle(p))," ++
            "      inline: members(p.style)," ++
            "      rule: members(document.styleSheets[0].cssRules[0].style)," ++
            "    });" ++
            "  })();" ++
            "</script>",
        );
        const ok2 = set_ok && client.evalTrue(
            "(() => {" ++
            "  const r = JSON.parse(globalThis.__membersReport || '{}');" ++
            "  const exp = JSON.stringify(['[object CSSStyleDeclaration]', 'function', 'boolean', false]);" ++
            "  return JSON.stringify(r.computed) === exp" ++
            "    && JSON.stringify(r.inline) === exp" ++
            "    && JSON.stringify(r.rule) === exp;" ++
            "})()",
        );
        checkCase(
            "e2e_style_declaration_object_members",
            *passed,
            *failed,
            "style-declarations-object-prototype-members",
            ok2,
        );
    }

    // Case 3: style declarations convert item()'s index the same way
    if (shouldRunCase(case_filter, "style-declarations-item-index-conversion")) {
        const set_ok = client.setContent(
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
            "      computed: [" ++
            "        computed.item('1') === computed.item(1)," ++
            "        computed.item(1.5) === computed.item(1)," ++
            "        computed.item('x') === computed.item(0)," ++
            "        computed.item(-1)," ++
            "      ]," ++
            "    });" ++
            "  })();" ++
            "</script>",
        );
        const ok3 = set_ok && client.evalTrue(
            "(() => {" ++
            "  const r = JSON.parse(globalThis.__itemReport || '{}');" ++
            "  const exp = JSON.stringify(['margin-top', 'margin-top', 'color', '']);" ++
            "  return JSON.stringify(r.inline) === exp" ++
            "    && JSON.stringify(r.rule) === exp" ++
            "    && JSON.stringify(r.computed) === JSON.stringify([true, true, true, '']);" ++
            "})()",
        );
        checkCase(
            "e2e_style_declaration_object_members",
            *passed,
            *failed,
            "style-declarations-item-index-conversion",
            ok3,
        );
    }

    std.debug.print(
        "[e2e_style_declaration_object_members] SUMMARY: {d}/{d} passed\n",
        .{ passed, passed + failed },
    );
    return failed == 0;
}
