import {
    CdpClient,
    checkCase,
    shouldRunCase,
} from "./batch83_helpers";

const HTML: []const u8 =
    "<div id=a><span></span>text</div><script>\n" ++
    "  (function () {\n" ++
    "    var a = document.getElementById(\"a\");\n" ++
    "    var make = {\n" ++
    "      treeWalker: function () { return document.createTreeWalker(a, NodeFilter.SHOW_ELEMENT); },\n" ++
    "      nodeIterator: function () { return document.createNodeIterator(a); },\n" ++
    "      validity: function () { return document.createElement(\"input\").validity; },\n" ++
    "      xpathResult: function () { return document.evaluate(\"//span\", document, null, 0, null); },\n" ++
    "      xpathExpression: function () { return document.createExpression(\"//span\"); },\n" ++
    "      range: function () { var r = document.createRange(); r.selectNodeContents(a); return r; },\n" ++
    "      staticRange: function () { return new StaticRange({ startContainer: a, startOffset: 0, endContainer: a, endOffset: 1 }); },\n" ++
    "      selection: function () { var s = getSelection(); s.selectAllChildren(a); return s; },\n" ++
    "      formData: function () { var f = new FormData(); f.append(\"k\", \"v\"); return f; },\n" ++
    "      mutationObserver: function () { return new MutationObserver(function () {}); },\n" ++
    "      implementation: function () { return document.implementation; },\n" ++
    "      dataTransfer: function () { return new DataTransfer(); },\n" ++
    "      dataTransferItems: function () { return new DataTransfer().items; },\n" ++
    "      dataTransferItem: function () { return new DataTransfer().items.add(\"x\", \"text/plain\"); },\n" ++
    "      mutationRecord: function () {\n" ++
    "        var observer = new MutationObserver(function () {});\n" ++
    "        observer.observe(a, { attributes: true });\n" ++
    "        a.setAttribute(\"data-x\", \"1\");\n" ++
    "        return observer.takeRecords()[0];\n" ++
    "      },\n" ++
    "    };\n" ++
    "    var ownKeys = {};\n" ++
    "    for (var k in make) ownKeys[k] = Object.getOwnPropertyNames(make[k]());\n" ++
    "    var walker = make.treeWalker();\n" ++
    "    var iterator = make.nodeIterator();\n" ++
    "    var span = a.firstChild;\n" ++
    "    var walked = walker.firstChild() === span;\n" ++
    "    var xpathFirst = make.xpathResult().iterateNext() === span;\n" ++
    "    iterator.nextNode();\n" ++
    "    iterator.nextNode();\n" ++
    "    a.removeChild(span);\n" ++
    "    globalThis.__ownReport = JSON.stringify({\n" ++
    "      ownKeys: ownKeys,\n" ++
    "      walker: [walker.root === a, walker.whatToShow, walker.filter, walked,\n" ++
    "        Object.prototype.hasOwnProperty.call(TreeWalker.prototype, \"root\")],\n" ++
    "      iterator: [iterator.referenceNode === a, iterator.pointerBeforeReferenceNode],\n" ++
    "      validity: [make.validity().valid, make.validity() instanceof ValidityState],\n" ++
    "      range: [make.range() instanceof AbstractRange, make.staticRange() instanceof AbstractRange,\n" ++
    "        make.range().endOffset, make.staticRange().collapsed,\n" ++
    "        (function () { try { new AbstractRange(); return \"none\"; } catch (e) { return e.constructor.name; } })()],\n" ++
    "      record: [make.mutationRecord().type, make.mutationRecord().attributeName,\n" ++
    "        (function () { try { new MutationRecord(); return \"none\"; } catch (e) { return e.constructor.name; } })()],\n" ++
    "      internals: [Selection, DOMParser].map(function (C) {\n" ++
    "        return Object.getOwnPropertyNames(C.prototype).filter(function (k) { return k[0] === \"_\"; });\n" ++
    "      }),\n" ++
    "      implementation: [make.implementation().createHTMLDocument(\"t\").title,\n" ++
    "        make.implementation().createDocumentType(\"html\", \"\", \"\").ownerDocument === document],\n" ++
    "      selection: [make.selection().focusOffset, make.selection().getRangeAt(0).endOffset],\n" ++
    "      formData: [make.formData().get(\"k\"), Array.from(make.formData().keys()),\n" ++
    "        (function () { try { FormData.prototype.get.call({}, \"k\"); return \"none\"; } catch (e) { return e.constructor.name; } })(),\n" ++
    "        FormData.length, FormData.prototype.append.length],\n" ++
    "      xpath: [xpathFirst, typeof XPathResult._make, typeof XPathExpression._make],\n" ++
    "      styleDeclaration: (function () {\n" ++
    "        var el = document.createElement(\"div\");\n" ++
    "        el.style.color = \"red\";\n" ++
    "        el.style.setProperty(\"margin-top\", \"1px\");\n" ++
    "        var sheet = new CSSStyleSheet();\n" ++
    "        sheet.insertRule(\"p { color: blue }\");\n" ++
    "        var decls = [el.style, sheet.cssRules[0].style, getComputedStyle(a)];\n" ++
    "        return [decls.map(function (d) { return Object.getPrototypeOf(d) === CSSStyleDeclaration.prototype; }),\n" ++
    "          el.style.setProperty === el.style.setProperty,\n" ++
    "          CSSStyleDeclaration.prototype.getPropertyValue.call(el.style, \"color\"),\n" ++
    "          sheet.cssRules[0].style.parentRule === sheet.cssRules[0],\n" ++
    "          Object.keys(el.style), el.style.length, el.style.cssText];\n" ++
    "      })(),\n" ++
    "      styleSheet: (function () {\n" ++
    "        var st = document.createElement(\"style\");\n" ++
    "        st.textContent = \"p { color: red }\";\n" ++
    "        document.head.appendChild(st);\n" ++
    "        var constructed = new CSSStyleSheet({ disabled: true });\n" ++
    "        constructed.replaceSync(\"a { color: blue } b { color: green }\");\n" ++
    "        var sheets = [st.sheet, constructed];\n" ++
    "        var result = [Object.getPrototypeOf(CSSStyleSheet.prototype) === StyleSheet.prototype,\n" ++
    "          sheets.map(function (s) { return Object.getOwnPropertyNames(s); }),\n" ++
    "          sheets.map(function (s) { return s.cssRules === s.cssRules && s.media instanceof MediaList; }),\n" ++
    "          st.sheet.ownerNode === st, st.sheet.cssRules.length, constructed.cssRules.length,\n" ++
    "          constructed.disabled, constructed.ownerNode,\n" ++
    "          (function () { try { new StyleSheet(); return \"none\"; } catch (e) { return e.constructor.name; } })()];\n" ++
    "        st.remove();\n" ++
    "        return result;\n" ++
    "      })(),\n" ++
    "      mediaList: (function () {\n" ++
    "        var m = new CSSStyleSheet().media;\n" ++
    "        m.appendMedium(\"screen\");\n" ++
    "        m.appendMedium(\"print\");\n" ++
    "        m.deleteMedium(\"screen\");\n" ++
    "        m.appendMedium(\"tv\");\n" ++
    "        return [m instanceof MediaList, Array.isArray(m), m.length, m[1], String(m),\n" ++
    "          Object.getOwnPropertyNames(m), typeof MediaList.prototype.appendMedium,\n" ++
    "          (function () { try { return [...m].join(); } catch (e) { return e.constructor.name; } })(),\n" ++
    "          m[Symbol.iterator] === Array.prototype.values];\n" ++
    "      })(),\n" ++
    "      tokenList: (function () {\n" ++
    "        var list = document.createElement(\"div\").classList;\n" ++
    "        list.add(\"a\", \"b\");\n" ++
    "        return [typeof DOMTokenList.prototype.add, list.add === list.add, list.value,\n" ++
    "          list.toggle(\"a\"), String(list), list.replace(\"b\", \"c\"), list[0],\n" ++
    "          list.forEach === Array.prototype.forEach,\n" ++
    "          list[Symbol.iterator] === Array.prototype[Symbol.iterator]];\n" ++
    "      })(),\n" ++
    "      dataTransfer: (function () {\n" ++
    "        var dt = make.dataTransfer();\n" ++
    "        dt.dropEffect = \"copy\";\n" ++
    "        var item = dt.items.add(\"x\", \"text/plain\");\n" ++
    "        return [dt.dropEffect, dt.effectAllowed, dt.items.length, item.kind, item.type,\n" ++
    "          (function () {\n" ++
    "            try { Object.getOwnPropertyDescriptor(DataTransfer.prototype, \"dropEffect\").get.call({}); return \"none\"; }\n" ++
    "            catch (e) { return e.constructor.name; }\n" ++
    "          })(),\n" ++
    "          DataTransferItem.length, DataTransferItemList.prototype.add.length,\n" ++
    "          [DataTransferItem, DataTransferItemList].map(function (C) {\n" ++
    "            try { new C(); return \"none\"; } catch (e) { return e.constructor.name; }\n" ++
    "          })];\n" ++
    "      })(),\n" ++
    "    });\n" ++
    "  })();\n" ++
    "</script>";

const VERIFY_JS: []const u8 =
    "(() => {" ++
    "  if (typeof globalThis.__ownReport !== 'string') return 'MISSING_REPORT';" ++
    "  const r = JSON.parse(globalThis.__ownReport);" ++
    "  const exp = {" ++
    "    ownKeys: {" ++
    "      treeWalker: [], nodeIterator: [], validity: [], xpathResult: [], xpathExpression: []," ++
    "      mutationObserver: [], mutationRecord: [], range: [], staticRange: [], selection: []," ++
    "      formData: [], implementation: [], dataTransfer: [], dataTransferItems: [], dataTransferItem: []" ++
    "    }," ++
    "    styleDeclaration: [[true, true, true], true, 'red', true, ['color', 'marginTop'], 2, 'color: red; margin-top: 1px;']," ++
    "    styleSheet: [true, [[], []], [true, true], true, 1, 2, true, null, 'TypeError']," ++
    "    mediaList: [true, false, 2, 'tv', 'print, tv', ['0', '1'], 'function', 'print,tv', true]," ++
    "    tokenList: ['function', true, 'a b', false, 'b', true, 'c', true, true]," ++
    "    dataTransfer: ['copy', 'uninitialized', 1, 'string', 'text/plain', 'TypeError', 0, 1, ['TypeError', 'TypeError']]," ++
    "    internals: [[], []]," ++
    "    selection: [1, 1]," ++
    "    implementation: ['t', true]," ++
    "    formData: ['v', ['k'], 'TypeError', 0, 2]," ++
    "    range: [true, true, 1, false, 'TypeError']," ++
    "    record: ['attributes', 'data-x', 'TypeError']," ++
    "    walker: [true, 1, null, true, true]," ++
    "    iterator: [true, false]," ++
    "    validity: [true, true]," ++
    "    xpath: [true, 'undefined', 'undefined']" ++
    "  };" ++
    "  function eq(a, b) {" ++
    "    if (a === b) return true;" ++
    "    if (typeof a !== typeof b || a === null || b === null) return false;" ++
    "    if (Array.isArray(a)) {" ++
    "      if (!Array.isArray(b) || a.length !== b.length) return false;" ++
    "      for (var i = 0; i < a.length; i++) if (!eq(a[i], b[i])) return false;" ++
    "      return true;" ++
    "    }" ++
    "    var ka = Object.keys(a).sort(), kb = Object.keys(b).sort();" ++
    "    if (!eq(ka, kb)) return false;" ++
    "    for (var j = 0; j < ka.length; j++) if (!eq(a[ka[j]], b[ka[j]])) return false;" ++
    "    return true;" ++
    "  }" ++
    "  var diffs = [];" ++
    "  for (var k of Object.keys(exp)) {" ++
    "    if (!eq(r[k], exp[k])) diffs.push(k + ':' + JSON.stringify(r[k]));" ++
    "  }" ++
    "  var rk = Object.keys(r).sort(), ek = Object.keys(exp).sort();" ++
    "  if (!eq(rk, ek)) diffs.push('keys:' + JSON.stringify(rk));" ++
    "  return diffs.length === 0 ? 'OK' : diffs.join('; ');" ++
    "})()";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_interface_own_properties] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const case_name = "platform objects have no own properties";
    if (shouldRunCase(case_filter, case_name)) {
        let ok = false;
        if (client.setContent(HTML)) {
            const res = client.evaluate(VERIFY_JS) catch "";
            defer if (res.len > 0) alloc.free(res);
            ok = std.mem.indexOf(u8, res, "\"value\":\"OK\"") != null;
            if (!ok) {
                std.debug.print("[e2e_interface_own_properties] verify res: {s}\n", .{res});
            }
        }
        checkCase("e2e_interface_own_properties", *passed, *failed, case_name, ok);
    }

    std.debug.print("[e2e_interface_own_properties] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
