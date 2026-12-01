import { CdpClient, checkCase, shouldRunCase } from "./batch13_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_element_own_properties] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: element state is not exposed as own properties
    if (shouldRunCase(case_filter, "element-state-not-own-properties")) {
        const set_ok = client.setContent(
            "<form id=\"f\"><input id=\"i\" name=\"q\"><button id=\"b\">go</button></form>" ++
            "<script>" ++
            "  (function () {" ++
            "    var form = document.getElementById('f');" ++
            "    var input = document.getElementById('i');" ++
            "    var button = document.getElementById('b');" ++
            "    input.style.color = 'red';" ++
            "    form.elements.length;" ++
            "    button.popoverTargetElement = input;" ++
            "    input.popoverTargetElement = button;" ++
            "    form.addEventListener('submit', function (e) { e.preventDefault(); });" ++
            "    form.requestSubmit();" ++
            "    var nodeSlots = ['_id', '_info', '_parentIdCache', '_parentIdSeq'," ++
            "      '_attrFlatCache', '_attrFlatCacheSeq', '_typeCheckSeq'];" ++
            "    var extra = function (el) {" ++
            "      return Object.getOwnPropertyNames(el).filter(function (k) { return nodeSlots.indexOf(k) < 0; });" ++
            "    };" ++
            "    var root = document.createElement('div').attachShadow({ mode: 'open' });" ++
            "    var sheets = root.styleSheets;" ++
            "    var illegal = null;" ++
            "    try { Object.getOwnPropertyDescriptor(HTMLButtonElement.prototype, 'popoverTargetElement').get.call({}); }" ++
            "    catch (e) { illegal = e.constructor.name; }" ++
            "    globalThis.__elementReport = JSON.stringify({" ++
            "      extra: [extra(form), extra(input), extra(button), extra(root)]," ++
            "      identity: [input.style === input.style, form.elements === form.elements," ++
            "        root.styleSheets === sheets]," ++
            "      values: [input.style.color, form.elements.length, button.popoverTargetElement === input," ++
            "        input.popoverTargetElement === button]," ++
            "      tags: [Object.prototype.toString.call(input), Object.prototype.toString.call(form)," ++
            "        Object.prototype.toString.call(document.createElement('x-y'))]," ++
            "      illegal: illegal" ++
            "    });" ++
            "  })();" ++
            "</script>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const r = JSON.parse(globalThis.__elementReport || 'null');" ++
            "  if (!r) return false;" ++
            "  return (" ++
            "    r.extra.length === 4 &&" ++
            "    r.extra[0].length === 0 && r.extra[1].length === 0 &&" ++
            "    r.extra[2].length === 0 && r.extra[3].length === 0 &&" ++
            "    r.identity[0] === true && r.identity[1] === true && r.identity[2] === true &&" ++
            "    r.values[0] === 'red' && r.values[1] === 2 &&" ++
            "    r.values[2] === true && r.values[3] === true &&" ++
            "    r.tags[0] === '[object HTMLInputElement]' &&" ++
            "    r.tags[1] === '[object HTMLFormElement]' &&" ++
            "    r.tags[2] === '[object HTMLElement]' &&" ++
            "    r.illegal === 'TypeError'" ++
            "  );" ++
            "})()",
        );
        checkCase(
            "e2e_element_own_properties",
            *passed,
            *failed,
            "element-state-not-own-properties",
            ok,
        );
    }

    std.debug.print(
        "[e2e_element_own_properties] SUMMARY: {d}/{d} passed\n",
        .{ passed, passed + failed },
    );
    return failed == 0;
}
