import { CdpClient, checkCase, shouldRunCase, extractJsonI64 } from "./batch96_helpers";

struct FastpathStats {
    fast_hits: i64,
    deopt_mask: i64,
    revalidations: i64,
    has_hits_by_op: bool,
}

fn getFastpathStats(client: *CdpClient): FastpathStats? {
    const res = client.sendWithTarget("Kitesurf.getMemoryStats") catch return null;
    defer client.alloc.free(res);
    if (std.mem.indexOf(u8, res, "\"error\"") != null) return null;
    if (std.mem.indexOf(u8, res, "\"domFastpath\"") == null) return null;
    const fast_hits = extractJsonI64(res, "fastHits") orelse return null;
    const deopt_mask = extractJsonI64(res, "deoptMask") orelse return null;
    const revalidations = extractJsonI64(res, "revalidations") orelse return null;
    const has_hits_by_op = std.mem.indexOf(u8, res, "\"hitsByOp\"") != null;
    return FastpathStats{
        fast_hits: fast_hits,
        deopt_mask: deopt_mask,
        revalidations: revalidations,
        has_hits_by_op: has_hits_by_op,
    };
}

fn forceCollect(client: *CdpClient): bool {
    const res = client.sendWithTarget("Kitesurf.boaForceCollect") catch return false;
    defer client.alloc.free(res);
    return std.mem.indexOf(u8, res, "\"error\"") == null;
}

const FIXTURE: []const u8 =
    "<div id=\"box\" class=\"a b\" data-x=\"1\" title=\"T\"><svg viewBox=\"0 0 10 10\"><rect width=\"4\"></rect></svg></div>\n" ++
    "<div id=\"tree\">t1<span id=\"s1\"></span><!--c--><b id=\"s2\"></b>t2</div>\n" ++
    "<script>\n" ++
    "  const box = document.getElementById('box');\n" ++
    "  const svg = box.firstElementChild;\n" ++
    "  window.__truth = JSON.stringify([\n" ++
    "    box.tagName, box.nodeName, box.nodeType, box.id, box.className,\n" ++
    "    box.getAttribute('data-x'), box.getAttribute('DATA-X'),\n" ++
    "    box.getAttribute('nope'), box.hasAttribute('title'),\n" ++
    "    box.hasAttribute('nope'),\n" ++
    "    svg.tagName, svg.getAttribute('viewBox'), svg.getAttribute('viewbox'),\n" ++
    "  ]);\n" ++
    "  window.__patchByAssignment = () => {\n" ++
    "    Element.prototype.getAttribute = function (n) { return 'patched:' + n; };\n" ++
    "  };\n" ++
    "  window.__patchChildNodes = () => {\n" ++
    "    Object.defineProperty(Element.prototype, 'childNodes', {\n" ++
    "      get() { return []; }, configurable: true,\n" ++
    "    });\n" ++
    "  };\n" ++
    "  window.__treeProbe = () => {\n" ++
    "    const tree = document.getElementById('tree');\n" ++
    "    const s1 = document.getElementById('s1');\n" ++
    "    const s2 = document.getElementById('s2');\n" ++
    "    const nn = (n) => (n ? n.nodeName : null);\n" ++
    "    return JSON.stringify([\n" ++
    "      nn(tree.firstChild), nn(tree.lastChild),\n" ++
    "      nn(s1.nextSibling), nn(s1.previousSibling),\n" ++
    "      nn(s1.nextElementSibling), nn(s2.previousElementSibling),\n" ++
    "      nn(tree.parentNode), nn(s1.parentElement),\n" ++
    "      tree.parentNode === document.body,\n" ++
    "      s1.parentElement === tree,\n" ++
    "      document.documentElement.parentNode === document,\n" ++
    "      document.body.contains(s1),\n" ++
    "      tree.contains(document.body),\n" ++
    "      tree.contains(tree),\n" ++
    "      tree.contains(tree.firstChild),\n" ++
    "      tree.contains(null),\n" ++
    "    ]);\n" ++
    "  };\n" ++
    "  window.__treeTruth = window.__treeProbe();\n" ++
    "</script>";

const SELECTOR_PROBE: []const u8 =
    "(() => {" ++
    "  const tree = document.getElementById('tree');" ++
    "  const s1 = document.getElementById('s1');" ++
    "  const nn = (n) => (n ? n.id || n.nodeName : null);" ++
    "  const ids = (l) => Array.prototype.map.call(l, nn).join(',');" ++
    "  const err = (f) => { try { f(); return 'none'; } catch (e) { return e.name + ':' + (e instanceof DOMException); } };" ++
    "  const other = document.implementation.createHTMLDocument('o');" ++
    "  other.body.innerHTML = '<p id=\"o\" class=\"k\"><i></i></p>';" ++
    "  const op = other.getElementById('o');" ++
    "  return JSON.stringify([" ++
    "    nn(document.body), nn(document.head)," ++
    "    document.body === document.querySelector('body')," ++
    "    nn(document.getElementById('s2')), document.getElementById('') === null," ++
    "    document.getElementById('nope') === null, nn(document.getElementById(42))," ++
    "    nn(document.querySelector('#tree b')), nn(tree.querySelector('b'))," ++
    "    tree.querySelector('div') === null, nn(tree.querySelector(':scope > b'))," ++
    "    ids(document.querySelectorAll('#tree > *')), ids(tree.querySelectorAll('span, b'))," ++
    "    document.querySelectorAll('#tree > *').length," ++
    "    s1.matches('#tree > span'), s1.matches('b'), nn(s1.closest('div')), s1.closest('p') === null," ++
    "    nn(document.querySelector('svg rect'))," ++
    "    document.querySelector('span::before'), document.querySelectorAll('span::before').length," ++
    "    nn(document.querySelector({ toString() { return '#box'; } }))," ++
    "    err(() => document.querySelector('[')), err(() => s1.matches('[')), err(() => s1.closest('['))," ++
    "    document.getElementById('s1') === tree.firstElementChild," ++
    "    tree.querySelector('b') === document.getElementById('s2')," ++
    "    nn(document.querySelector.call(other, '#o')), nn(document.getElementById.call(other, 'o'))," ++
    "    ids(document.querySelectorAll.call(other, 'p, i')), nn(tree.querySelector.call(op, 'i'))," ++
    "    s1.matches.call(op, '.k'), nn(s1.closest.call(op, 'body')), s1.getAttribute.call(op, 'class')," ++
    "    s1.hasAttribute.call(op, 'class'), tree.contains.call(op, op.firstChild)," ++
    "  ]);" ++
    "})()";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_bridge_dom_fastpath] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "boa fast-path reads match native-V8 truth, and actually engage")) {
        let ok = client.setContent(FIXTURE);
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const box = document.getElementById('box');" ++
                "  const svg = box.firstElementChild;" ++
                "  const boaSide = JSON.stringify([" ++
                "    box.tagName, box.nodeName, box.nodeType, box.id, box.className," ++
                "    box.getAttribute('data-x'), box.getAttribute('DATA-X')," ++
                "    box.getAttribute('nope'), box.hasAttribute('title')," ++
                "    box.hasAttribute('nope')," ++
                "    svg.tagName, svg.getAttribute('viewBox'), svg.getAttribute('viewbox')," ++
                "  ]);" ++
                "  const b = document.getElementById('box');" ++
                "  return boaSide === window.__truth && b.getAttribute === b.getAttribute;" ++
                "})()",
            );
        }
        if (ok) {
            if (st := getFastpathStats(*client)) {
                ok = st.fast_hits > 0 && st.deopt_mask == 0 && st.revalidations > 0;
            } else ok = false;
        }
        checkCase("e2e_bridge_dom_fastpath", *passed, *failed, "boa fast-path reads match native-V8 truth, and actually engage", ok);
    }

    if (shouldRunCase(case_filter, "node-returning ops + contains match native-V8 truth, with cross-path identity")) {
        let ok = client.setContent(FIXTURE);
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const tree = document.getElementById('tree');" ++
                "  const s1 = document.getElementById('s1');" ++
                "  const s2 = document.getElementById('s2');" ++
                "  const nn = (n) => (n ? n.nodeName : null);" ++
                "  const boaSide = JSON.stringify([" ++
                "    nn(tree.firstChild), nn(tree.lastChild)," ++
                "    nn(s1.nextSibling), nn(s1.previousSibling)," ++
                "    nn(s1.nextElementSibling), nn(s2.previousElementSibling)," ++
                "    nn(tree.parentNode), nn(s1.parentElement)," ++
                "    tree.parentNode === document.body," ++
                "    s1.parentElement === tree," ++
                "    document.documentElement.parentNode === document," ++
                "    document.body.contains(s1)," ++
                "    tree.contains(document.body)," ++
                "    tree.contains(tree)," ++
                "    tree.contains(tree.firstChild)," ++
                "    tree.contains(null)," ++
                "  ]);" ++
                "  return boaSide === window.__treeTruth;" ++
                "})()",
            );
        }
        if (ok) {
            if (st := getFastpathStats(*client)) {
                ok = st.fast_hits > 0 && st.deopt_mask == 0;
            } else ok = false;
        }
        checkCase("e2e_bridge_dom_fastpath", *passed, *failed, "node-returning ops + contains match native-V8 truth, with cross-path identity", ok);
    }

    if (shouldRunCase(case_filter, "a patched dependency deopts its composite dependents")) {
        let ok = client.setContent(FIXTURE);
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const tree = document.getElementById('tree');" ++
                "  const before = tree.firstChild ? tree.firstChild.nodeName : null;" ++
                "  window.__patchChildNodes();" ++
                "  const after = tree.firstChild;" ++
                "  window.__patchByAssignment();" ++
                "  const id = tree.id;" ++
                "  return JSON.stringify([before, after === null, id]) === JSON.stringify(['#text', true, 'patched:id']);" ++
                "})()",
            );
        }
        if (ok) {
            if (st := getFastpathStats(*client)) {
                ok = (st.deopt_mask & (1 << 10)) != 0 && (st.deopt_mask & (1 << 5)) != 0;
            } else ok = false;
        }
        checkCase("e2e_bridge_dom_fastpath", *passed, *failed, "a patched dependency deopts its composite dependents", ok);
    }

    if (shouldRunCase(case_filter, "defineProperty patch from a native-V8 script deopts before any boa read")) {
        let ok = client.setContent(
            "<div id=\"d\" data-k=\"v\"></div>\n" ++
            "<script>\n" ++
            "  Object.defineProperty(Element.prototype, 'getAttribute', {\n" ++
            "    value: function (n) { return 'patched:' + n; },\n" ++
            "    writable: true, configurable: true,\n" ++
            "  });\n" ++
            "</script>",
        );
        if (ok) {
            ok = client.evalTrue("document.getElementById('d').getAttribute('k') === 'patched:k'");
        }
        if (ok) {
            if (st := getFastpathStats(*client)) {
                ok = (st.deopt_mask & 1) == 1;
            } else ok = false;
        }
        checkCase("e2e_bridge_dom_fastpath", *passed, *failed, "defineProperty patch from a native-V8 script deopts before any boa read", ok);
    }

    if (shouldRunCase(case_filter, "plain-assignment patch from a mid-eval V8 excursion deopts within the same activation")) {
        let ok = client.setContent(FIXTURE);
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const box = document.getElementById('box');" ++
                "  const before = box.getAttribute('data-x');" ++
                "  window.__patchByAssignment();" ++
                "  const after = box.getAttribute('data-x');" ++
                "  return JSON.stringify([before, after]) === JSON.stringify(['1', 'patched:data-x']);" ++
                "})()",
            );
        }
        if (ok) {
            if (st := getFastpathStats(*client)) {
                ok = (st.deopt_mask & 1) == 1;
            } else ok = false;
        }
        checkCase("e2e_bridge_dom_fastpath", *passed, *failed, "plain-assignment patch from a mid-eval V8 excursion deopts within the same activation", ok);
    }

    if (shouldRunCase(case_filter, "boa-side prototype patch deopts and sticks across evaluates")) {
        let ok = client.setContent("<div id=\"d\" data-k=\"v\"></div>");
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  Element.prototype.getAttribute = function (n) { return 'boa:' + n; };" ++
                "  return document.getElementById('d').getAttribute('k') === 'boa:k';" ++
                "})()",
            );
        }
        if (ok) {
            ok = client.evalTrue("document.getElementById('d').getAttribute('k') === 'boa:k'");
        }
        checkCase("e2e_bridge_dom_fastpath", *passed, *failed, "boa-side prototype patch deopts and sticks across evaluates", ok);
    }

    if (shouldRunCase(case_filter, "createElementNS nodes bail to the slow path with correct semantics")) {
        let ok = client.setContent("<p>x</p>");
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const el = document.createElementNS('http://www.w3.org/2000/svg', 'rect');" ++
                "  el.setAttribute('width', '5');" ++
                "  const nullNs = document.createElementNS('', 'Mixed');" ++
                "  return JSON.stringify([el.tagName, el.getAttribute('width'), nullNs.tagName]) === JSON.stringify(['rect', '5', 'Mixed']);" ++
                "})()",
            );
        }
        checkCase("e2e_bridge_dom_fastpath", *passed, *failed, "createElementNS nodes bail to the slow path with correct semantics", ok);
    }

    if (shouldRunCase(case_filter, "the fast path looks up parsed attributes by qualified name")) {
        let ok = client.setContent(
            "<svg><g id=\"u\" xlink:href=\"#legacy\" href=\"#modern\"></g></svg>\n" ++
            "<script>\n" ++
            "  window.__v8QualifiedAttrs = () => {\n" ++
            "    const el = document.getElementById('u');\n" ++
            "    return JSON.stringify([\n" ++
            "      el.getAttribute('xlink:href'), el.hasAttribute('xlink:href'),\n" ++
            "      el.getAttribute('href'), el.hasAttribute('href'),\n" ++
            "    ]);\n" ++
            "  };\n" ++
            "</script>",
        );
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const el = document.getElementById('u');" ++
                "  const boaSide = JSON.stringify([" ++
                "    el.getAttribute('xlink:href'), el.hasAttribute('xlink:href')," ++
                "    el.getAttribute('href'), el.hasAttribute('href')," ++
                "  ]);" ++
                "  const expected = JSON.stringify(['#legacy', true, '#modern', true]);" ++
                "  return boaSide === expected && window.__v8QualifiedAttrs() === expected;" ++
                "})()",
            );
        }
        if (ok) {
            if (st := getFastpathStats(*client)) {
                ok = st.has_hits_by_op;
            } else ok = false;
        }
        checkCase("e2e_bridge_dom_fastpath", *passed, *failed, "the fast path looks up parsed attributes by qualified name", ok);
    }

    if (shouldRunCase(case_filter, "selector and document ops match native-V8 truth, with cross-path identity")) {
        let html_buf: std.ArrayList(u8) = .empty;
        defer html_buf.deinit(alloc);
        html_buf.appendSlice(
            alloc,
            "<div id=\"box\" class=\"a b\"><svg viewBox=\"0 0 10 10\"><rect id=\"r\" width=\"4\"></rect></svg></div>\n" ++
            "<div id=\"tree\">t1<span id=\"s1\"></span><!--c--><b id=\"s2\"></b>t2</div>\n" ++
            "<script>window.__selTruth = ",
        ) catch {};
        html_buf.appendSlice(alloc, SELECTOR_PROBE) catch {};
        html_buf.appendSlice(alloc, ";</script>") catch {};

        let ok = client.setContent(html_buf.items);
        if (ok) {
            let expr_buf: std.ArrayList(u8) = .empty;
            defer expr_buf.deinit(alloc);
            expr_buf.appendSlice(alloc, "(") catch {};
            expr_buf.appendSlice(alloc, SELECTOR_PROBE) catch {};
            expr_buf.appendSlice(alloc, ") === window.__selTruth") catch {};
            ok = client.evalTrue(expr_buf.items);
        }
        if (ok) {
            if (st := getFastpathStats(*client)) {
                ok = st.has_hits_by_op && st.deopt_mask == 0;
            } else ok = false;
        }
        checkCase("e2e_bridge_dom_fastpath", *passed, *failed, "selector and document ops match native-V8 truth, with cross-path identity", ok);
    }

    if (shouldRunCase(case_filter, "a document method shadowed from V8 deopts the document ops")) {
        let ok = client.setContent(
            "<div id=\"d\"></div>\n" ++
            "<script>window.__shadowDoc = () => { document.getElementById = () => 'patched'; };</script>",
        );
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const before = document.getElementById('d').id;" ++
                "  window.__shadowDoc();" ++
                "  return JSON.stringify([before, document.getElementById('d')]) === JSON.stringify(['d', 'patched']);" ++
                "})()",
            );
        }
        if (ok) {
            if (st := getFastpathStats(*client)) {
                ok = (st.deopt_mask & (1 << 21)) != 0;
            } else ok = false;
        }
        checkCase("e2e_bridge_dom_fastpath", *passed, *failed, "a document method shadowed from V8 deopts the document ops", ok);
    }

    if (shouldRunCase(case_filter, "an Element.prototype.matches patch from V8 reaches boa")) {
        let ok = client.setContent(
            "<p id=\"p\"></p>\n" ++
            "<script>window.__patchMatches = () => { Element.prototype.matches = () => 'patched'; };</script>",
        );
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const p = document.getElementById('p');" ++
                "  const before = p.matches('p');" ++
                "  window.__patchMatches();" ++
                "  return JSON.stringify([before, p.matches('p')]) === JSON.stringify([true, 'patched']);" ++
                "})()",
            );
        }
        if (ok) {
            if (st := getFastpathStats(*client)) {
                ok = (st.deopt_mask & (1 << 19)) != 0;
            } else ok = false;
        }
        checkCase("e2e_bridge_dom_fastpath", *passed, *failed, "an Element.prototype.matches patch from V8 reaches boa", ok);
    }

    if (shouldRunCase(case_filter, "fast-path fallbacks still reach the real method after a GC releases the first proxy")) {
        let ok = client.setContent("<div id=\"a\" class=\"c\"><p id=\"42\">x</p></div>");
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const a = document.getElementById('a');" ++
                "  if (!a) return false;" ++
                "  document.querySelector('#a');" ++
                "  document.querySelectorAll('p');" ++
                "  a.matches('div');" ++
                "  a.closest('div');" ++
                "  a.getAttribute('class');" ++
                "  return true;" ++
                "})()",
            );
        }
        if (ok) ok = forceCollect(*client);
        if (ok) ok = client.evalContains("0", "\"value\":0");
        if (ok) ok = forceCollect(*client);
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const name = (f) => {" ++
                "    try { return ['value', String(f())]; }" ++
                "    catch (e) { return ['threw', typeof e === 'object' && e !== null ? String(Reflect.get(e, 'name')) : String(e)]; }" ++
                "  };" ++
                "  const a = () => { const el = document.getElementById('a'); if (!el) throw new Error('missing #a'); return el; };" ++
                "  const byId = (id) => Reflect.apply(document.getElementById, document, [id]);" ++
                "  const res = {" ++
                "    invalidSelector: name(() => document.querySelector('['))," ++
                "    pseudoElement: name(() => document.querySelectorAll('div::before').length)," ++
                "    numericId: name(() => byId(42)?.id)," ++
                "    invalidMatches: name(() => a().matches('['))," ++
                "    objectClosest: name(() => Reflect.apply(a().closest, a(), [{ toString: () => 'div' }])?.id)," ++
                "  };" ++
                "  return JSON.stringify(res) === JSON.stringify({" ++
                "    invalidSelector: ['threw', 'SyntaxError']," ++
                "    pseudoElement: ['value', '0']," ++
                "    numericId: ['value', '42']," ++
                "    invalidMatches: ['threw', 'SyntaxError']," ++
                "    objectClosest: ['value', 'a']," ++
                "  });" ++
                "})()",
            );
        }
        checkCase("e2e_bridge_dom_fastpath", *passed, *failed, "fast-path fallbacks still reach the real method after a GC releases the first proxy", ok);
    }

    std.debug.print("[e2e_bridge_dom_fastpath] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
