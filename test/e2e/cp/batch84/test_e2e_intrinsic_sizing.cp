import { CdpClient, checkCase, shouldRunCase } from "./batch84_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_intrinsic_sizing] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a-percentage-width-block-still-contributes-its-content-to-a-min-content-width")) {
        const set_ok = client.setContent(
            "<style>" ++
            "  * { box-sizing: border-box; margin: 0; padding: 0; }" ++
            "  .row { display: flex; width: min-content; }" ++
            "  .fill { width: 100%; }" ++
            "  .fixed { width: 120px; height: 10px; }" ++
            "</style>" ++
            "<div class=\"row\"><div><div class=\"fill\"><div class=\"fixed\"></div></div></div></div>",
        );
        const ok = set_ok && client.evalTrue(
            "document.querySelector('.row').getBoundingClientRect().width === 120",
        );
        checkCase(
            "e2e_intrinsic_sizing",
            *passed,
            *failed,
            "a-percentage-width-block-still-contributes-its-content-to-a-min-content-width",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "min-width-on-a-text-block-reaches-a-shrink-to-fit-inline-block")) {
        const set_ok = client.resetPage() && client.setContent(
            "<style>" ++
            "  * { box-sizing: border-box; margin: 0; padding: 0; }" ++
            "  .shrink { display: inline-block; }" ++
            "  .wide { min-width: 200px; }" ++
            "</style>" ++
            "<div class=\"shrink\"><div class=\"wide\">x</div></div>",
        );
        const ok = set_ok && client.evalTrue(
            "document.querySelector('.shrink').getBoundingClientRect().width === 200",
        );
        checkCase(
            "e2e_intrinsic_sizing",
            *passed,
            *failed,
            "min-width-on-a-text-block-reaches-a-shrink-to-fit-inline-block",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "max-width-on-a-text-block-bounds-an-absolutely-positioned-parent")) {
        const set_ok = client.resetPage() && client.setContent(
            "<style>" ++
            "  * { box-sizing: border-box; margin: 0; padding: 0; }" ++
            "  body { width: 800px; }" ++
            "  .abs { position: absolute; top: 0; left: 0; }" ++
            "  .narrow { max-width: 200px; }" ++
            "</style>" ++
            "<div class=\"abs\"><div class=\"narrow\">antidisestablishmentarianism floccinaucinihilipilification</div></div>",
        );
        const ok = set_ok && client.evalTrue(
            "document.querySelector('.abs').getBoundingClientRect().width === 200",
        );
        checkCase(
            "e2e_intrinsic_sizing",
            *passed,
            *failed,
            "max-width-on-a-text-block-bounds-an-absolutely-positioned-parent",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "an-atomic-inline-sizes-itself-from-its-own-width-keyword")) {
        const set_ok = client.resetPage() && client.setContent(
            "<style>" ++
            "  html, body { margin: 0; }" ++
            "  body { width: 300px; }" ++
            "  div { margin-bottom: 4px; }" ++
            "  span { display: inline-flex; flex-wrap: wrap; padding: 0 20px; }" ++
            "  i { display: block; width: 100px; height: 20px; }" ++
            "  #min { width: min-content; }" ++
            "  #max { width: max-content; }" ++
            "  #fill { width: stretch; }" ++
            "</style>" ++
            "<div><span id=\"min\"><i></i><i></i><i></i><i></i></span></div>" ++
            "<div><span id=\"max\"><i></i><i></i><i></i><i></i></span></div>" ++
            "<div><span id=\"fill\"><i></i><i></i><i></i><i></i></span></div>" ++
            "<div><span id=\"auto\"><i></i><i></i><i></i><i></i></span></div>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const size = (id) => {" ++
            "    const rect = document.getElementById(id).getBoundingClientRect();" ++
            "    return [rect.width, rect.height];" ++
            "  };" ++
            "  const eq = (a, b) => a[0] === b[0] && a[1] === b[1];" ++
            "  return eq(size('min'), [140, 80])" ++
            "    && eq(size('max'), [440, 20])" ++
            "    && eq(size('fill'), [300, 40])" ++
            "    && eq(size('auto'), [300, 40]);" ++
            "})()",
        );
        checkCase(
            "e2e_intrinsic_sizing",
            *passed,
            *failed,
            "an-atomic-inline-sizes-itself-from-its-own-width-keyword",
            ok,
        );
    }

    std.debug.print("[e2e_intrinsic_sizing] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
