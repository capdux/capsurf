import { CdpClient, checkCase, shouldRunCase } from "./batch7_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_check_visibility] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: checkVisibility reports boxless, transparent and hidden elements
    if (shouldRunCase(case_filter, "check-visibility")) {
        const html =
            "<div id=\"shown\">a</div>" ++
            "<div style=\"display: none\"><span id=\"underNone\">b</span></div>" ++
            "<div id=\"contents\" style=\"display: contents\">c</div>" ++
            "<div style=\"opacity: 0\"><span id=\"clear\">d</span></div>" ++
            "<div id=\"hidden\" style=\"visibility: hidden\">e</div>" ++
            "<script>" ++
            "  const $ = (id) => document.getElementById(id);" ++
            "  window.__vis = JSON.stringify([" ++
            "    $(\"shown\").checkVisibility()," ++
            "    $(\"underNone\").checkVisibility()," ++
            "    $(\"contents\").checkVisibility()," ++
            "    $(\"clear\").checkVisibility()," ++
            "    $(\"clear\").checkVisibility({ checkOpacity: true })," ++
            "    $(\"hidden\").checkVisibility()," ++
            "    $(\"hidden\").checkVisibility({ checkVisibilityCSS: true })," ++
            "    document.createElement(\"div\").checkVisibility()," ++
            "  ]);" ++
            "</script>";

        let ok1 = false;
        if (client.setContent(html)) {
            ok1 = client.evalTrue(
                "(() => {" ++
                "  const r = JSON.parse(window.__vis);" ++
                "  return r.length === 8" ++
                "    && r[0] === true && r[1] === false && r[2] === false" ++
                "    && r[3] === true && r[4] === false && r[5] === true" ++
                "    && r[6] === false && r[7] === false;" ++
                "})()",
            );
        }
        checkCase(
            "e2e_check_visibility",
            *passed,
            *failed,
            "check-visibility",
            ok1,
        );
    }

    std.debug.print(
        "[e2e_check_visibility] SUMMARY: {d}/{d} passed\n",
        .{ passed, passed + failed },
    );
    return failed == 0;
}
