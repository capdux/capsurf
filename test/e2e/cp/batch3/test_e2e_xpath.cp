import { CdpClient, checkCase, shouldRunCase } from "./batch3_helpers";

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

    // Case 1: document.evaluate during parse and after
    if (shouldRunCase(case_filter, "xpath-evaluate-parse-and-after")) {
        let ok1 = false;
        const page1 =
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

        if (client.setContent(page1)) {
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
                "  return r.init === '/maps/preview?pb=1'" ++
                "    && r.nativeWrongAccessor === 'TypeError'" ++
                "    && JSON.stringify(r.globals) === '[\"function\",9,\"function\",\"function\"]'" ++
                "    && r.anyType === 4 && r.upperCase === 4 && r.svgUnprefixed === 0 && r.svgByLocalName === 1" ++
                "    && JSON.stringify(r.positions) === '[\"3\",\"4\"]'" ++
                "    && JSON.stringify(r.lastItem) === '[\"4\"]'" ++
                "    && JSON.stringify(r.reverseAxis) === '[\"2\"]'" ++
                "    && r.ancestor === 'nav'" ++
                "    && JSON.stringify(r.union) === '[\"h1\",\"p\"]'" ++
                "    && JSON.stringify(r.attrs) === '[\"/one\",\"/two\"]'" ++
                "    && JSON.stringify(r.attrCaseInsensitive) === '[\"Two\"]'" ++
                "    && JSON.stringify(r.textNodes) === '[\"alpha\",\"beta\"]'" ++
                "    && JSON.stringify(r.relative) === '[\"2\"]'" ++
                "    && r.parent === 'body'" ++
                "    && JSON.stringify(r.ids) === '[\"One\",\"Two\"]'" ++
                "    && r.count === 4 && r.string === 'Title  here ' && r.normalized === 'Title here'" ++
                "    && r.boolean === true && r.substring === '234' && r.translate === 'BAr'" ++
                "    && r.sum === 10 && r.arithmetic === 3.5 && r.infinity === 'Infinity'" ++
                "    && r.bigNumber === '1000000000000000000000' && r.compareSets === true" ++
                "    && r.expression === 2 && r.evaluator === 'a'" ++
                "    && JSON.stringify(r.iterator) === '[\"1\",\"2\",true,\"InvalidStateError\"]'" ++
                "    && r.syntaxError === 'SyntaxError' && r.namespaceError === 'NamespaceError'" ++
                "    && r.typeError === 'TypeError' && r.illegalConstructor === 'TypeError';" ++
                "})()",
            );
        }
        checkCase("e2e_xpath", *passed, *failed, "xpath-evaluate-parse-and-after", ok1);
    }

    // Case 2: reuse supplied XPathResult & read-only constants
    if (shouldRunCase(case_filter, "xpath-reuse-result-and-readonly-constants")) {
        let ok2 = false;
        const page2 =
            "<p id=\"first\">first</p><p id=\"second\">second</p>" ++
            "<script>" ++
            "  window.__bigintXPathType = () => {" ++
            "    try { document.evaluate(\"count(//p)\", document, null, BigInt(1), null); return \"\"; }" ++
            "    catch (error) { return error.name; }" ++
            "  };" ++
            "</script>";
        if (client.setContent(page2)) {
            const reuse_ok = client.evalTrue(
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
                "  return reused === result && result.snapshotLength === 1" ++
                "    && result.snapshotItem(0).id === 'second' && invalidResult === 'TypeError'" ++
                "    && window.__bigintXPathType() === 'TypeError'" ++
                "    && JSON.stringify(coercedTypes) === '[1,1]';" ++
                "})()",
            );
            const ro_ok = client.evalTrue(
                "(() => {" ++
                "  const res = document.evaluate('//p', document, null, XPathResult.ORDERED_NODE_SNAPSHOT_TYPE, null);" ++
                "  XPathResult.ANY_TYPE = 42;" ++
                "  res.NUMBER_TYPE = 42;" ++
                "  return res.ORDERED_NODE_SNAPSHOT_TYPE === 7 && XPathResult.prototype.FIRST_ORDERED_NODE_TYPE === 9" ++
                "    && XPathResult.ANY_TYPE === 0 && res.NUMBER_TYPE === 1;" ++
                "})()",
            );
            ok2 = reuse_ok && ro_ok;
        }
        checkCase("e2e_xpath", *passed, *failed, "xpath-reuse-result-and-readonly-constants", ok2);
    }

    // Case 3: XPathNSResolver callback semantics & XML DOMParser + SVG attributes
    if (shouldRunCase(case_filter, "xpath-nsresolver-xml-svg")) {
        let ok3 = false;
        if (client.setContent("<root></root>")) {
            const ns_ok = client.evalTrue(
                "(() => {" ++
                "  let gets = 0, calls = 0, correctThis = true, resolvedPrefix = '';" ++
                "  const lookup = function (prefix) {" ++
                "    calls++;" ++
                "    correctThis = correctThis && this === resolver;" ++
                "    resolvedPrefix = prefix;" ++
                "    return '';" ++
                "  };" ++
                "  const resolver = { get lookupNamespaceURI() { gets++; return lookup; } };" ++
                "  const evaluate = (nr) => document.evaluate('/foo:bar', document.documentElement, nr, XPathResult.ORDERED_NODE_SNAPSHOT_TYPE, null);" ++
                "  const emptyNamespace = evaluate(resolver).snapshotLength;" ++
                "  evaluate(resolver);" ++
                "  const primitiveReturns = [0, false].map((v) => evaluate(() => v).resultType);" ++
                "  const nullishErrors = [null, undefined].map((v) => { try { evaluate(() => v); return 'no error'; } catch (e) { return e.name; } });" ++
                "  let symbolError = '';" ++
                "  try { evaluate(() => Symbol('namespace')); } catch (e) { symbolError = e.name; }" ++
                "  return gets === 2 && calls === 2 && correctThis && resolvedPrefix === 'foo'" ++
                "    && emptyNamespace === 0 && JSON.stringify(primitiveReturns) === '[7,7]'" ++
                "    && JSON.stringify(nullishErrors) === '[\"NamespaceError\",\"NamespaceError\"]'" ++
                "    && symbolError === 'NamespaceError';" ++
                "})()",
            );
            const xml_ok = client.evalTrue(
                "(() => {" ++
                "  const xml = new DOMParser().parseFromString('<root><item id=\"first\"></item><item id=\"second\"></item></root>', 'text/xml');" ++
                "  const selectIds = (expr) => {" ++
                "    const r = xml.evaluate(expr, xml.documentElement, null, XPathResult.ORDERED_NODE_SNAPSHOT_TYPE, null);" ++
                "    return Array.from({ length: r.snapshotLength }, (_, i) => r.snapshotItem(i).getAttribute('id'));" ++
                "  };" ++
                "  const xml2 = new DOMParser().parseFromString('<html xmlns:p=\"urn:example\"><body><item></item></body></html>', 'text/xml');" ++
                "  const ns = [xml2.createNSResolver(xml2).lookupNamespaceURI('p'), xml2.createNSResolver(xml2.documentElement).lookupNamespaceURI('p'), xml2.createNSResolver(xml2.querySelector('item')).lookupNamespaceURI('p'), xml2.createNSResolver(xml2.querySelector('item')).lookupNamespaceURI('missing')];" ++
                "  return xml.contentType === 'text/xml'" ++
                "    && JSON.stringify(selectIds('//item')) === '[\"first\",\"second\"]'" ++
                "    && JSON.stringify(selectIds('id(\"first second\")')) === '[\"first\",\"second\"]'" ++
                "    && JSON.stringify(ns) === '[\"urn:example\",\"urn:example\",\"urn:example\",null]';" ++
                "})()",
            );
            ok3 = ns_ok && xml_ok;
        }
        checkCase("e2e_xpath", *passed, *failed, "xpath-nsresolver-xml-svg", ok3);
    }

    // Case 4: SVG namespace attribute + Object.prototype rejection + iterator paint-only vs tree change
    if (shouldRunCase(case_filter, "xpath-svg-proto-iterator-invalidation")) {
        let ok4 = false;
        const page4a = "<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\"><path id=\"target\" xlink:href=\"#source\"></path></svg>";
        let svg_ok = false;
        if (client.setContent(page4a)) {
            svg_ok = client.evalTrue(
                "(() => {" ++
                "  const path = document.querySelector('path');" ++
                "  const attr = path.getAttributeNode('xlink:href');" ++
                "  const selected = document.evaluate('//svg:path[@xlink:href]', document, (p) => p === 'xlink' ? 'http://www.w3.org/1999/xlink' : p === 'svg' ? 'http://www.w3.org/2000/svg' : null, XPathResult.FIRST_ORDERED_NODE_TYPE, null).singleNodeValue;" ++
                "  const protoErrs = ['constructor()', 'toString()', \"hasOwnProperty('x')\", '__proto__()'].map((e) => { try { document.evaluate(e, document, null, 0, null); return 'no error'; } catch (err) { return err instanceof DOMException ? err.name : 'other'; } });" ++
                "  return attr && attr.name === 'xlink:href' && attr.prefix === 'xlink' && attr.localName === 'href'" ++
                "    && attr.namespaceURI === 'http://www.w3.org/1999/xlink' && attr.value === '#source'" ++
                "    && path.getAttributeNS('http://www.w3.org/1999/xlink', 'href') === '#source'" ++
                "    && selected === path" ++
                "    && JSON.stringify(protoErrs) === '[\"SyntaxError\",\"SyntaxError\",\"SyntaxError\",\"SyntaxError\"]';" ++
                "})()",
            );
        }

        let iter_ok = false;
        const page4b = "<div style=\"height:3000px\"><ul><li>1</li><li>2</li></ul><canvas></canvas><p id=\"p\">text</p></div>";
        if (client.setContent(page4b)) {
            const setup_ok = client.evalTrue(
                "(() => {" ++
                "  window.__it = document.evaluate('//li', document, null, XPathResult.ORDERED_NODE_ITERATOR_TYPE, null);" ++
                "  document.querySelector('canvas').getContext('2d').fillRect(0, 0, 10, 10);" ++
                "  window.scrollTo(0, 200);" ++
                "  getSelection().selectAllChildren(document.getElementById('p'));" ++
                "  return true;" ++
                "})()",
            );
            if (setup_ok) {
                const vm_res = client.send(
                    "Emulation.setDeviceMetricsOverride",
                    "{\"width\":700,\"height\":500,\"deviceScaleFactor\":1,\"mobile\":false}",
                ) catch "";
                if (vm_res.len > 0) client.alloc.free(vm_res);

                iter_ok = client.evalTrue(
                    "(() => {" ++
                    "  const invalid = __it.invalidIteratorState;" ++
                    "  const txt = __it.iterateNext().textContent;" ++
                    "  const p = document.getElementById('p');" ++
                    "  window.__attr = document.evaluate('//li', document, null, XPathResult.ORDERED_NODE_ITERATOR_TYPE, null); p.setAttribute('data-x', '1');" ++
                    "  window.__data = document.evaluate('//li', document, null, XPathResult.ORDERED_NODE_ITERATOR_TYPE, null); p.firstChild.data = 'changed';" ++
                    "  window.__child = document.evaluate('//li', document, null, XPathResult.ORDERED_NODE_ITERATOR_TYPE, null); p.append('more');" ++
                    "  return invalid === false && txt === '1'" ++
                    "    && __attr.invalidIteratorState === true" ++
                    "    && __data.invalidIteratorState === true" ++
                    "    && __child.invalidIteratorState === true;" ++
                    "})()",
                );
            }
        }
        ok4 = svg_ok && iter_ok;
        checkCase("e2e_xpath", *passed, *failed, "xpath-svg-proto-iterator-invalidation", ok4);
    }

    std.debug.print("[e2e_xpath] SUMMARY: {d}/{d} passed\n", .{ passed, passed + failed });
    return failed == 0;
}
