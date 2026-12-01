import { CdpClient, checkCase, shouldRunCase } from "./batch35_helpers";

const HTML_AUTO_ROW: []const u8 =
    "<style>" ++
    "  body { margin: 0; }" ++
    "  .grid { display: grid; grid-template-columns: 1fr 400px 1fr; }" ++
    "  .head { grid-column: span 3; height: 72px; background: #cde; }" ++
    "  main { grid-column: 2; grid-row: 2; }" ++
    "  .tall { height: 3000px; background: #efe; }" ++
    "  .foot { grid-column: span 3; height: 200px; background: #edc; }" ++
    "</style>" ++
    "<div class=\"grid\" id=\"fr\">" ++
    "  <div class=\"head\"></div>" ++
    "  <main id=\"fr-main\"><div class=\"tall\"></div></main>" ++
    "  <div class=\"foot\" id=\"fr-foot\"></div>" ++
    "</div>" ++
    "<div class=\"grid\" id=\"fixed\" style=\"grid-template-columns: 100px 400px 100px\">" ++
    "  <div class=\"head\"></div>" ++
    "  <main id=\"fixed-main\"><div class=\"tall\"></div></main>" ++
    "  <div class=\"foot\" id=\"fixed-foot\"></div>" ++
    "</div>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_grid_auto_row_content_size] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "auto grid rows content-size when the grid has fr columns")) {
        let ok = false;
        if (client.setViewport(800, 600) && client.setContent(HTML_AUTO_ROW)) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const read = (prefix) => {" ++
                "    const grid = document.getElementById(prefix).getBoundingClientRect();" ++
                "    const main = document.getElementById(prefix + '-main').getBoundingClientRect();" ++
                "    const foot = document.getElementById(prefix + '-foot').getBoundingClientRect();" ++
                "    return {" ++
                "      mainHeight: Math.round(main.height)," ++
                "      footTop: Math.round(foot.top - grid.top)," ++
                "    };" ++
                "  };" ++
                "  const got = { fr: read('fr'), fixed: read('fixed') };" ++
                "  return JSON.stringify(got) === JSON.stringify({" ++
                "    fr: { mainHeight: 3000, footTop: 3072 }," ++
                "    fixed: { mainHeight: 3000, footTop: 3072 }," ++
                "  });" ++
                "})()",
            );
        }
        checkCase(
            "e2e_grid_auto_row_content_size",
            *passed,
            *failed,
            "auto grid rows content-size when the grid has fr columns",
            ok,
        );
    }

    std.debug.print("[e2e_grid_auto_row_content_size] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
