import { CdpClient, checkCase, shouldRunCase } from "./batch88_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_stylo_layout_misc_values] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "newly-enabled servo values round-trip through getComputedStyle")) {
        const set_ok = client.setContent(
            "<div id=\"target\" style=\"" ++
            "  clip-rule: evenodd;" ++
            "  image-rendering: high-quality;" ++
            "  transform-box: stroke-box;" ++
            "  column-fill: balance-all;" ++
            "  break-before: recto;" ++
            "  break-inside: avoid-region;" ++
            "  flood-color: rgb(1, 2, 3);" ++
            "  lighting-color: currentcolor;" ++
            "  shape-outside: path('M 10 10 h 80 v 80 h -80 Z');" ++
            "\">target</div>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const el = document.querySelector('#target');" ++
            "  if (!el) return false;" ++
            "  const style = getComputedStyle(el);" ++
            "  return style.getPropertyValue('clip-rule') === 'evenodd'" ++
            "    && style.getPropertyValue('image-rendering') === 'high-quality'" ++
            "    && style.getPropertyValue('transform-box') === 'stroke-box'" ++
            "    && style.getPropertyValue('column-fill') === 'balance-all'" ++
            "    && style.getPropertyValue('break-before') === 'recto'" ++
            "    && style.getPropertyValue('break-inside') === 'avoid-region'" ++
            "    && style.getPropertyValue('flood-color') === 'rgb(1, 2, 3)'" ++
            "    && style.getPropertyValue('lighting-color') === 'rgb(0, 0, 0)'" ++
            "    && style.getPropertyValue('shape-outside') === 'path(\"M 10 10 h 80 v 80 h -80 Z\")';" ++
            "})()",
        );
        checkCase(
            "e2e_stylo_layout_misc_values",
            *passed,
            *failed,
            "newly-enabled servo values round-trip through getComputedStyle",
            ok,
        );
    }

    std.debug.print("[e2e_stylo_layout_misc_values] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
