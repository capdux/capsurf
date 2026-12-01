import { CdpClient, checkCase, shouldRunCase } from "./batch4_helpers";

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

    // Case 1: shadow DOM: attach semantics + encapsulation + scoped styles
    if (shouldRunCase(case_filter, "shadow-dom-attach-semantics-encapsulation-scoped-styles")) {
        let ok1 = false;
        const html1 =
            "<style>span { color: rgb(7, 8, 9); }</style>" ++
            "<div id=\"host\"><p id=\"light\" style=\"height: 500px;\">unslotted light content</p></div>" ++
            "<span id=\"lightspan\">light span</span>" ++
            "<div id=\"closed-host\"></div>" ++
            "<script>" ++
            "  const out = {};" ++
            "  globalThis.__ks_shadow = out;" ++
            "  try {" ++
            "    const host = document.getElementById('host');" ++
            "    const root = host.attachShadow({ mode: 'open' });" ++
            "    root.innerHTML = '<style>span { color: rgb(4, 5, 6); } .box { width: 120px; height: 40px; background: rgb(10, 20, 30); }</style>' +" ++
            "      '<span id=\"shadowspan\">shadow span</span><div class=\"box\"></div>';" ++
            "    const closed = document.getElementById('closed-host').attachShadow({ mode: 'closed' });" ++
            "    closed.innerHTML = '<span>closed content</span>';" ++
            "    out.isShadowRoot = root instanceof ShadowRoot;" ++
            "    out.hostLink = root.host === host;" ++
            "    out.shadowRootProp = host.shadowRoot === root;" ++
            "    out.closedHidden = document.getElementById('closed-host').shadowRoot === null;" ++
            "    out.closedRootUsable = closed.querySelector('span') !== null;" ++
            "    out.reattachThrows = (() => {" ++
            "      try { host.attachShadow({ mode: 'open' }); return false; }" ++
            "      catch (e) { return e.name === 'NotSupportedError'; }" ++
            "    })();" ++
            "    out.queryHidden = document.querySelector('#shadowspan') === null;" ++
            "    out.queryInside = root.querySelector('#shadowspan') !== null;" ++
            "    const sspan = root.querySelector('#shadowspan');" ++
            "    out.rootNode = !!sspan && sspan.getRootNode() === root;" ++
            "    out.composedRoot = !!sspan && sspan.getRootNode({ composed: true }) === document;" ++
            "    out.serializationHidden = !host.outerHTML.includes('shadowspan');" ++
            "    const sh = document.createElement('x-card');" ++
            "    sh.innerHTML = '<span slot=\"title\">TITLE</span><b>BODY</b>';" ++
            "    document.body.appendChild(sh);" ++
            "    const sroot = sh.attachShadow({ mode: 'open' });" ++
            "    sroot.innerHTML = '<header><slot name=\"title\"></slot></header>' +" ++
            "      '<main><slot><i>fallback</i></slot></main>' +" ++
            "      '<footer><slot name=\"empty\"><em id=\"fb\">fb-shown</em></slot></footer>';" ++
            "    const titleSlot = sroot.querySelector('slot[name=\"title\"]');" ++
            "    const mainSlot = sroot.querySelector('main slot');" ++
            "    out.slotNamed = titleSlot.assignedNodes().length === 1 && titleSlot.assignedNodes()[0] === sh.querySelector('span');" ++
            "    out.slotDefault = mainSlot.assignedElements().length === 1 && mainSlot.assignedElements()[0] === sh.querySelector('b');" ++
            "    out.slotBack = sh.querySelector('b').assignedSlot === mainSlot;" ++
            "    out.slotEmptyFallback = sroot.querySelector('slot[name=\"empty\"]').assignedNodes().length === 0;" ++
            "    out.slotchangeCount = 0;" ++
            "    mainSlot.addEventListener('slotchange', () => { out.slotchangeCount++; });" ++
            "    const late = document.createElement('u');" ++
            "    late.textContent = 'LATE';" ++
            "    sh.appendChild(late);" ++
            "    const rHost = document.createElement('div');" ++
            "    document.body.appendChild(rHost);" ++
            "    const rRoot = rHost.attachShadow({ mode: 'open' });" ++
            "    rRoot.innerHTML = '<button id=\"btn\">B</button>';" ++
            "    const btn = rRoot.querySelector('#btn');" ++
            "    let insideTarget = null, hostTarget = null, docTarget = null, docPathHasBtn = null;" ++
            "    btn.addEventListener('click', (e) => { insideTarget = e.target; });" ++
            "    rHost.addEventListener('click', (e) => { hostTarget = e.target; });" ++
            "    const docClick = (e) => { docTarget = e.target; docPathHasBtn = e.composedPath().indexOf(btn) >= 0; };" ++
            "    document.addEventListener('click', docClick);" ++
            "    btn.click();" ++
            "    document.removeEventListener('click', docClick);" ++
            "    out.retargetInside = insideTarget === btn;" ++
            "    out.retargetHost = hostTarget === rHost;" ++
            "    out.retargetDoc = docTarget === rHost;" ++
            "    out.openPathVisible = docPathHasBtn === true;" ++
            "    let escaped = false, rootSaw = false;" ++
            "    document.addEventListener('marco', () => { escaped = true; });" ++
            "    rRoot.addEventListener('marco', () => { rootSaw = true; });" ++
            "    btn.dispatchEvent(new Event('marco', { bubbles: true }));" ++
            "    out.composedFalseContained = rootSaw && !escaped;" ++
            "    const cHost = document.createElement('div');" ++
            "    document.body.appendChild(cHost);" ++
            "    const cRoot = cHost.attachShadow({ mode: 'closed' });" ++
            "    cRoot.innerHTML = '<span id=\"cs\">C</span>';" ++
            "    const cs = cRoot.querySelector('#cs');" ++
            "    let closedDocTarget = null, closedPathHidden = null;" ++
            "    const docClick2 = (e) => { closedDocTarget = e.target; closedPathHidden = e.composedPath().indexOf(cs) < 0; };" ++
            "    document.addEventListener('click', docClick2);" ++
            "    cs.click();" ++
            "    document.removeEventListener('click', docClick2);" ++
            "    out.closedRetarget = closedDocTarget === cHost;" ++
            "    out.closedPathHidden = closedPathHidden === true;" ++
            "    const sHost2 = document.createElement('div');" ++
            "    document.body.appendChild(sHost2);" ++
            "    const sRoot2 = sHost2.attachShadow({ mode: 'open' });" ++
            "    sRoot2.innerHTML = '<slot></slot>';" ++
            "    const lightB = document.createElement('b');" ++
            "    lightB.textContent = 'L';" ++
            "    sHost2.appendChild(lightB);" ++
            "    let slotSaw = false, slottedTarget = null;" ++
            "    sRoot2.querySelector('slot').addEventListener('click', (e) => { slotSaw = true; slottedTarget = e.target; });" ++
            "    lightB.click();" ++
            "    out.slottedPathThroughSlot = slotSaw;" ++
            "    out.slottedNotRetargetedInside = slottedTarget === lightB;" ++
            "    const lt = document.createElement('template');" ++
            "    lt.innerHTML = '<p>before<!--?lit$999$--></p>';" ++
            "    const tc = lt.content;" ++
            "    out.litTplChild = !!(tc && tc.childNodes.length === 1 && tc.childNodes[0].localName === 'p');" ++
            "    const tplComment = tc && tc.childNodes[0] && tc.childNodes[0].childNodes[1];" ++
            "    out.litTplMarkerData = tplComment ? String(tplComment.data) : '(missing)';" ++
            "    const lfrag = document.importNode(tc, true);" ++
            "    out.litCloneKids = lfrag ? lfrag.childNodes.length : -1;" ++
            "    const walker = document.createTreeWalker(lfrag, 129);" ++
            "    const seen = [];" ++
            "    let wn;" ++
            "    while ((wn = walker.nextNode())) {" ++
            "      seen.push(wn.nodeType === 8 ? 'c:' + wn.data : 'e:' + (wn.localName || '?'));" ++
            "    }" ++
            "    out.litWalk = seen.join('|');" ++
            "    const litHost = document.createElement('div');" ++
            "    document.body.appendChild(litHost);" ++
            "    const litRoot = litHost.attachShadow({ mode: 'open' });" ++
            "    litRoot.appendChild(lfrag);" ++
            "    const marker = (() => {" ++
            "      const p = litRoot.querySelector('p');" ++
            "      if (!p) return null;" ++
            "      for (const n of Array.from(p.childNodes)) { if (n.nodeType === 8) return n; }" ++
            "      return null;" ++
            "    })();" ++
            "    out.litMarkerInRoot = marker ? String(marker.data) : '(missing)';" ++
            "    if (marker && marker.parentNode) {" ++
            "      marker.parentNode.insertBefore(document.createTextNode('COMMITTED'), marker);" ++
            "    }" ++
            "    out.litCommitted = String(litRoot.querySelector('p') && litRoot.querySelector('p').textContent);" ++
            "  } catch (e) {" ++
            "    out.error = String((e && e.stack) || e);" ++
            "  }" ++
            "</script>";

        if (client.setContent(html1)) {
            const flags_ok = client.evalTrue(
                "(() => {" ++
                "  const f = globalThis.__ks_shadow;" ++
                "  return !!f" ++
                "    && f.litTplChild === true" ++
                "    && f.litTplMarkerData === '?lit$999$'" ++
                "    && f.litWalk === 'e:p|c:?lit$999$'" ++
                "    && f.litMarkerInRoot === '?lit$999$'" ++
                "    && f.litCommitted === 'beforeCOMMITTED'" ++
                "    && f.isShadowRoot === true" ++
                "    && f.hostLink === true" ++
                "    && f.shadowRootProp === true" ++
                "    && f.closedHidden === true" ++
                "    && f.closedRootUsable === true" ++
                "    && f.reattachThrows === true" ++
                "    && f.queryHidden === true" ++
                "    && f.queryInside === true" ++
                "    && f.rootNode === true" ++
                "    && f.composedRoot === true" ++
                "    && f.serializationHidden === true" ++
                "    && f.slotNamed === true" ++
                "    && f.slotDefault === true" ++
                "    && f.slotBack === true" ++
                "    && f.slotEmptyFallback === true" ++
                "    && f.retargetInside === true" ++
                "    && f.retargetHost === true" ++
                "    && f.retargetDoc === true" ++
                "    && f.openPathVisible === true" ++
                "    && f.composedFalseContained === true" ++
                "    && f.closedRetarget === true" ++
                "    && f.closedPathHidden === true" ++
                "    && f.slottedPathThroughSlot === true" ++
                "    && f.slottedNotRetargetedInside === true;" ++
                "})()",
            );
            const slots_styles_ok = client.evalTrue(
                "(() => {" ++
                "  const out = globalThis.__ks_shadow;" ++
                "  const card = document.querySelector('x-card');" ++
                "  const lateAssigned = card.querySelector('u').assignedSlot !== null;" ++
                "  const fallbackShown = !!card.shadowRoot.querySelector('#fb');" ++
                "  const host = document.getElementById('host');" ++
                "  const shadowSpan = host.shadowRoot.querySelector('#shadowspan');" ++
                "  const lightSpan = document.getElementById('lightspan');" ++
                "  const shadowColor = getComputedStyle(shadowSpan).color;" ++
                "  const lightColor = getComputedStyle(lightSpan).color;" ++
                "  const box = host.shadowRoot.querySelector('.box').getBoundingClientRect();" ++
                "  const hostRect = host.getBoundingClientRect();" ++
                "  return out.slotchangeCount >= 1" ++
                "    && lateAssigned === true" ++
                "    && fallbackShown === true" ++
                "    && shadowColor === 'rgb(4, 5, 6)'" ++
                "    && lightColor === 'rgb(7, 8, 9)'" ++
                "    && box.width === 120" ++
                "    && box.height === 40" ++
                "    && hostRect.height >= 40" ++
                "    && hostRect.height < 200;" ++
                "})()",
            );
            ok1 = flags_ok && slots_styles_ok;
        }
        checkCase(
            "e2e_shadow_dom",
            *passed,
            *failed,
            "shadow-dom-attach-semantics-encapsulation-scoped-styles",
            ok1,
        );
    }

    // Case 2: shadow DOM: writes to a slottable survive its slot being freed
    if (shouldRunCase(case_filter, "shadow-dom-slottable-survives-slot-freed")) {
        let ok2 = false;
        const html2 =
            "<div id=\"host\"><span id=\"s\">hi</span></div>" ++
            "<script>" ++
            "  const host = document.getElementById('host');" ++
            "  const s = document.getElementById('s');" ++
            "  const root = host.attachShadow({ mode: 'open' });" ++
            "  root.innerHTML = '<div><slot></slot></div>';" ++
            "  s.getBoundingClientRect();" ++
            "  root.textContent = '';" ++
            "  let error = null;" ++
            "  try {" ++
            "    s.setAttribute('class', 'y');" ++
            "    s.firstChild.data = 'changed';" ++
            "  } catch (e) {" ++
            "    error = String(e && e.message);" ++
            "  }" ++
            "  window.__freedSlot = { error, className: s.className, text: s.textContent };" ++
            "</script>";

        if (client.setContent(html2)) {
            ok2 = client.evalTrue(
                "(() => {" ++
                "  const r = window.__freedSlot;" ++
                "  return !!r && r.error === null && r.className === 'y' && r.text === 'changed';" ++
                "})()",
            );
        }
        checkCase(
            "e2e_shadow_dom",
            *passed,
            *failed,
            "shadow-dom-slottable-survives-slot-freed",
            ok2,
        );
    }

    std.debug.print("[e2e_shadow_dom] SUMMARY: {d}/{d} passed\n", .{ passed, passed + failed });
    return failed == 0;
}
