import { CdpClient, checkCase, shouldRunCase } from "./batch15_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_custom_element_import_node] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: importNode and createElementNS upgrade defined custom elements
    if (shouldRunCase(case_filter, "importnode-createelementns-upgrade")) {
        const set_ok = client.setContent(
            "<script>" ++
            "  customElements.define('x-adorner', class extends HTMLElement { show() { return 'shown'; } });" ++
            "  const t = document.createElement('template');" ++
            "  t.innerHTML = '<div><x-adorner></x-adorner></div>';" ++
            "  window.__ce = JSON.stringify({" ++
            "    importNode: typeof document.importNode(t.content, true).querySelector('x-adorner').show," ++
            "    createElementNS: typeof document.createElementNS('http://www.w3.org/1999/xhtml', 'x-adorner').show," ++
            "    inertClone: typeof t.content.cloneNode(true).querySelector('x-adorner').show," ++
            "    svgNamespace: typeof document.createElementNS('http://www.w3.org/2000/svg', 'x-adorner').show," ++
            "  });" ++
            "</script>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const r = JSON.parse(window.__ce || 'null');" ++
            "  if (!r) return false;" ++
            "  return (" ++
            "    r.importNode === 'function' &&" ++
            "    r.createElementNS === 'function' &&" ++
            "    r.inertClone === 'undefined' &&" ++
            "    r.svgNamespace === 'undefined'" ++
            "  );" ++
            "})()",
        );
        checkCase(
            "e2e_custom_element_import_node",
            *passed,
            *failed,
            "importnode-createelementns-upgrade",
            ok,
        );
    }

    std.debug.print(
        "[e2e_custom_element_import_node] SUMMARY: {d}/{d} passed\n",
        .{ passed, passed + failed },
    );
    return failed == 0;
}
