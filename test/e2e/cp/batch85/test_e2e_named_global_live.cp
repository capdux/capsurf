import { CdpClient, checkCase, shouldRunCase } from "./batch85_helpers";

const PAGE_HTML: []const u8 =
    "<main><p id=\"namedBox\">one</p><p id=\"namedBox\">duplicate</p></main><script>" ++
    "  globalThis.readNamedBox = () => typeof namedBox === \"undefined\" ? null : namedBox.textContent;" ++
    "</script>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_named_global_live] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "bare-named-globals-follow-removal-duplicate-replacement")) {
        const set_ok = client.setContent(PAGE_HTML);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const read = Reflect.get(globalThis, 'readNamedBox');" ++
            "  if (typeof read !== 'function') return false;" ++
            "  const out = [read()];" ++
            "  document.getElementById('namedBox')?.remove();" ++
            "  out.push(read());" ++
            "  document.getElementById('namedBox')?.remove();" ++
            "  out.push(read());" ++
            "  const next = document.createElement('p');" ++
            "  next.id = 'namedBox';" ++
            "  next.textContent = 'two';" ++
            "  document.body.appendChild(next);" ++
            "  out.push(read());" ++
            "  next.id = 'renamedBox';" ++
            "  out.push(read());" ++
            "  return JSON.stringify(out) === JSON.stringify(['one', 'duplicate', null, 'two', null]);" ++
            "})()",
        );
        checkCase(
            "e2e_named_global_live",
            *passed,
            *failed,
            "bare-named-globals-follow-removal-duplicate-replacement",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "iframe-ids-resolve-to-elements-frame-names-to-windows")) {
        const set_ok = client.setContent(
            "<iframe id=\"frameById\" name=\"frameByName\"></iframe><script>" ++
            "  globalThis.readFrameGlobals = () => {" ++
            "    const frame = document.getElementById(\"frameById\");" ++
            "    return {" ++
            "      bareIdIsElement: frameById === frame," ++
            "      windowIdIsElement: window.frameById === frame," ++
            "      nameIsWindow: window.frameByName === frame.contentWindow," ++
            "      indexIsWindow: window[0] === frame.contentWindow," ++
            "    };" ++
            "  };" ++
            "</script>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const read = Reflect.get(globalThis, 'readFrameGlobals');" ++
            "  if (typeof read !== 'function') return false;" ++
            "  const r = read();" ++
            "  return !!r && r.bareIdIsElement === true && r.windowIdIsElement === true" ++
            "    && r.nameIsWindow === true && r.indexIsWindow === true;" ++
            "})()",
        );
        checkCase(
            "e2e_named_global_live",
            *passed,
            *failed,
            "iframe-ids-resolve-to-elements-frame-names-to-windows",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "page-assignment-to-named-global-survives-id-changes")) {
        const set_ok = client.setContent(
            "<p id=\"assignedBox\">one</p><script>" ++
            "  assignedBox = 7;" ++
            "  const node = document.getElementById(\"assignedBox\");" ++
            "  node.id = \"renamedAssignedBox\";" ++
            "  node.id = \"assignedBox\";" ++
            "  globalThis.assignedResult = [assignedBox, globalThis.assignedBox];" ++
            "</script>",
        );
        const ok = set_ok && client.evalTrue(
            "JSON.stringify(Reflect.get(globalThis, 'assignedResult')) === JSON.stringify([7, 7])",
        );
        checkCase(
            "e2e_named_global_live",
            *passed,
            *failed,
            "page-assignment-to-named-global-survives-id-changes",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "cloned-duplicate-keeps-bare-global-when-original-renamed")) {
        const set_ok = client.setContent(
            "<p id=\"clonedBox\">one</p><script>" ++
            "  globalThis.readClone = () => typeof clonedBox === \"undefined\" ? null : clonedBox.textContent;" ++
            "</script>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const read = Reflect.get(globalThis, 'readClone');" ++
            "  const first = document.getElementById('clonedBox');" ++
            "  if (typeof read !== 'function' || !first) return false;" ++
            "  const clone = first.cloneNode(true);" ++
            "  clone.textContent = 'clone';" ++
            "  document.body.appendChild(clone);" ++
            "  first.id = 'renamedClone';" ++
            "  return read() === 'clone';" ++
            "})()",
        );
        checkCase(
            "e2e_named_global_live",
            *passed,
            *failed,
            "cloned-duplicate-keeps-bare-global-when-original-renamed",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "fragment-ids-resolve-after-insertion-without-page-selectors")) {
        const set_ok = client.setContent(
            "<main></main><script>" ++
            "  globalThis.readFragmentBox = () => typeof fragmentBox === \"undefined\" ? null : fragmentBox.textContent;" ++
            "</script>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const read = Reflect.get(globalThis, 'readFragmentBox');" ++
            "  if (typeof read !== 'function') return false;" ++
            "  const query = Element.prototype.querySelectorAll;" ++
            "  const seen = [read()];" ++
            "  let fragment;" ++
            "  try {" ++
            "    Element.prototype.querySelectorAll = () => { throw new Error('page selector called'); };" ++
            "    const range = document.createRange();" ++
            "    range.selectNodeContents(document.body);" ++
            "    fragment = range.createContextualFragment('<p id=\"fragmentBox\">fragment</p><p id=\"document\">reserved</p>');" ++
            "  } finally {" ++
            "    Element.prototype.querySelectorAll = query;" ++
            "  }" ++
            "  seen.push(read());" ++
            "  document.body.appendChild(fragment);" ++
            "  seen.push(read());" ++
            "  return JSON.stringify(seen) === JSON.stringify([null, null, 'fragment']) && window.document === document;" ++
            "})()",
        );
        checkCase(
            "e2e_named_global_live",
            *passed,
            *failed,
            "fragment-ids-resolve-after-insertion-without-page-selectors",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "page-defined-globals-not-deleted-when-former-node-id-changes")) {
        const set_ok = client.setContent(
            "<main><p id=\"namedBox\">one</p><p id=\"namedBox\">duplicate</p></main><script>" ++
            "  Object.defineProperty(globalThis, \"namedBox\", { value: 7, writable: true, configurable: true });" ++
            "  for (const node of document.querySelectorAll('[id=\"namedBox\"]')) node.id = \"renamedBox\";" ++
            "  globalThis.definedResult = [namedBox, globalThis.namedBox];" ++
            "</script>",
        );
        const ok = set_ok && client.evalTrue(
            "JSON.stringify(Reflect.get(globalThis, 'definedResult')) === JSON.stringify([7, 7])",
        );
        checkCase(
            "e2e_named_global_live",
            *passed,
            *failed,
            "page-defined-globals-not-deleted-when-former-node-id-changes",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "detached-only-ids-do-not-create-named-globals")) {
        const set_ok = client.setContent(
            "<script>" ++
            "  const probe = ([name, read]) => {" ++
            "    let bare = \"resolved\";" ++
            "    try { read(); } catch (error) { bare = error instanceof ReferenceError ? \"ReferenceError\" : String(error); }" ++
            "    return { inWindow: name in window, inGlobal: name in globalThis, bare };" ++
            "  };" ++
            "  const host = document.createElement(\"div\");" ++
            "  host.innerHTML = '<p id=\"detachedHtml\"></p>';" ++
            "  const template = document.createElement(\"template\");" ++
            "  template.innerHTML = '<p id=\"templateOnly\"></p>';" ++
            "  const range = document.createRange();" ++
            "  range.selectNodeContents(document.body);" ++
            "  range.createContextualFragment('<p id=\"fragmentOnly\"></p>');" ++
            "  const created = document.createElement(\"p\");" ++
            "  created.id = \"createdOnly\";" ++
            "  const namespaced = document.createElement(\"p\");" ++
            "  namespaced.setAttributeNS(null, \"id\", \"namespacedOnly\");" ++
            "  globalThis.detachedResult = [" ++
            "    [\"detachedHtml\", () => detachedHtml]," ++
            "    [\"templateOnly\", () => templateOnly]," ++
            "    [\"fragmentOnly\", () => fragmentOnly]," ++
            "    [\"createdOnly\", () => createdOnly]," ++
            "    [\"namespacedOnly\", () => namespacedOnly]," ++
            "  ].map(probe);" ++
            "</script>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const r = Reflect.get(globalThis, 'detachedResult');" ++
            "  return Array.isArray(r) && r.length === 5 && r.every((x) => x && x.inWindow === false && x.inGlobal === false && x.bare === 'ReferenceError');" ++
            "})()",
        );
        checkCase(
            "e2e_named_global_live",
            *passed,
            *failed,
            "detached-only-ids-do-not-create-named-globals",
            ok,
        );
    }

    std.debug.print("[e2e_named_global_live] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
