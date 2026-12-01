import { CdpClient, checkCase, shouldRunCase } from "./batch12_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_custom_element_attributes] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: custom elements react to observed attribute changes
    if (shouldRunCase(case_filter, "custom-elements-observed-attribute-changes")) {
        const set_ok = client.setContent(
            "<turbo-frame state=\"initial\"></turbo-frame>" ++
            "<script type=\"module\">" ++
            "  globalThis.__attributeChanges = [];" ++
            "  class TurboFrame extends HTMLElement {" ++
            "    static get observedAttributes() { return ['src', 'state']; }" ++
            "    constructor() {" ++
            "      super();" ++
            "      globalThis.__attributeChanges.push(['constructor']);" ++
            "      this.setAttribute('src', '/constructor');" ++
            "    }" ++
            "    attributeChangedCallback(name, oldValue, newValue, namespace) {" ++
            "      globalThis.__attributeChanges.push([name, oldValue, newValue, namespace]);" ++
            "    }" ++
            "    connectedCallback() {" ++
            "      globalThis.__attributeChanges.push(['connected']);" ++
            "    }" ++
            "  }" ++
            "  customElements.define('turbo-frame', TurboFrame);" ++
            "</script>",
        );
        const ok1 = set_ok && client.evalTrue(
            "(() => {" ++
            "  const frame = document.querySelector('turbo-frame');" ++
            "  if (!frame) return false;" ++
            "  frame.setAttribute('src', '/first');" ++
            "  frame.setAttribute('src', '/second');" ++
            "  frame.setAttribute('unobserved', 'ignored');" ++
            "  frame.removeAttribute('src');" ++
            "  const expected = [" ++
            "    ['constructor']," ++
            "    ['state', null, 'initial', null]," ++
            "    ['src', null, '/constructor', null]," ++
            "    ['connected']," ++
            "    ['src', '/constructor', '/first', null]," ++
            "    ['src', '/first', '/second', null]," ++
            "    ['src', '/second', null, null]," ++
            "  ];" ++
            "  return JSON.stringify(globalThis.__attributeChanges) === JSON.stringify(expected);" ++
            "})()",
        );
        checkCase(
            "e2e_custom_element_attributes",
            *passed,
            *failed,
            "custom-elements-observed-attribute-changes",
            ok1,
        );
    }

    std.debug.print(
        "[e2e_custom_element_attributes] SUMMARY: {d}/{d} passed\n",
        .{ passed, passed + failed },
    );
    return failed == 0;
}
