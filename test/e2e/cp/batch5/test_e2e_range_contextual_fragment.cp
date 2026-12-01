import { CdpClient, checkCase, shouldRunCase } from "./batch5_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_range_contextual_fragment] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: Range.createContextualFragment parses in context
    if (shouldRunCase(case_filter, "range-contextual-fragment")) {
        let ok1 = false;
        const html1 =
            "<table><tbody id=tb></tbody></table><div id=d>text</div><template id=tpl></template><svg id=sv></svg><script>" ++
            "  (function () {" ++
            "    function fragmentAt(node, markup) {" ++
            "      var r = document.createRange();" ++
            "      r.setStart(node, 0);" ++
            "      return r.createContextualFragment(markup);" ++
            "    }" ++
            "    function firstName(fragment) {" ++
            "      return fragment.firstChild ? fragment.firstChild.nodeName : null;" ++
            "    }" ++
            "    var out = {};" ++
            "    var tpl = document.getElementById(\"tpl\");" ++
            "    var tplFrag = fragmentAt(tpl, \"<b>x</b>\");" ++
            "    out.template = [tplFrag.childNodes.length, firstName(tplFrag)," ++
            "      firstName(fragmentAt(tpl, \"<tr><td>x</td></tr>\"))];" ++
            "    var constructed = 0;" ++
            "    customElements.define(\"x-probe\", class extends HTMLElement {" ++
            "      constructor() { super(); constructed++; }" ++
            "    });" ++
            "    var probe = document.body.appendChild(document.createElement(\"x-probe\"));" ++
            "    var created = constructed;" ++
            "    var ceFrag = fragmentAt(probe, \"<i>c</i>\");" ++
            "    out.customElement = [created, constructed, firstName(ceFrag)];" ++
            "    var tb = document.getElementById(\"tb\");" ++
            "    var hooked = [];" ++
            "    function hookMethod(obj, name) {" ++
            "      var owner = obj;" ++
            "      while (owner && !Object.prototype.hasOwnProperty.call(owner, name)) {" ++
            "        owner = Object.getPrototypeOf(owner);" ++
            "      }" ++
            "      var orig = owner[name];" ++
            "      owner[name] = function () {" ++
            "        hooked.push(name);" ++
            "        return orig.apply(this, arguments);" ++
            "      };" ++
            "      return function () { owner[name] = orig; };" ++
            "    }" ++
            "    var unhooks = [" ++
            "      hookMethod(document.createDocumentFragment(), \"querySelectorAll\")," ++
            "      hookMethod(document.body, \"getAttribute\")," ++
            "      hookMethod(document, \"getElementById\")," ++
            "    ];" ++
            "    var origCreateElementNS = document.createElementNS;" ++
            "    var origCreateFragment = document.createDocumentFragment;" ++
            "    var innerHTMLDesc = Object.getOwnPropertyDescriptor(Element.prototype, \"innerHTML\");" ++
            "    document.createElementNS = function () {" ++
            "      hooked.push(\"createElementNS\");" ++
            "      return origCreateElementNS.apply(this, arguments);" ++
            "    };" ++
            "    document.createDocumentFragment = function () {" ++
            "      hooked.push(\"createDocumentFragment\");" ++
            "      return origCreateFragment.apply(this, arguments);" ++
            "    };" ++
            "    Object.defineProperty(Element.prototype, \"innerHTML\", {" ++
            "      configurable: true," ++
            "      get: innerHTMLDesc.get," ++
            "      set: function (v) { hooked.push(\"innerHTML\"); innerHTMLDesc.set.call(this, v); }," ++
            "    });" ++
            "    try {" ++
            "      out.hooks = [hooked, firstName(fragmentAt(tb, \"<tr id=hk><td>h</td></tr>\"))];" ++
            "    } finally {" ++
            "      unhooks.forEach(function (unhook) { unhook(); });" ++
            "      document.createElementNS = origCreateElementNS;" ++
            "      document.createDocumentFragment = origCreateFragment;" ++
            "      Object.defineProperty(Element.prototype, \"innerHTML\", innerHTMLDesc);" ++
            "    }" ++
            "    var idFrag = fragmentAt(document.body, \"<p id=cfp>x</p>\");" ++
            "    var idTarget = idFrag.firstChild;" ++
            "    document.body.appendChild(idFrag);" ++
            "    out.namedGlobal = window.cfp === idTarget;" ++
            "    var demands = 0;" ++
            "    var ksInternals = globalThis[Symbol.for(\"kitesurf.internals\")];" ++
            "    var origDemand = ksInternals.demandFontOutlines;" ++
            "    ksInternals.demandFontOutlines = function () {" ++
            "      demands++;" ++
            "      return origDemand ? origDemand.apply(this, arguments) : undefined;" ++
            "    };" ++
            "    try {" ++
            "      fragmentAt(document.body, \"<svg><text x=0 y=10>Hi</text></svg>\");" ++
            "      fragmentAt(document.getElementById(\"sv\"), \"<text x=0 y=10>Hi</text>\");" ++
            "      fragmentAt(document.body, \"<p>no svg text</p>\");" ++
            "    } finally {" ++
            "      ksInternals.demandFontOutlines = origDemand;" ++
            "    }" ++
            "    out.fontDemand = demands;" ++
            "    out.tbody = fragmentAt(document.getElementById(\"tb\"), \"<tr><td>x</td></tr>\").firstChild.nodeName;" ++
            "    out.div = fragmentAt(document.getElementById(\"d\"), \"<tr><td>x</td></tr>\").firstChild.nodeName;" ++
            "    out.text = fragmentAt(document.getElementById(\"d\").firstChild, \"<b>t</b>\").firstChild.nodeName;" ++
            "    out.documentStart = fragmentAt(document, \"<p>a</p>\").firstChild.nodeName;" ++
            "    out.htmlStart = fragmentAt(document.documentElement, \"<p>a</p>\").firstChild.nodeName;" ++
            "    var frag = fragmentAt(document.body, \"<i>1</i>2\");" ++
            "    out.shape = [frag instanceof DocumentFragment, frag.ownerDocument === document," ++
            "      frag.childNodes.length, Range.prototype.createContextualFragment.length];" ++
            "    out.nullMarkup = fragmentAt(document.body, null).textContent;" ++
            "    document.body.appendChild(fragmentAt(document.body, \"<script>window.__fragRan = 1<\\/script>\"));" ++
            "    var div = document.createElement(\"div\");" ++
            "    div.innerHTML = \"<script>window.__innerRan = 1<\\/script>\";" ++
            "    document.body.appendChild(div);" ++
            "    setTimeout(function () {" ++
            "      out.scripts = [window.__fragRan === 1, window.__innerRan === undefined];" ++
            "      globalThis.__cfReport = JSON.stringify(out);" ++
            "    }, 50);" ++
            "  })();" ++
            "</script>";

        if (client.setContent(html1)) {
            ok1 = client.evalTrue(
                "(async () => {" ++
                "  const deadline = Date.now() + 5000;" ++
                "  while (typeof globalThis.__cfReport !== 'string' && Date.now() < deadline) {" ++
                "    await new Promise(r => setTimeout(r, 10));" ++
                "  }" ++
                "  if (typeof globalThis.__cfReport !== 'string') return false;" ++
                "  const r = JSON.parse(globalThis.__cfReport);" ++
                "  return JSON.stringify(r.template) === '[1,\"B\",\"TR\"]'" ++
                "    && JSON.stringify(r.customElement) === '[1,1,\"I\"]'" ++
                "    && JSON.stringify(r.hooks) === '[[],\"TR\"]'" ++
                "    && r.namedGlobal === true" ++
                "    && r.fontDemand === 2" ++
                "    && r.tbody === 'TR'" ++
                "    && r.div === '#text'" ++
                "    && r.text === 'B'" ++
                "    && r.documentStart === 'P'" ++
                "    && r.htmlStart === 'P'" ++
                "    && JSON.stringify(r.shape) === '[true,true,2,1]'" ++
                "    && r.nullMarkup === 'null'" ++
                "    && JSON.stringify(r.scripts) === '[true,true]';" ++
                "})()",
            );
        }
        checkCase("e2e_range_contextual_fragment", *passed, *failed, "range-contextual-fragment", ok1);
    }

    std.debug.print("[e2e_range_contextual_fragment] SUMMARY: {d}/{d} passed\n", .{ passed, passed + failed });
    return failed == 0;
}
