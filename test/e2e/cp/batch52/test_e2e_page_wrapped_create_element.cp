import { CdpClient, checkCase, shouldRunCase, sleepMs } from "./batch52_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_page_wrapped_create_element] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a page-wrapped createElement does not leak into the engine's own clones")) {
        const set_ok = client.setContent(
            "<!doctype html><title>t</title><p id=\"p\">x</p><script>" ++
            "  const B = document.createElement;" ++
            "  document.createElement = function (tag) {" ++
            "    const a = B.bind(document).apply(void 0, arguments);" ++
            "    if (String(tag).toLowerCase() === 'script') {" ++
            "      Object.defineProperty(a, 'src', { get() { try { return a.cloneNode().src; } catch (e) { return a.getAttribute('src') || ''; } } });" ++
            "    }" ++
            "    return a;" ++
            "  };" ++
            "  new MutationObserver((recs) => { for (const r of recs) for (const n of r.addedNodes) if (n.nodeName === 'SCRIPT') window.__seen = String(n.src); })" ++
            "    .observe(document.documentElement, { childList: true, subtree: true });" ++
            "  const s = document.createElement('script'); s.textContent = 'window.__ran = 1'; document.head.appendChild(s);" ++
            "</script>",
        );
        sleepMs(300);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const st = {" ++
            "    ran: window.__ran," ++
            "    seen: window.__seen," ++
            "    created: document.createElementNS('http://www.w3.org/1999/xhtml', 'i').nodeType," ++
            "    setAttr: (() => { const p = document.getElementById('p'); p.setAttribute('data-z', '7'); return p.getAttribute('data-z'); })()," ++
            "    width: Math.round(document.getElementById('p').getBoundingClientRect().width) > 0" ++
            "  };" ++
            "  return JSON.stringify(st) === JSON.stringify({ ran: 1, seen: '', created: 1, setAttr: '7', width: true });" ++
            "})()",
        );
        checkCase("e2e_page_wrapped_create_element", *passed, *failed, "a page-wrapped createElement does not leak into the engine's own clones", ok);
    }

    if (shouldRunCase(case_filter, "engine-built scratch and skeleton nodes skip a page-wrapped document factory")) {
        const set_ok = client.setContent("<!doctype html><title>t</title><p id=\"p\">x</p>");
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const calls = [];" ++
            "  for (const m of ['createElement', 'createElementNS', 'createTextNode', 'createComment', 'createDocumentFragment']) {" ++
            "    const orig = document[m];" ++
            "    document[m] = function () { calls.push(m); return orig.apply(this, arguments); };" ++
            "  }" ++
            "  document.getElementById('p').outerHTML = '<b id=b>y</b>';" ++
            "  document.adoptedStyleSheets = [new CSSStyleSheet()];" ++
            "  const d = document.implementation.createHTMLDocument('t');" ++
            "  const made = [d.createElement('i'), d.createElementNS('http://www.w3.org/1999/xhtml', 'u')," ++
            "    d.createTextNode('x'), d.createComment('c'), d.createDocumentFragment().cloneNode(true)].map((n) => n.nodeType);" ++
            "  const xml = document.implementation.createDocument(null, 'root', null);" ++
            "  const st = { calls, b: document.getElementById('b').textContent, title: d.title, made, root: xml.documentElement.localName };" ++
            "  return JSON.stringify(st) === JSON.stringify({ calls: [], b: 'y', title: 't', made: [1, 1, 3, 8, 11], root: 'root' });" ++
            "})()",
        );
        checkCase("e2e_page_wrapped_create_element", *passed, *failed, "engine-built scratch and skeleton nodes skip a page-wrapped document factory", ok);
    }

    std.debug.print("[e2e_page_wrapped_create_element] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
