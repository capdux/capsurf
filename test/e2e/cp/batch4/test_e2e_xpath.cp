import { CdpClient, checkCase, shouldRunCase } from "./batch4_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_xpath] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: document.evaluate answers as Chrome does, during parse and after
    if (shouldRunCase(case_filter, "xpath-document-evaluate-parse-and-after")) {
        let ok1 = false;
        const page =
            "<!doctype html><html><head><title>XPath</title>" ++
            "<link rel=\"stylesheet\" href=\"/a.css\"><link as=\"fetch\" rel=\"preload\" href=\"/maps/preview?pb=1\">" ++
            "<script>" ++
            "  window.__init = document.evaluate(\"//link[@as='fetch' and @rel='preload']\", document.head, null," ++
            "    XPathResult.FIRST_ORDERED_NODE_TYPE, null).singleNodeValue.getAttribute(\"href\");" ++
            "  try { document.evaluate(\"//li\", document, null, XPathResult.NUMBER_TYPE, null).singleNodeValue; window.__native = \"no error\"; }" ++
            "  catch (e) { window.__native = e.name; }" ++
            "</script></head>" ++
            "<body><h1 id=\"top\">Title  here </h1>" ++
            "<nav><a href=\"/one\" id=\"b\">One</a> <a HREF=\"/two\" id=\"c\">Two</a></nav>" ++
            "<ul id=\"list\"><li>1</li><li>2</li><li>3</li><li>4</li></ul>" ++
            "<p>alpha<!-- note -->beta</p>" ++
            "<svg><circle r=\"1\"></circle></svg>" ++
            "</body></html>";

        if (client.setContent(page)) {
            ok1 = client.evalTrue(
                "(() => {" ++
                "  const X = XPathResult;" ++
                "  const ev = (e, t = 0, ctx = document) => document.evaluate(e, ctx, null, t, null);" ++
                "  const snap = (e, ctx) => { const r = ev(e, X.ORDERED_NODE_SNAPSHOT_TYPE, ctx); return Array.from({ length: r.snapshotLength }, (_, i) => r.snapshotItem(i)); };" ++
                "  const text = (nodes) => nodes.map((n) => n.nodeType === 2 ? n.value : n.textContent);" ++
                "  const err = (f) => { try { f(); return 'no error'; } catch (e) { return e.name; } };" ++
                "  const it = ev('//li', X.ORDERED_NODE_ITERATOR_TYPE);" ++
                "  const first = it.iterateNext().textContent;" ++
                "  const second = it.iterateNext().textContent;" ++
                "  document.getElementById('list').appendChild(document.createElement('li'));" ++
                "  const invalid = it.invalidIteratorState;" ++
                "  const afterMutation = err(() => it.iterateNext());" ++
                "  document.getElementById('list').lastChild.remove();" ++
                "  const r = {" ++
                "    init: window.__init," ++
                "    nativeWrongAccessor: window.__native," ++
                "    globals: [typeof XPathResult, X.FIRST_ORDERED_NODE_TYPE, typeof XPathEvaluator, typeof XPathExpression]," ++
                "    anyType: ev('//li').resultType," ++
                "    upperCase: snap('//LI').length," ++
                "    svgUnprefixed: snap('//svg').length," ++
                "    svgByLocalName: snap(\"//*[local-name()='svg']\").length," ++
                "    positions: text(snap('//li[position() > 2]'))," ++
                "    lastItem: text(snap('//li[last()]'))," ++
                "    reverseAxis: text(snap('//li[3]/preceding-sibling::li[1]'))," ++
                "    ancestor: snap('//a[1]/ancestor::*[1]')[0].localName," ++
                "    union: snap('//p | //h1').map((n) => n.localName)," ++
                "    attrs: text(snap('//a/@href'))," ++
                "    attrCaseInsensitive: text(snap(\"//a[@HREF='/two']\"))," ++
                "    textNodes: text(snap('//p/text()'))," ++
                "    relative: text(snap('li[2]', document.getElementById('list')))," ++
                "    parent: snap('..', document.getElementById('list'))[0].localName," ++
                "    ids: text(snap(\"id('c b')\"))," ++
                "    count: ev('count(//li)', X.NUMBER_TYPE).numberValue," ++
                "    string: ev('string(//h1)', X.STRING_TYPE).stringValue," ++
                "    normalized: ev('normalize-space(//h1)', X.STRING_TYPE).stringValue," ++
                "    boolean: ev('boolean(//nav) and not(//table)', X.BOOLEAN_TYPE).booleanValue," ++
                "    substring: ev(\"substring('12345', 1.5, 2.6)\", X.STRING_TYPE).stringValue," ++
                "    translate: ev(\"translate('bar', 'abc', 'ABC')\", X.STRING_TYPE).stringValue," ++
                "    sum: ev('sum(//li)', X.NUMBER_TYPE).numberValue," ++
                "    arithmetic: ev('7 mod 3 + 2 * 3 div 4 - -1', X.NUMBER_TYPE).numberValue," ++
                "    infinity: ev('string(1 div 0)', X.STRING_TYPE).stringValue," ++
                "    bigNumber: ev('string(1000000 * 1000000 * 1000000000)', X.STRING_TYPE).stringValue," ++
                "    compareSets: ev('//li = 3', X.BOOLEAN_TYPE).booleanValue," ++
                "    expression: document.createExpression('//a').evaluate(document, X.ORDERED_NODE_SNAPSHOT_TYPE).snapshotLength," ++
                "    evaluator: new XPathEvaluator().evaluate('name(//nav/*[2])', document, null, X.STRING_TYPE, null).stringValue," ++
                "    iterator: [first, second, invalid, afterMutation]," ++
                "    syntaxError: err(() => ev('//['))," ++
                "    namespaceError: err(() => ev('//x:y'))," ++
                "    typeError: err(() => ev('count(//li)', X.ORDERED_NODE_SNAPSHOT_TYPE))," ++
                "    illegalConstructor: err(() => new XPathResult())," ++
                "  };" ++
                "  const exp = {" ++
                "    init: '/maps/preview?pb=1'," ++
                "    nativeWrongAccessor: 'TypeError'," ++
                "    globals: ['function', 9, 'function', 'function']," ++
                "    anyType: 4," ++
                "    upperCase: 4," ++
                "    svgUnprefixed: 0," ++
                "    svgByLocalName: 1," ++
                "    positions: ['3', '4']," ++
                "    lastItem: ['4']," ++
                "    reverseAxis: ['2']," ++
                "    ancestor: 'nav'," ++
                "    union: ['h1', 'p']," ++
                "    attrs: ['/one', '/two']," ++
                "    attrCaseInsensitive: ['Two']," ++
                "    textNodes: ['alpha', 'beta']," ++
                "    relative: ['2']," ++
                "    parent: 'body'," ++
                "    ids: ['One', 'Two']," ++
                "    count: 4," ++
                "    string: 'Title  here '," ++
                "    normalized: 'Title here'," ++
                "    boolean: true," ++
                "    substring: '234'," ++
                "    translate: 'BAr'," ++
                "    sum: 10," ++
                "    arithmetic: 3.5," ++
                "    infinity: 'Infinity'," ++
                "    bigNumber: '1000000000000000000000'," ++
                "    compareSets: true," ++
                "    expression: 2," ++
                "    evaluator: 'a'," ++
                "    iterator: ['1', '2', true, 'InvalidStateError']," ++
                "    syntaxError: 'SyntaxError'," ++
                "    namespaceError: 'NamespaceError'," ++
                "    typeError: 'TypeError'," ++
                "    illegalConstructor: 'TypeError'," ++
                "  };" ++
                "  return JSON.stringify(r) === JSON.stringify(exp);" ++
                "})()",
            );
        }
        checkCase("e2e_xpath", *passed, *failed, "xpath-document-evaluate-parse-and-after", ok1);
    }

    // Case 2: document.evaluate reuses a supplied XPathResult
    if (shouldRunCase(case_filter, "xpath-reuse-supplied-result")) {
        let ok2 = false;
        const html2 =
            "<p id=\"first\">first</p><p id=\"second\">second</p>" ++
            "<script>" ++
            "  window.__bigintXPathType = () => {" ++
            "    try {" ++
            "      document.evaluate('count(//p)', document, null, BigInt(1), null);" ++
            "      return '';" ++
            "    } catch (error) {" ++
            "      return error.name;" ++
            "    }" ++
            "  };" ++
            "</script>";

        if (client.setContent(html2)) {
            ok2 = client.evalTrue(
                "(() => {" ++
                "  const result = document.evaluate('//p', document, null, XPathResult.ORDERED_NODE_SNAPSHOT_TYPE, null);" ++
                "  const reused = document.evaluate(\"//p[@id='second']\", document, null, XPathResult.ORDERED_NODE_SNAPSHOT_TYPE, result);" ++
                "  let invalidResult = '';" ++
                "  try { document.evaluate('//p', document, null, XPathResult.ORDERED_NODE_SNAPSHOT_TYPE, {}); }" ++
                "  catch (error) { invalidResult = error.name; }" ++
                "  const coercedTypes = [" ++
                "    document.evaluate('count(//p)', document, null, 1.9, null).resultType," ++
                "    document.evaluate('count(//p)', document, null, 65536, null).resultType," ++
                "  ];" ++
                "  const actual = {" ++
                "    sameObject: reused === result," ++
                "    snapshotLength: result.snapshotLength," ++
                "    secondId: result.snapshotItem(0) ? result.snapshotItem(0).id : null," ++
                "    invalidResult," ++
                "    coercedTypes," ++
                "    bigintType: window.__bigintXPathType()," ++
                "  };" ++
                "  const exp = {" ++
                "    sameObject: true," ++
                "    snapshotLength: 1," ++
                "    secondId: 'second'," ++
                "    invalidResult: 'TypeError'," ++
                "    coercedTypes: [1, 1]," ++
                "    bigintType: 'TypeError'," ++
                "  };" ++
                "  return JSON.stringify(actual) === JSON.stringify(exp);" ++
                "})()",
            );
        }
        checkCase("e2e_xpath", *passed, *failed, "xpath-reuse-supplied-result", ok2);
    }

    // Case 3: XPathResult constants are read-only on the interface and its prototype
    if (shouldRunCase(case_filter, "xpath-result-readonly-constants")) {
        let ok3 = false;
        if (client.setContent("<ul><li>1</li></ul>")) {
            ok3 = client.evalTrue(
                "(() => {" ++
                "  const res = document.evaluate('//li', document, null, XPathResult.ORDERED_NODE_SNAPSHOT_TYPE, null);" ++
                "  XPathResult.ANY_TYPE = 42;" ++
                "  res.NUMBER_TYPE = 42;" ++
                "  const r = [res.ORDERED_NODE_SNAPSHOT_TYPE, XPathResult.prototype.FIRST_ORDERED_NODE_TYPE, XPathResult.ANY_TYPE, res.NUMBER_TYPE];" ++
                "  return JSON.stringify(r) === '[7,9,0,1]';" ++
                "})()",
            );
        }
        checkCase("e2e_xpath", *passed, *failed, "xpath-result-readonly-constants", ok3);
    }

    // Case 4: XPathNSResolver preserves callback semantics and converts return values
    if (shouldRunCase(case_filter, "xpath-ns-resolver-callback-semantics")) {
        let ok4 = false;
        if (client.setContent("<root></root>")) {
            ok4 = client.evalTrue(
                "(() => {" ++
                "  let gets = 0, calls = 0, correctThis = true, resolvedPrefix = '';" ++
                "  const lookup = function (prefix) {" ++
                "    calls++;" ++
                "    correctThis = correctThis && this === resolver;" ++
                "    resolvedPrefix = prefix;" ++
                "    return '';" ++
                "  };" ++
                "  const resolver = { get lookupNamespaceURI() { gets++; return lookup; } };" ++
                "  const ev = (nsr) => document.evaluate('/foo:bar', document.documentElement, nsr, XPathResult.ORDERED_NODE_SNAPSHOT_TYPE, null);" ++
                "  const emptyNamespace = ev(resolver).snapshotLength;" ++
                "  ev(resolver);" ++
                "  const primitiveReturns = [0, false].map((v) => ev(() => v).resultType);" ++
                "  const nullishErrors = [null, undefined].map((v) => { try { ev(() => v); return 'no error'; } catch (e) { return e.name; } });" ++
                "  let symbolError = '';" ++
                "  try { ev(() => Symbol('namespace')); } catch (e) { symbolError = e.name; }" ++
                "  const actual = { gets, calls, correctThis, resolvedPrefix, emptyNamespace, primitiveReturns, nullishErrors, symbolError };" ++
                "  const exp = { gets: 2, calls: 2, correctThis: true, resolvedPrefix: 'foo', emptyNamespace: 0, primitiveReturns: [7, 7], nullishErrors: ['NamespaceError', 'NamespaceError'], symbolError: 'NamespaceError' };" ++
                "  return JSON.stringify(actual) === JSON.stringify(exp);" ++
                "})()",
            );
        }
        checkCase("e2e_xpath", *passed, *failed, "xpath-ns-resolver-callback-semantics", ok4);
    }

    // Case 5: XPath id() searches the parsed XML document tree
    if (shouldRunCase(case_filter, "xpath-id-searches-parsed-xml")) {
        let ok5 = false;
        if (client.setContent("<div></div>")) {
            ok5 = client.evalTrue(
                "(() => {" ++
                "  const xml = new DOMParser().parseFromString('<root><item id=\"first\"></item><item id=\"second\"></item></root>', 'text/xml');" ++
                "  const selectIds = (expr) => {" ++
                "    const res = xml.evaluate(expr, xml.documentElement, null, XPathResult.ORDERED_NODE_SNAPSHOT_TYPE, null);" ++
                "    return Array.from({ length: res.snapshotLength }, (_, i) => { const n = res.snapshotItem(i); return n ? n.getAttribute('id') : null; });" ++
                "  };" ++
                "  const actual = { contentType: xml.contentType, treeIds: selectIds('//item'), idIds: selectIds('id(\"first second\")') };" ++
                "  const exp = { contentType: 'text/xml', treeIds: ['first', 'second'], idIds: ['first', 'second'] };" ++
                "  return JSON.stringify(actual) === JSON.stringify(exp);" ++
                "})()",
            );
        }
        checkCase("e2e_xpath", *passed, *failed, "xpath-id-searches-parsed-xml", ok5);
    }

    // Case 6: DOMParser XPath resolvers resolve parsed namespace declarations
    if (shouldRunCase(case_filter, "xpath-domparser-ns-resolvers")) {
        let ok6 = false;
        if (client.setContent("<div></div>")) {
            ok6 = client.evalTrue(
                "(() => {" ++
                "  const xml = new DOMParser().parseFromString('<html xmlns:p=\"urn:example\"><body><item></item></body></html>', 'text/xml');" ++
                "  const root = xml.documentElement;" ++
                "  const item = xml.querySelector('item');" ++
                "  if (!root || !item) return false;" ++
                "  const ns = [" ++
                "    xml.createNSResolver(xml).lookupNamespaceURI('p')," ++
                "    xml.createNSResolver(root).lookupNamespaceURI('p')," ++
                "    xml.createNSResolver(item).lookupNamespaceURI('p')," ++
                "    xml.createNSResolver(item).lookupNamespaceURI('missing')," ++
                "  ];" ++
                "  return JSON.stringify(ns) === '[\"urn:example\",\"urn:example\",\"urn:example\",null]';" ++
                "})()",
            );
        }
        checkCase("e2e_xpath", *passed, *failed, "xpath-domparser-ns-resolvers", ok6);
    }

    // Case 7: HTML-parsed SVG attributes retain their namespace in XPath
    if (shouldRunCase(case_filter, "xpath-html-parsed-svg-attr-namespace")) {
        let ok7 = false;
        const html7 = "<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\"><path id=\"target\" xlink:href=\"#source\"></path></svg>";
        if (client.setContent(html7)) {
            ok7 = client.evalTrue(
                "(() => {" ++
                "  const path = document.querySelector('path');" ++
                "  const attr = path.getAttributeNode('xlink:href');" ++
                "  const selected = document.evaluate('//svg:path[@xlink:href]', document, (prefix) => prefix === 'xlink' ? 'http://www.w3.org/1999/xlink' : prefix === 'svg' ? 'http://www.w3.org/2000/svg' : null, XPathResult.FIRST_ORDERED_NODE_TYPE, null).singleNodeValue;" ++
                "  const actual = { attr: attr && [attr.name, attr.prefix, attr.localName, attr.namespaceURI, attr.value], value: path.getAttributeNS('http://www.w3.org/1999/xlink', 'href'), selectedPath: selected === path };" ++
                "  const exp = { attr: ['xlink:href', 'xlink', 'href', 'http://www.w3.org/1999/xlink', '#source'], value: '#source', selectedPath: true };" ++
                "  return JSON.stringify(actual) === JSON.stringify(exp);" ++
                "})()",
            );
        }
        checkCase("e2e_xpath", *passed, *failed, "xpath-html-parsed-svg-attr-namespace", ok7);
    }

    // Case 8: an Object.prototype member name is not an XPath function
    if (shouldRunCase(case_filter, "xpath-object-prototype-not-function")) {
        let ok8 = false;
        if (client.setContent("<ul><li>1</li></ul>")) {
            ok8 = client.evalTrue(
                "(() => {" ++
                "  const r = ['constructor()', 'toString()', \"hasOwnProperty('x')\", '__proto__()'].map((e) => {" ++
                "    try { document.evaluate(e, document, null, 0, null); return 'no error'; }" ++
                "    catch (err) { return err instanceof DOMException ? err.name : 'not a DOMException: ' + err; }" ++
                "  });" ++
                "  return JSON.stringify(r) === '[\"SyntaxError\",\"SyntaxError\",\"SyntaxError\",\"SyntaxError\"]';" ++
                "})()",
            );
        }
        checkCase("e2e_xpath", *passed, *failed, "xpath-object-prototype-not-function", ok8);
    }

    // Case 9: an XPath iterator survives paint-only changes and dies on a tree change
    if (shouldRunCase(case_filter, "xpath-iterator-paint-vs-tree-change")) {
        let ok9 = false;
        const html9 = "<div style=\"height:3000px\"><ul><li>1</li><li>2</li></ul><canvas></canvas><p id=\"p\">text</p></div>";
        if (client.setContent(html9)) {
            const step1 = client.evalTrue(
                "(() => {" ++
                "  window.__it = document.evaluate('//li', document, null, XPathResult.ORDERED_NODE_ITERATOR_TYPE, null);" ++
                "  document.querySelector('canvas').getContext('2d').fillRect(0, 0, 10, 10);" ++
                "  window.scrollTo(0, 200);" ++
                "  getSelection().selectAllChildren(document.getElementById('p'));" ++
                "  return true;" ++
                "})()",
            );
            const vp_ok = client.setViewport(700, 500);
            const step2 = client.evalTrue(
                "(() => {" ++
                "  const invalid = __it.invalidIteratorState;" ++
                "  let paintOnly;" ++
                "  try { paintOnly = [invalid, __it.iterateNext().textContent]; } catch (e) { paintOnly = [invalid, e.name]; }" ++
                "  const p = document.getElementById('p');" ++
                "  window.__attr = document.evaluate('//li', document, null, XPathResult.ORDERED_NODE_ITERATOR_TYPE, null); p.setAttribute('data-x', '1');" ++
                "  window.__data = document.evaluate('//li', document, null, XPathResult.ORDERED_NODE_ITERATOR_TYPE, null); p.firstChild.data = 'changed';" ++
                "  window.__child = document.evaluate('//li', document, null, XPathResult.ORDERED_NODE_ITERATOR_TYPE, null); p.append('more');" ++
                "  const treeChanges = [__attr.invalidIteratorState, __data.invalidIteratorState, __child.invalidIteratorState];" ++
                "  return JSON.stringify({ paintOnly, treeChanges }) === JSON.stringify({ paintOnly: [false, '1'], treeChanges: [true, true, true] });" ++
                "})()",
            );
            ok9 = step1 && vp_ok && step2;
        }
        checkCase("e2e_xpath", *passed, *failed, "xpath-iterator-paint-vs-tree-change", ok9);
    }

    std.debug.print("[e2e_xpath] SUMMARY: {d}/{d} passed\n", .{ passed, passed + failed });
    return failed == 0;
}
