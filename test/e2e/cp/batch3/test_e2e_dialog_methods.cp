import { CdpClient, checkCase, shouldRunCase } from "./batch3_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_dialog_methods] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: <dialog> show / showModal / close / requestClose state machine
    if (shouldRunCase(case_filter, "dialog-show-showModal-state-machine")) {
        let ok1 = false;
        const html1 =
            "<script>" ++
            "  (function () {" ++
            "    var out = { methods: [], cases: { closeEvents: 0 } };" ++
            "    function mk() {" ++
            "      var d = document.createElement(\"dialog\");" ++
            "      document.body.appendChild(d);" ++
            "      return d;" ++
            "    }" ++
            "    var d1 = mk();" ++
            "    d1.show();" ++
            "    try { d1.show(); out.cases.showTwice = \"ok\"; } catch (e) { out.cases.showTwice = e.name; }" ++
            "    var d2 = mk();" ++
            "    d2.showModal();" ++
            "    try { d2.showModal(); out.cases.showModalTwice = \"ok\"; } catch (e) { out.cases.showModalTwice = e.name; }" ++
            "    var d3 = mk();" ++
            "    d3.showModal();" ++
            "    try { d3.show(); out.cases.showOnModal = \"ok\"; } catch (e) { out.cases.showOnModal = e.name; }" ++
            "    var d4 = mk();" ++
            "    d4.show();" ++
            "    try { d4.showModal(); out.cases.showModalOnNonModal = \"ok\"; } catch (e) { out.cases.showModalOnNonModal = e.name; }" ++
            "    var d5 = mk();" ++
            "    out.methods = [typeof d5.show, typeof d5.showModal, typeof d5.close, typeof d5.requestClose];" ++
            "    d5.show();" ++
            "    d5.addEventListener(\"close\", function () {" ++
            "      out.cases.closeEvents += 1;" ++
            "      out.cases.afterClose = d5.open;" ++
            "      out.cases.returnValue = d5.returnValue;" ++
            "      globalThis.__dialogReport = JSON.stringify(out);" ++
            "    });" ++
            "    d5.close(\"done\");" ++
            "    out.cases.closeSync = out.cases.closeEvents;" ++
            "  })();" ++
            "</script>";

        if (client.setContent(html1)) {
            ok1 = client.evalTrue(
                "(async () => {" ++
                "  const deadline = Date.now() + 5000;" ++
                "  while (globalThis.__dialogReport === undefined && Date.now() < deadline) {" ++
                "    await new Promise(r => setTimeout(r, 10));" ++
                "  }" ++
                "  if (!globalThis.__dialogReport) return false;" ++
                "  const r = JSON.parse(globalThis.__dialogReport);" ++
                "  return JSON.stringify(r.methods) === '[\"function\",\"function\",\"function\",\"function\"]'" ++
                "    && r.cases.showTwice === 'ok'" ++
                "    && r.cases.showModalTwice === 'ok'" ++
                "    && r.cases.showOnModal === 'InvalidStateError'" ++
                "    && r.cases.showModalOnNonModal === 'InvalidStateError'" ++
                "    && r.cases.closeEvents === 1" ++
                "    && r.cases.afterClose === false" ++
                "    && r.cases.returnValue === 'done'" ++
                "    && r.cases.closeSync === 0;" ++
                "})()",
            );
        }
        checkCase("e2e_dialog_methods", *passed, *failed, "dialog-show-showModal-state-machine", ok1);
    }

    std.debug.print("[e2e_dialog_methods] SUMMARY: {d}/{d} passed\n", .{ passed, passed + failed });
    return failed == 0;
}
