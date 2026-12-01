import { CdpClient, checkCase, shouldRunCase } from "./batch20_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_anchor_positioning_parsing] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "parsed anchor values do not panic during layout")) {
        const set_ok = client.setContent(
            "<div id=\"target\" style=\"" ++
            "    position: absolute;" ++
            "    line-height: 20px;" ++
            "    width: anchor-size(--anchor width, 40px);" ++
            "    min-height: anchor-size(--anchor height, 20px);" ++
            "    max-width: anchor-size(--anchor width, 30px);" ++
            "    margin-left: anchor-size(--anchor inline, 5px);" ++
            "    left: anchor(--anchor right, 10px);" ++
            "    top: anchor(--anchor bottom, 10px);" ++
            "  \">target</div>" ++
            "<div id=\"inset\" style=\"position: absolute; left: 0; top: anchor-size(--anchor height, 30px)\">inset</div>" ++
            "<div id=\"calc\" style=\"position: absolute; width: calc(anchor-size(--anchor width, 30px) + 1px)\">calc</div>",
        );
        let ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const target = document.getElementById('target');" ++
            "  const inset = document.getElementById('inset');" ++
            "  const calc = document.getElementById('calc');" ++
            "  const targetRect = target.getBoundingClientRect();" ++
            "  const insetRect = inset.getBoundingClientRect();" ++
            "  return target.style.width === 'anchor-size(--anchor width, 40px)'" ++
            "    && targetRect.x === 15 && targetRect.y === 10" ++
            "    && targetRect.width === 30 && targetRect.height === 20" ++
            "    && insetRect.x === 0 && insetRect.y === 30" ++
            "    && calc.getBoundingClientRect().width > 0;" ++
            "})()",
        );
        if (ok) {
            if (png := client.captureScreenshotPng(alloc)) {
                alloc.free(png);
            } else {
                ok = false;
            }
        }
        checkCase(
            "e2e_anchor_positioning_parsing",
            *passed,
            *failed,
            "parsed anchor values do not panic during layout",
            ok,
        );
    }

    std.debug.print("[e2e_anchor_positioning_parsing] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
