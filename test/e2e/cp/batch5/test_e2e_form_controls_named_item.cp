import { CdpClient, checkCase, shouldRunCase } from "./batch5_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_form_controls_named_item] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: form.elements.namedItem returns a RadioNodeList for shared names
    if (shouldRunCase(case_filter, "form-controls-named-item")) {
        let ok1 = false;
        const html1 =
            "<form id=\"f\">" ++
            "  <input type=\"radio\" name=\"r\" value=\"a\"><input type=\"radio\" name=\"r\" value=\"b\" checked>" ++
            "  <input id=\"solo\" name=\"t\">" ++
            "</form>" ++
            "<script>" ++
            "  (function () {" ++
            "    var els = document.getElementById(\"f\").elements;" ++
            "    var viaMethod = els.namedItem(\"r\");" ++
            "    var viaProperty = els.r;" ++
            "    var radios = document.querySelectorAll(\"[name=r]\");" ++
            "    var methodValue = viaMethod.value;" ++
            "    var described = Object.getOwnPropertyDescriptor(els, \"r\").value;" ++
            "    var descriptor = [described instanceof RadioNodeList, described.length, described.value];" ++
            "    viaMethod.value = \"a\";" ++
            "    var afterMethodSet = [radios[0].checked, viaMethod.value];" ++
            "    viaProperty.value = \"b\";" ++
            "    var afterPropertySet = [radios[1].checked, viaProperty.value];" ++
            "    var strictIndexWrite = (function () {" ++
            "      \"use strict\";" ++
            "      try { viaMethod[0] = null; return \"none\"; } catch (e) { return e.constructor.name; }" ++
            "    })();" ++
            "    viaMethod.pageProp = 1;" ++
            "    globalThis.__namedReport = JSON.stringify({" ++
            "      method: [viaMethod instanceof RadioNodeList, viaMethod.length, methodValue]," ++
            "      property: [viaProperty instanceof RadioNodeList, viaProperty.length]," ++
            "      descriptor: descriptor," ++
            "      set: [afterMethodSet, afterPropertySet, strictIndexWrite, viaMethod.pageProp," ++
            "        Object.keys(viaMethod).indexOf(\"pageProp\") >= 0]," ++
            "      single: [els.namedItem(\"solo\") === document.getElementById(\"solo\")," ++
            "        els.namedItem(\"t\") === document.getElementById(\"solo\"), els.namedItem(\"none\")]," ++
            "      own: Object.prototype.hasOwnProperty.call(HTMLFormControlsCollection.prototype, \"namedItem\")," ++
            "    });" ++
            "  })();" ++
            "</script>";

        if (client.setContent(html1)) {
            ok1 = client.evalTrue(
                "(() => {" ++
                "  if (!globalThis.__namedReport) return false;" ++
                "  const r = JSON.parse(globalThis.__namedReport);" ++
                "  return JSON.stringify(r.method) === '[true,2,\"b\"]'" ++
                "    && JSON.stringify(r.property) === '[true,2]'" ++
                "    && JSON.stringify(r.descriptor) === '[true,2,\"b\"]'" ++
                "    && JSON.stringify(r.set) === '[[true,\"a\"],[true,\"b\"],\"TypeError\",1,true]'" ++
                "    && JSON.stringify(r.single) === '[true,true,null]'" ++
                "    && r.own === true;" ++
                "})()",
            );
        }
        checkCase("e2e_form_controls_named_item", *passed, *failed, "form-controls-named-item", ok1);
    }

    std.debug.print("[e2e_form_controls_named_item] SUMMARY: {d}/{d} passed\n", .{ passed, passed + failed });
    return failed == 0;
}
