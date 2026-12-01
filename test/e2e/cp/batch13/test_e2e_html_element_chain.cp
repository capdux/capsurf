import { CdpClient, checkCase, shouldRunCase } from "./batch13_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_html_element_chain] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: HTML element interfaces inherit from the page's HTMLElement
    if (shouldRunCase(case_filter, "html-element-interfaces-inherit")) {
        const set_ok = client.setContent(
            "<div id=d></div><span id=s></span>" ++
            "<script>" ++
            "  (function () {" ++
            "    HTMLElement.prototype.__ksPatched = function () { return this.localName; };" ++
            "    var d = document.getElementById('d');" ++
            "    var s = document.getElementById('s');" ++
            "    class Custom extends HTMLElement {}" ++
            "    customElements.define('x-chain', Custom);" ++
            "    var c = document.createElement('x-chain');" ++
            "    globalThis.__chainReport = JSON.stringify({" ++
            "      objectChain: Object.getPrototypeOf(HTMLDivElement) === HTMLElement," ++
            "      prototypeChain: Object.getPrototypeOf(HTMLDivElement.prototype) === HTMLElement.prototype," ++
            "      patchReachesParsed: typeof d.__ksPatched === 'function' ? d.__ksPatched() : null," ++
            "      divIsDiv: d instanceof HTMLDivElement," ++
            "      spanIsDiv: s instanceof HTMLDivElement," ++
            "      divIsHTMLElement: d instanceof HTMLElement," ++
            "      customIsCustom: c instanceof Custom," ++
            "      customIsHTMLElement: c instanceof HTMLElement" ++
            "    });" ++
            "  })();" ++
            "</script>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const r = JSON.parse(globalThis.__chainReport || 'null');" ++
            "  if (!r) return false;" ++
            "  return (" ++
            "    r.objectChain === true &&" ++
            "    r.prototypeChain === true &&" ++
            "    r.patchReachesParsed === 'div' &&" ++
            "    r.divIsDiv === true &&" ++
            "    r.spanIsDiv === false &&" ++
            "    r.divIsHTMLElement === true &&" ++
            "    r.customIsCustom === true &&" ++
            "    r.customIsHTMLElement === true" ++
            "  );" ++
            "})()",
        );
        checkCase(
            "e2e_html_element_chain",
            *passed,
            *failed,
            "html-element-interfaces-inherit",
            ok,
        );
    }

    std.debug.print(
        "[e2e_html_element_chain] SUMMARY: {d}/{d} passed\n",
        .{ passed, passed + failed },
    );
    return failed == 0;
}
