import { CdpClient, checkCase, shouldRunCase } from "./batch6_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_computed_custom_property] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: getComputedStyle reads custom properties: own, inherited, var()-substituted, and unset
    if (shouldRunCase(case_filter, "computed-custom-property-read")) {
        let ok1 = false;
        const html =
            "<style>" ++
            "  #outer { --font-size: 17px; --gap: 4px; }" ++
            "  #inner { --scaled: calc(var(--gap) * 2); --own:  hello  world ; }" ++
            "</style><div id=outer><span id=inner>x</span></div>";
        if (client.setContent(html)) {
            ok1 = client.evalTrue(
                "(() => {" ++
                "  const byId = (id) => {" ++
                "    const el = document.getElementById(id);" ++
                "    if (!el) throw new Error('no #' + id);" ++
                "    return el;" ++
                "  };" ++
                "  const cs = getComputedStyle(byId('inner'));" ++
                "  const bulkFirst = getComputedStyle(byId('outer'));" ++
                "  void bulkFirst.cssText;" ++
                "  return cs.getPropertyValue('--font-size') === '17px'" ++
                "    && cs.getPropertyValue('--own') === 'hello  world'" ++
                "    && cs.getPropertyValue('--scaled') === 'calc(4px * 2)'" ++
                "    && cs.getPropertyValue('--nope') === ''" ++
                "    && bulkFirst.getPropertyValue('--gap') === '4px'" ++
                "    && parseInt(cs.getPropertyValue('--font-size')) === 17;" ++
                "})()",
            );
        }
        checkCase(
            "e2e_computed_custom_property",
            *passed,
            *failed,
            "computed-custom-property-read",
            ok1,
        );
    }

    std.debug.print(
        "[e2e_computed_custom_property] SUMMARY: {d}/{d} passed\n",
        .{ passed, passed + failed },
    );
    return failed == 0;
}
