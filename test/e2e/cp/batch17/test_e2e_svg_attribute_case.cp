import { CdpClient, checkCase, shouldRunCase } from "./batch17_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_svg_attribute_case] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "getattribute-keeps-case-of-non-html-element-attribute")) {
        const set_ok = client.setContent(
            "<svg id=\"s\" viewBox=\"0 0 10 20\"></svg><div id=\"d\" data-x=\"1\"></div>" ++
            "<script>" ++
            "  (function () {" ++
            "    var s = document.getElementById('s');" ++
            "    var d = document.getElementById('d');" ++
            "    globalThis.__caseReport = JSON.stringify({" ++
            "      svg: [s.getAttribute('viewBox'), s.getAttribute('viewbox'), s.hasAttribute('viewBox')," ++
            "        s.viewBox.baseVal.width, s.viewBox.baseVal.height]," ++
            "      html: [d.getAttribute('DATA-X'), d.hasAttribute('Data-X')]," ++
            "    });" ++
            "  })();" ++
            "</script>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const r = JSON.parse(globalThis.__caseReport || 'null');" ++
            "  if (!r || !r.svg || !r.html) return false;" ++
            "  const s = document.getElementById('s');" ++
            "  return JSON.stringify(r.svg) === JSON.stringify(['0 0 10 20', null, true, 10, 20])" ++
            "    && JSON.stringify(r.html) === JSON.stringify(['1', true])" ++
            "    && s.getAttribute('viewBox') === '0 0 10 20'" ++
            "    && s.getAttribute('viewbox') === null" ++
            "    && s.hasAttribute('viewBox') === true;" ++
            "})()",
        );
        checkCase(
            "e2e_svg_attribute_case",
            *passed,
            *failed,
            "getattribute-keeps-case-of-non-html-element-attribute",
            ok,
        );
    }

    std.debug.print("[e2e_svg_attribute_case] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
