import { CdpClient, checkCase, shouldRunCase } from "./batch40_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_inline_box_baseline_shift] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const case1 = "an inline-block's baseline-shift moves it off the baseline and grows the line";
    if (shouldRunCase(case_filter, case1)) {
        const set_ok = client.setContent(
            "<body style=\"margin:0;font:20px/30px sans-serif\">" ++
            "<div>" ++
            "<span id=\"ref\" style=\"display:inline-block;width:10px;height:10px\"></span>" ++
            "<span id=\"len\" style=\"display:inline-block;width:10px;height:10px;vertical-align:6px\"></span>" ++
            "<span id=\"pct\" style=\"display:inline-block;width:10px;height:10px;vertical-align:20%\"></span>" ++
            "<span id=\"sup\" style=\"display:inline-block;width:10px;height:10px;vertical-align:super\"></span>" ++
            "<span id=\"sub\" style=\"display:inline-block;width:10px;height:10px;vertical-align:sub\"></span>" ++
            "<span id=\"neg\" style=\"display:inline-block;width:10px;height:10px;vertical-align:-4px\"></span>" ++
            "</div>" ++
            "<div id=\"flat\" style=\"line-height:20px\">x<span style=\"display:inline-block\">2</span></div>" ++
            "<div id=\"raised\" style=\"line-height:20px\">x<span style=\"display:inline-block;vertical-align:30px\">2</span></div>" ++
            "<div id=\"lowered\" style=\"line-height:20px\">x<span style=\"display:inline-block;vertical-align:-30px\">2</span></div>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const rect = (id) => {" ++
            "    const el = document.getElementById(id);" ++
            "    if (!el) throw new Error('missing #' + id);" ++
            "    return el.getBoundingClientRect();" ++
            "  };" ++
            "  const ref = rect('ref').top;" ++
            "  const raisedBy = (id) => ref - rect(id).top;" ++
            "  const len = raisedBy('len');" ++
            "  const pct = raisedBy('pct');" ++
            "  const sup = raisedBy('sup');" ++
            "  const sub = raisedBy('sub');" ++
            "  const neg = raisedBy('neg');" ++
            "  const raisedGrowth = rect('raised').height - rect('flat').height;" ++
            "  const loweredGrowth = rect('lowered').height - rect('flat').height;" ++
            "  return len === 6 && pct === 6 && Math.abs(sup - 7.67) < 0.5" ++
            "    && sub === -5 && neg === -4 && raisedGrowth === 30 && loweredGrowth === 30;" ++
            "})()",
        );
        checkCase("e2e_inline_box_baseline_shift", *passed, *failed, case1, ok);
    }

    const case2 = "a line without a shifted box keeps its tight line-height";
    if (shouldRunCase(case_filter, case2)) {
        const set_ok = client.setContent(
            "<body style=\"margin:0;font:20px sans-serif\"><div id=\"tight\" style=\"line-height:8px;width:40px\">text text</div>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const el = document.getElementById('tight');" ++
            "  return !!el && el.getBoundingClientRect().height === 16;" ++
            "})()",
        );
        checkCase("e2e_inline_box_baseline_shift", *passed, *failed, case2, ok);
    }

    const case3 = "a raised inline-block on a box-only line stays inside its line box";
    if (shouldRunCase(case_filter, case3)) {
        const set_ok = client.setContent(
            "<body style=\"margin:0;font:16px/20px sans-serif\"><div id=\"line\">" ++
            "<span id=\"ref\" style=\"display:inline-block;width:10px;height:10px\"></span>" ++
            "<span id=\"up\" style=\"display:inline-block;width:10px;height:10px;vertical-align:30px\"></span>" ++
            "</div>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const r = (id) => document.getElementById(id).getBoundingClientRect();" ++
            "  const line = r('line'); const ref = r('ref'); const up = r('up');" ++
            "  return (up.top - line.top) === 0 && (ref.top - line.top) === 30;" ++
            "})()",
        );
        checkCase("e2e_inline_box_baseline_shift", *passed, *failed, case3, ok);
    }

    const case4 = "a lowered tall inline-block reserves only its shifted extents";
    if (shouldRunCase(case_filter, case4)) {
        const set_ok = client.setContent(
            "<body style=\"margin:0;font:16px/20px sans-serif\"><div id=\"d\">x<span id=\"b\" style=\"display:inline-block;width:10px;height:40px;vertical-align:-10px\"></span></div>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const r = (id) => document.getElementById(id).getBoundingClientRect();" ++
            "  const d = r('d'); const b = r('b');" ++
            "  return d.height === 40 && (b.top - d.top) === 0;" ++
            "})()",
        );
        checkCase("e2e_inline_box_baseline_shift", *passed, *failed, case4, ok);
    }

    const case5 = "changing vertical-align after layout moves the inline-block";
    if (shouldRunCase(case_filter, case5)) {
        const set_ok = client.setContent(
            "<body style=\"margin:0;font:20px/30px sans-serif\"><div>" ++
            "<span id=\"ref\" style=\"display:inline-block;width:10px;height:10px\"></span>" ++
            "<span id=\"b\" style=\"display:inline-block;width:10px;height:10px\"></span>" ++
            "</div>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const top = (id) => document.getElementById(id).getBoundingClientRect().top;" ++
            "  const before = top('ref') - top('b');" ++
            "  const b = document.getElementById('b');" ++
            "  b.style.verticalAlign = '6px';" ++
            "  const after = top('ref') - top('b');" ++
            "  return before === 0 && after === 6;" ++
            "})()",
        );
        checkCase("e2e_inline_box_baseline_shift", *passed, *failed, case5, ok);
    }

    std.debug.print("[e2e_inline_box_baseline_shift] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
