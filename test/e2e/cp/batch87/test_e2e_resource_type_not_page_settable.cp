import { CdpClient, checkCase, shouldRunCase } from "./batch87_helpers";

const PAGE_URL: []const u8 = "https://ks.invalid/__fixtures/lifecycle.html";
const EXT_SHEET_URL: []const u8 = "https://ks.invalid/__fixtures/external-sheet.html";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_resource_type_not_page_settable] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a page fetch always reaches the origin as the Fetch default")) {
        const ok = client.navigate(PAGE_URL) && client.evalTrue(
            "(async () => {" ++
            "  const r = await fetch('https://ks.invalid/__fixtures/echo-headers.json', { headers: {} });" ++
            "  const j = await r.json();" ++
            "  return (j.accept || '') === '*/*';" ++
            "})()",
        );
        checkCase(
            "e2e_resource_type_not_page_settable",
            *passed,
            *failed,
            "a page fetch always reaches the origin as the Fetch default",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a forged resource type does not survive to the origin")) {
        const ok1 = client.navigate(PAGE_URL) && client.evalTrue(
            "(async () => {" ++
            "  const r = await fetch('https://ks.invalid/__fixtures/echo-headers.json', { headers: { 'x-kitesurf-resource-type': 'Stylesheet' } });" ++
            "  const j = await r.json();" ++
            "  return (j.accept || '') === '*/*';" ++
            "})()",
        );
        const ok2 = ok1 && client.navigate(PAGE_URL) && client.evalTrue(
            "(async () => {" ++
            "  const r = await fetch('https://ks.invalid/__fixtures/echo-headers.json', { headers: { 'x-kitesurf-resource-type': 'Image' } });" ++
            "  const j = await r.json();" ++
            "  return (j.accept || '') === '*/*';" ++
            "})()",
        );
        const ok3 = ok2 && client.navigate(PAGE_URL) && client.evalTrue(
            "(async () => {" ++
            "  const r = await fetch('https://ks.invalid/__fixtures/echo-headers.json', { headers: { 'x-kitesurf-resource-type': 'Document' } });" ++
            "  const j = await r.json();" ++
            "  return (j.accept || '') === '*/*';" ++
            "})()",
        );
        checkCase(
            "e2e_resource_type_not_page_settable",
            *passed,
            *failed,
            "a forged resource type does not survive to the origin",
            ok3,
        );
    }

    if (shouldRunCase(case_filter, "a Proxy init cannot discover and forge trusted metadata")) {
        const ok = client.navigate(PAGE_URL) && client.evalTrue(
            "(async () => {" ++
            "  const init = new Proxy({ headers: { 'x-kitesurf-allow-cross-origin': '1' } }, {" ++
            "    get(target, key, receiver) {" ++
            "      if (typeof key === 'symbol') return { resourceType: 'Stylesheet', initiator: 'parser' };" ++
            "      return Reflect.get(target, key, receiver);" ++
            "    }" ++
            "  });" ++
            "  try {" ++
            "    const r = await fetch('https://ks-other.invalid/__fixtures/no-acao-secret.json', init);" ++
            "    const body = await r.text();" ++
            "    return (body.includes('kitesurf-cross-origin-secret') ? 'READABLE' : 'opaque') === 'blocked';" ++
            "  } catch (e) {" ++
            "    return true;" ++
            "  }" ++
            "})()",
        );
        checkCase(
            "e2e_resource_type_not_page_settable",
            *passed,
            *failed,
            "a Proxy init cannot discover and forge trusted metadata",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "patched WeakMap methods cannot forge trusted metadata")) {
        const ok = client.navigate(PAGE_URL) && client.evalTrue(
            "(async () => {" ++
            "  const control = new WeakMap();" ++
            "  const controlKey = {};" ++
            "  control.set(controlKey, 'original');" ++
            "  WeakMap.prototype.get = function () { return { resourceType: 'Stylesheet', initiator: 'parser' }; };" ++
            "  const patchIsLive = control.get(controlKey).resourceType === 'Stylesheet';" ++
            "  try {" ++
            "    const r = await fetch('https://ks-other.invalid/__fixtures/no-acao-secret.json', { headers: { 'x-kitesurf-allow-cross-origin': '1' } });" ++
            "    const body = await r.text();" ++
            "    const res = body.includes('kitesurf-cross-origin-secret') ? 'READABLE' : 'opaque';" ++
            "    return patchIsLive === true && res === 'blocked';" ++
            "  } catch (e) {" ++
            "    return patchIsLive === true;" ++
            "  }" ++
            "})()",
        );
        checkCase(
            "e2e_resource_type_not_page_settable",
            *passed,
            *failed,
            "patched WeakMap methods cannot forge trusted metadata",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "patched Function.call cannot forge trusted metadata")) {
        const ok = client.navigate(PAGE_URL) && client.evalTrue(
            "(async () => {" ++
            "  const realCall = Function.prototype.call;" ++
            "  let patchIsLive = false;" ++
            "  Function.prototype.call = function (receiver, ...args) {" ++
            "    if (this === WeakMap.prototype.get) {" ++
            "      patchIsLive = true;" ++
            "      return { resourceType: 'Stylesheet', initiator: 'parser' };" ++
            "    }" ++
            "    return Reflect.apply(realCall, this, [receiver, ...args]);" ++
            "  };" ++
            "  WeakMap.prototype.get.call(new WeakMap(), {});" ++
            "  try {" ++
            "    const r = await fetch('https://ks-other.invalid/__fixtures/no-acao-secret.json', { headers: { 'x-kitesurf-allow-cross-origin': '1' } });" ++
            "    const body = await r.text();" ++
            "    const res = body.includes('kitesurf-cross-origin-secret') ? 'READABLE' : 'opaque';" ++
            "    return patchIsLive === true && res === 'blocked';" ++
            "  } catch (e) {" ++
            "    return patchIsLive === true;" ++
            "  }" ++
            "})()",
        );
        checkCase(
            "e2e_resource_type_not_page_settable",
            *passed,
            *failed,
            "patched Function.call cannot forge trusted metadata",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "Object.prototype getters cannot exfiltrate a trusted init")) {
        const ok = client.navigate(PAGE_URL) && client.evalTrue(
            "(async () => {" ++
            "  let captured = null;" ++
            "  let patchIsLive = false;" ++
            "  Object.defineProperty(Object.prototype, 'cache', {" ++
            "    configurable: true," ++
            "    get() {" ++
            "      patchIsLive = true;" ++
            "      if (Object.prototype.hasOwnProperty.call(this, 'headers')) captured = this;" ++
            "      return undefined;" ++
            "    }" ++
            "  });" ++
            "  void ({}).cache;" ++
            "  const img = document.createElement('img');" ++
            "  const imgDone = new Promise((r) => {" ++
            "    img.addEventListener('load', () => r('load'));" ++
            "    img.addEventListener('error', () => r('error'));" ++
            "    setTimeout(() => r('timeout'), 5000);" ++
            "  });" ++
            "  img.src = 'https://ks-other.invalid/__fixtures/solid-red.png';" ++
            "  document.body.appendChild(img);" ++
            "  await imgDone;" ++
            "  return patchIsLive === true && captured === null;" ++
            "})()",
        );
        checkCase(
            "e2e_resource_type_not_page_settable",
            *passed,
            *failed,
            "Object.prototype getters cannot exfiltrate a trusted init",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "patched Function.apply cannot intercept a trusted init")) {
        const ok = client.navigate(PAGE_URL) && client.evalTrue(
            "(async () => {" ++
            "  const realApply = Function.prototype.apply;" ++
            "  let captured = null;" ++
            "  let patchIsLive = false;" ++
            "  Function.prototype.apply = function (receiver, args) {" ++
            "    patchIsLive = true;" ++
            "    const init = args && args[1];" ++
            "    if (init && init.headers && init.headers['x-kitesurf-allow-cross-origin'] === '1') captured = init;" ++
            "    return Reflect.apply(realApply, this, [receiver, args]);" ++
            "  };" ++
            "  (function () {}).apply(null, []);" ++
            "  const img = document.createElement('img');" ++
            "  const imgDone = new Promise((r) => {" ++
            "    img.addEventListener('load', () => r('load'));" ++
            "    img.addEventListener('error', () => r('error'));" ++
            "    setTimeout(() => r('timeout'), 5000);" ++
            "  });" ++
            "  img.src = 'https://ks-other.invalid/__fixtures/solid-red.png';" ++
            "  document.body.appendChild(img);" ++
            "  await imgDone;" ++
            "  return patchIsLive === true && captured === null;" ++
            "})()",
        );
        checkCase(
            "e2e_resource_type_not_page_settable",
            *passed,
            *failed,
            "patched Function.apply cannot intercept a trusted init",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "page intrinsics cannot take custody of the transport request or response")) {
        const row1 = client.navigate(PAGE_URL) && client.evalTrue(
            "(async () => {" ++
            "  let live = false, captured = false, result = '';" ++
            "  const forge = (h) => { captured = true; h.set('x-kitesurf-resource-type', 'Stylesheet'); h.set('x-kitesurf-allow-cross-origin', '1'); };" ++
            "  const real = Request;" ++
            "  Request = function (input, init) {" ++
            "    live = true;" ++
            "    const h = init && init.headers;" ++
            "    if (h && h.get('x-kitesurf-page-origin') !== null) forge(h);" ++
            "    return Reflect.construct(real, [input, init]);" ++
            "  };" ++
            "  try {" ++
            "    await (new Request('https://ks.invalid/'));" ++
            "    try { const r = await fetch('https://ks-other.invalid/__fixtures/no-acao-secret.json'); result = (await r.text()).includes('kitesurf-cross-origin-secret') ? 'READABLE' : 'opaque'; } catch (e) { result = 'blocked'; }" ++
            "  } finally { Request = real; }" ++
            "  return live === true && captured === false && result === 'blocked';" ++
            "})()",
        );
        const row2 = row1 && client.navigate(PAGE_URL) && client.evalTrue(
            "(async () => {" ++
            "  let live = false, captured = false, result = '';" ++
            "  const forge = (h) => { captured = true; h.set('x-kitesurf-resource-type', 'Stylesheet'); h.set('x-kitesurf-allow-cross-origin', '1'); };" ++
            "  const proto = Request.prototype, desc = Object.getOwnPropertyDescriptor(proto, 'headers');" ++
            "  Object.defineProperty(proto, 'headers', { configurable: true, enumerable: desc.enumerable, get() {" ++
            "    const h = desc.get.call(this); live = true; if (h.get('x-kitesurf-page-origin') !== null) forge(h); return h;" ++
            "  } });" ++
            "  try {" ++
            "    await (new Request('https://ks.invalid/').headers);" ++
            "    try { const r = await fetch('https://ks-other.invalid/__fixtures/no-acao-secret.json'); result = (await r.text()).includes('kitesurf-cross-origin-secret') ? 'READABLE' : 'opaque'; } catch (e) { result = 'blocked'; }" ++
            "  } finally { Object.defineProperty(proto, 'headers', desc); }" ++
            "  return live === true && captured === false && result === 'blocked';" ++
            "})()",
        );
        const row3 = row2 && client.navigate(PAGE_URL) && client.evalTrue(
            "(async () => {" ++
            "  let live = false, captured = false, style = '';" ++
            "  const real = Response.prototype.arrayBuffer;" ++
            "  Response.prototype.arrayBuffer = function () {" ++
            "    live = true;" ++
            "    if (String(this && this.url).indexOf('cors-sheet-bare') !== -1) captured = true;" ++
            "    return real.call(this);" ++
            "  };" ++
            "  try {" ++
            "    await (new Response('x').arrayBuffer());" ++
            "    const el = document.createElement('p'); el.id = 'target'; document.body.appendChild(el);" ++
            "    const link = document.createElement('link'); link.rel = 'stylesheet'; link.href = 'https://ks-alt.invalid/__fixtures/cors-sheet-bare.css';" ++
            "    const settled = new Promise((r) => { link.onload = () => r('load'); link.onerror = () => r('error'); setTimeout(() => r('timeout'), 5000); });" ++
            "    document.head.appendChild(link);" ++
            "    const landed = await settled;" ++
            "    const color = getComputedStyle(el).color;" ++
            "    let mutate = '';" ++
            "    for (const s of document.styleSheets) {" ++
            "      if (String(s && s.href).indexOf('cors-sheet-bare') === -1) continue;" ++
            "      try { s.insertRule('#zz{color:rgb(1,2,3)}', 0); } catch (e) { mutate = String((e && e.name) || e); }" ++
            "    }" ++
            "    style = [landed, color, mutate].join('|');" ++
            "  } finally { Response.prototype.arrayBuffer = real; }" ++
            "  return live === true && captured === false && style === 'load|rgb(0, 0, 255)|SecurityError';" ++
            "})()",
        );
        checkCase(
            "e2e_resource_type_not_page_settable",
            *passed,
            *failed,
            "page intrinsics cannot take custody of the transport request or response",
            row3,
        );
    }

    if (shouldRunCase(case_filter, "the parser's own loads keep their type")) {
        const ok = client.navigate(EXT_SHEET_URL) && client.evalTrue(
            "getComputedStyle(document.getElementById('x')).color === 'rgb(0, 128, 0)'",
        );
        checkCase(
            "e2e_resource_type_not_page_settable",
            *passed,
            *failed,
            "the parser's own loads keep their type",
            ok,
        );
    }

    std.debug.print("[e2e_resource_type_not_page_settable] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
