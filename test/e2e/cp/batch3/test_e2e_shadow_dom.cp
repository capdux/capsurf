import { CdpClient, checkCase, shouldRunCase } from "./batch3_helpers";

const SHADOW_DOM_HTML: []const u8 =
    "<style>\n" ++
    "  span { color: rgb(7, 8, 9); }\n" ++
    "</style>\n" ++
    "<div id=\"host\"><p id=\"light\" style=\"height: 500px;\">unslotted light content</p></div>\n" ++
    "<span id=\"lightspan\">light span</span>\n" ++
    "<div id=\"closed-host\"></div>\n" ++
    "<script>\n" ++
    "  const out = {};\n" ++
    "  globalThis.__ks_shadow = out;\n" ++
    "  try {\n" ++
    "    const host = document.getElementById(\"host\");\n" ++
    "    const root = host.attachShadow({ mode: \"open\" });\n" ++
    "    root.innerHTML = '<style>span { color: rgb(4, 5, 6); } .box { width: 120px; height: 40px; background: rgb(10, 20, 30); }</style>' +\n" ++
    "      '<span id=\"shadowspan\">shadow span</span><div class=\"box\"></div>';\n" ++
    "    const closed = document.getElementById(\"closed-host\").attachShadow({ mode: \"closed\" });\n" ++
    "    closed.innerHTML = \"<span>closed content</span>\";\n" ++
    "    out.isShadowRoot = root instanceof ShadowRoot;\n" ++
    "    out.hostLink = root.host === host;\n" ++
    "    out.shadowRootProp = host.shadowRoot === root;\n" ++
    "    out.closedHidden = document.getElementById(\"closed-host\").shadowRoot === null;\n" ++
    "    out.closedRootUsable = closed.querySelector(\"span\") !== null;\n" ++
    "    out.reattachThrows = (() => {\n" ++
    "      try { host.attachShadow({ mode: \"open\" }); return false; }\n" ++
    "      catch (e) { return e.name === \"NotSupportedError\"; }\n" ++
    "    })();\n" ++
    "    out.queryHidden = document.querySelector(\"#shadowspan\") === null;\n" ++
    "    out.queryInside = root.querySelector(\"#shadowspan\") !== null;\n" ++
    "    const sspan = root.querySelector(\"#shadowspan\");\n" ++
    "    out.rootNode = !!sspan && sspan.getRootNode() === root;\n" ++
    "    out.composedRoot = !!sspan && sspan.getRootNode({ composed: true }) === document;\n" ++
    "    out.serializationHidden = !host.outerHTML.includes(\"shadowspan\");\n" ++
    "    const sh = document.createElement(\"x-card\");\n" ++
    "    sh.innerHTML = '<span slot=\"title\">TITLE</span><b>BODY</b>';\n" ++
    "    document.body.appendChild(sh);\n" ++
    "    const sroot = sh.attachShadow({ mode: \"open\" });\n" ++
    "    sroot.innerHTML = '<header><slot name=\"title\"></slot></header>' +\n" ++
    "      '<main><slot><i>fallback</i></slot></main>' +\n" ++
    "      '<footer><slot name=\"empty\"><em id=\"fb\">fb-shown</em></slot></footer>';\n" ++
    "    const titleSlot = sroot.querySelector('slot[name=\"title\"]');\n" ++
    "    const mainSlot = sroot.querySelector(\"main slot\");\n" ++
    "    out.slotNamed = titleSlot.assignedNodes().length === 1 &&\n" ++
    "      titleSlot.assignedNodes()[0] === sh.querySelector(\"span\");\n" ++
    "    out.slotDefault = mainSlot.assignedElements().length === 1 &&\n" ++
    "      mainSlot.assignedElements()[0] === sh.querySelector(\"b\");\n" ++
    "    out.slotBack = sh.querySelector(\"b\").assignedSlot === mainSlot;\n" ++
    "    out.slotEmptyFallback = sroot.querySelector('slot[name=\"empty\"]').assignedNodes().length === 0;\n" ++
    "    out.slotchangeCount = 0;\n" ++
    "    mainSlot.addEventListener(\"slotchange\", () => { out.slotchangeCount++; });\n" ++
    "    const late = document.createElement(\"u\");\n" ++
    "    late.textContent = \"LATE\";\n" ++
    "    sh.appendChild(late);\n" ++
    "    const rHost = document.createElement(\"div\");\n" ++
    "    document.body.appendChild(rHost);\n" ++
    "    const rRoot = rHost.attachShadow({ mode: \"open\" });\n" ++
    "    rRoot.innerHTML = '<button id=\"btn\">B</button>';\n" ++
    "    const btn = rRoot.querySelector(\"#btn\");\n" ++
    "    let insideTarget = null, hostTarget = null, docTarget = null, docPathHasBtn = null;\n" ++
    "    btn.addEventListener(\"click\", (e) => { insideTarget = e.target; });\n" ++
    "    rHost.addEventListener(\"click\", (e) => { hostTarget = e.target; });\n" ++
    "    const docClick = (e) => { docTarget = e.target; docPathHasBtn = e.composedPath().indexOf(btn) >= 0; };\n" ++
    "    document.addEventListener(\"click\", docClick);\n" ++
    "    btn.click();\n" ++
    "    document.removeEventListener(\"click\", docClick);\n" ++
    "    out.retargetInside = insideTarget === btn;\n" ++
    "    out.retargetHost = hostTarget === rHost;\n" ++
    "    out.retargetDoc = docTarget === rHost;\n" ++
    "    out.openPathVisible = docPathHasBtn === true;\n" ++
    "    let escaped = false, rootSaw = false;\n" ++
    "    document.addEventListener(\"marco\", () => { escaped = true; });\n" ++
    "    rRoot.addEventListener(\"marco\", () => { rootSaw = true; });\n" ++
    "    btn.dispatchEvent(new Event(\"marco\", { bubbles: true }));\n" ++
    "    out.composedFalseContained = rootSaw && !escaped;\n" ++
    "    const cHost = document.createElement(\"div\");\n" ++
    "    document.body.appendChild(cHost);\n" ++
    "    const cRoot = cHost.attachShadow({ mode: \"closed\" });\n" ++
    "    cRoot.innerHTML = '<span id=\"cs\">C</span>';\n" ++
    "    const cs = cRoot.querySelector(\"#cs\");\n" ++
    "    let closedDocTarget = null, closedPathHidden = null;\n" ++
    "    const docClick2 = (e) => { closedDocTarget = e.target; closedPathHidden = e.composedPath().indexOf(cs) < 0; };\n" ++
    "    document.addEventListener(\"click\", docClick2);\n" ++
    "    cs.click();\n" ++
    "    document.removeEventListener(\"click\", docClick2);\n" ++
    "    out.closedRetarget = closedDocTarget === cHost;\n" ++
    "    out.closedPathHidden = closedPathHidden === true;\n" ++
    "    const sHost2 = document.createElement(\"div\");\n" ++
    "    document.body.appendChild(sHost2);\n" ++
    "    const sRoot2 = sHost2.attachShadow({ mode: \"open\" });\n" ++
    "    sRoot2.innerHTML = \"<slot></slot>\";\n" ++
    "    const lightB = document.createElement(\"b\");\n" ++
    "    lightB.textContent = \"L\";\n" ++
    "    sHost2.appendChild(lightB);\n" ++
    "    let slotSaw = false, slottedTarget = null;\n" ++
    "    sRoot2.querySelector(\"slot\").addEventListener(\"click\", (e) => { slotSaw = true; slottedTarget = e.target; });\n" ++
    "    lightB.click();\n" ++
    "    out.slottedPathThroughSlot = slotSaw;\n" ++
    "    out.slottedNotRetargetedInside = slottedTarget === lightB;\n" ++
    "    const lt = document.createElement(\"template\");\n" ++
    "    lt.innerHTML = \"<p>before<!--?lit$999$--></p>\";\n" ++
    "    const tc = lt.content;\n" ++
    "    out.litTplChild = !!(tc && tc.childNodes.length === 1 && tc.childNodes[0].localName === \"p\");\n" ++
    "    const tplComment = tc && tc.childNodes[0] && tc.childNodes[0].childNodes[1];\n" ++
    "    out.litTplMarkerData = tplComment ? String(tplComment.data) : \"(missing)\";\n" ++
    "    const lfrag = document.importNode(tc, true);\n" ++
    "    out.litCloneKids = lfrag ? lfrag.childNodes.length : -1;\n" ++
    "    const walker = document.createTreeWalker(lfrag, 129);\n" ++
    "    const seen = [];\n" ++
    "    let wn;\n" ++
    "    while ((wn = walker.nextNode())) {\n" ++
    "      seen.push(wn.nodeType === 8 ? \"c:\" + wn.data : \"e:\" + (wn.localName || \"?\"));\n" ++
    "    }\n" ++
    "    out.litWalk = seen.join(\"|\");\n" ++
    "    const litHost = document.createElement(\"div\");\n" ++
    "    document.body.appendChild(litHost);\n" ++
    "    const litRoot = litHost.attachShadow({ mode: \"open\" });\n" ++
    "    litRoot.appendChild(lfrag);\n" ++
    "    const marker = (() => {\n" ++
    "      const p = litRoot.querySelector(\"p\");\n" ++
    "      if (!p) return null;\n" ++
    "      for (const n of Array.from(p.childNodes)) {\n" ++
    "        if (n.nodeType === 8) return n;\n" ++
    "      }\n" ++
    "      return null;\n" ++
    "    })();\n" ++
    "    out.litMarkerInRoot = marker ? String(marker.data) : \"(missing)\";\n" ++
    "    if (marker && marker.parentNode) {\n" ++
    "      marker.parentNode.insertBefore(document.createTextNode(\"COMMITTED\"), marker);\n" ++
    "    }\n" ++
    "    out.litCommitted = String(litRoot.querySelector(\"p\") && litRoot.querySelector(\"p\").textContent);\n" ++
    "  } catch (e) {\n" ++
    "    out.error = String((e && e.stack) || e);\n" ++
    "  }\n" ++
    "</script>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_shadow_dom] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: attach semantics + encapsulation + slots + scoped styles + layout
    if (shouldRunCase(case_filter, "shadow-dom-encapsulation-slots-styles")) {
        let ok1 = false;
        if (client.setContent(SHADOW_DOM_HTML)) {
            const flags_ok = client.evalTrue(
                "(() => {" ++
                "  const f = globalThis.__ks_shadow;" ++
                "  if (!f) return false;" ++
                "  return f.litTplChild === true" ++
                "    && f.litTplMarkerData === '?lit$999$'" ++
                "    && f.litWalk === 'e:p|c:?lit$999$'" ++
                "    && f.litMarkerInRoot === '?lit$999$'" ++
                "    && f.litCommitted === 'beforeCOMMITTED'" ++
                "    && f.isShadowRoot && f.hostLink && f.shadowRootProp" ++
                "    && f.closedHidden && f.closedRootUsable && f.reattachThrows" ++
                "    && f.queryHidden && f.queryInside && f.rootNode && f.composedRoot" ++
                "    && f.serializationHidden && f.slotNamed && f.slotDefault && f.slotBack" ++
                "    && f.slotEmptyFallback && f.retargetInside && f.retargetHost && f.retargetDoc" ++
                "    && f.openPathVisible && f.composedFalseContained && f.closedRetarget" ++
                "    && f.closedPathHidden && f.slottedPathThroughSlot && f.slottedNotRetargetedInside;" ++
                "})()",
            );
            const slots_ok = client.evalTrue(
                "(() => {" ++
                "  const out = globalThis.__ks_shadow;" ++
                "  const card = document.querySelector('x-card');" ++
                "  return out && out.slotchangeCount >= 1" ++
                "    && card && card.querySelector('u').assignedSlot !== null" ++
                "    && !!card.shadowRoot.querySelector('#fb');" ++
                "})()",
            );
            const styles_ok = client.evalTrue(
                "(() => {" ++
                "  const host = document.getElementById('host');" ++
                "  const shadowSpan = host.shadowRoot.querySelector('#shadowspan');" ++
                "  const lightSpan = document.getElementById('lightspan');" ++
                "  const box = host.shadowRoot.querySelector('.box').getBoundingClientRect();" ++
                "  const hostRect = host.getBoundingClientRect();" ++
                "  return getComputedStyle(shadowSpan).color === 'rgb(4, 5, 6)'" ++
                "    && getComputedStyle(lightSpan).color === 'rgb(7, 8, 9)'" ++
                "    && box.width === 120 && box.height === 40" ++
                "    && hostRect.height >= 40 && hostRect.height < 200;" ++
                "})()",
            );
            ok1 = flags_ok && slots_ok && styles_ok;
        }
        checkCase("e2e_shadow_dom", *passed, *failed, "shadow-dom-encapsulation-slots-styles", ok1);
    }

    // Case 2: writes to a slottable survive its slot being freed
    if (shouldRunCase(case_filter, "slottable-survives-freed-slot")) {
        let ok2 = false;
        const html2 =
            "<div id=\"host\"><span id=\"s\">hi</span></div>" ++
            "<script>" ++
            "  const host = document.getElementById(\"host\");" ++
            "  const s = document.getElementById(\"s\");" ++
            "  const root = host.attachShadow({ mode: \"open\" });" ++
            "  root.innerHTML = \"<div><slot></slot></div>\";" ++
            "  s.getBoundingClientRect();" ++
            "  root.textContent = \"\";" ++
            "  let error = null;" ++
            "  try {" ++
            "    s.setAttribute(\"class\", \"y\");" ++
            "    s.firstChild.data = \"changed\";" ++
            "  } catch (e) {" ++
            "    error = String(e && e.message);" ++
            "  }" ++
            "  window.__freedSlot = JSON.stringify({ error, className: s.className, text: s.textContent });" ++
            "</script>";
        if (client.setContent(html2)) {
            ok2 = client.evalTrue(
                "(() => {" ++
                "  const r = JSON.parse(window.__freedSlot);" ++
                "  return r.error === null && r.className === 'y' && r.text === 'changed';" ++
                "})()",
            );
        }
        checkCase("e2e_shadow_dom", *passed, *failed, "slottable-survives-freed-slot", ok2);
    }

    std.debug.print("[e2e_shadow_dom] SUMMARY: {d}/{d} passed\n", .{ passed, passed + failed });
    return failed == 0;
}
