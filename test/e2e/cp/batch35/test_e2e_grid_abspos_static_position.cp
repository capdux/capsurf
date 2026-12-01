import { CdpClient, checkCase, shouldRunCase } from "./batch35_helpers";

const HTML_ABSPOS: []const u8 =
    "<style>" ++
    "  body { margin: 0; font: 16px monospace; }" ++
    "  #g {" ++
    "    position: relative; display: grid;" ++
    "    grid: 40px 40px / 40px 40px;" ++
    "    width: 80px; height: 80px;" ++
    "    padding: 6px 10px 14px 2px;" ++
    "    border: solid; border-width: 5px 2px 3px 4px;" ++
    "  }" ++
    "  #auto { position: absolute; width: 10px; height: 10px; background: #f66; }" ++
    "  #areaed { position: absolute; grid-area: 2 / 2; width: 10px; height: 10px; background: #66f; }" ++
    "</style>" ++
    "<div id=\"g\"><div id=\"auto\"></div><div id=\"areaed\"></div></div>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_grid_abspos_static_position] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "abspos grid children anchor auto lines to the padding edge")) {
        let ok = false;
        if (client.setViewport(400, 300) && client.setContent(HTML_ABSPOS)) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const g = document.getElementById('g').getBoundingClientRect();" ++
                "  const auto = document.getElementById('auto').getBoundingClientRect();" ++
                "  const areaed = document.getElementById('areaed').getBoundingClientRect();" ++
                "  const got = {" ++
                "    auto: [Math.round(auto.x - g.x), Math.round(auto.y - g.y)]," ++
                "    areaed: [Math.round(areaed.x - g.x), Math.round(areaed.y - g.y)]," ++
                "  };" ++
                "  return JSON.stringify(got) === JSON.stringify({ auto: [6, 11], areaed: [46, 51] });" ++
                "})()",
            );
        }
        checkCase(
            "e2e_grid_abspos_static_position",
            *passed,
            *failed,
            "abspos grid children anchor auto lines to the padding edge",
            ok,
        );
    }

    std.debug.print("[e2e_grid_abspos_static_position] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
