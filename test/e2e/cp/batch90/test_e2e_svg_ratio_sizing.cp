import { CdpClient, checkCase, shouldRunCase } from "./batch90_helpers";

const FIXTURE_URL: []const u8 = "https://ks.invalid/__fixtures/svg-sizing.html";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_svg_ratio_sizing] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const case_name = "ratio-only SVG fills its containing block, sized cases don't";
    if (shouldRunCase(case_filter, case_name)) {
        let ok = client.setViewport(900, 600) &&
            client.gotoDomContentLoaded(FIXTURE_URL, 30000);
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const box = (id) => {" ++
                "    const r = document.getElementById(id).getBoundingClientRect();" ++
                "    return [Math.round(r.width), Math.round(r.height)];" ++
                "  };" ++
                "  const sizes = {" ++
                "    block: box('s-block')," ++
                "    inline: box('s-inline')," ++
                "    img: box('s-img')," ++
                "    css: box('s-css')," ++
                "    attr: box('s-attr')," ++
                "    noratio: box('s-noratio')," ++
                "  };" ++
                "  return JSON.stringify(sizes) === JSON.stringify({" ++
                "    block: [600, 300]," ++
                "    inline: [600, 300]," ++
                "    img: [600, 300]," ++
                "    css: [120, 60]," ++
                "    attr: [80, 40]," ++
                "    noratio: [300, 150]," ++
                "  });" ++
                "})()",
            );
        }
        checkCase("e2e_svg_ratio_sizing", *passed, *failed, case_name, ok);
    }

    std.debug.print("[e2e_svg_ratio_sizing] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
