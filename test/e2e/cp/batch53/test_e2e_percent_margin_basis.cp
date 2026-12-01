import { CdpClient, checkCase, shouldRunCase } from "./batch53_helpers";

const PERCENT_MARGIN_HTML: []const u8 =
    "<style>\n" ++
    "  body { margin: 0; }\n" ++
    "  #cb { width: 800px; padding: 0 50px; box-sizing: border-box; }\n" ++
    "  #cb > div { height: 8px; }\n" ++
    "  #ml { margin-left: 50%; }\n" ++
    "  #mlc { margin-left: calc(50% - 100px); }\n" ++
    "  #mr { margin-right: 50%; }\n" ++
    "  #col { width: 800px; margin: 0 auto; padding: 0 48px; box-sizing: border-box; }\n" ++
    "  #bleed { inline-size: 100vw; margin-inline: calc(50% - 50vw); height: 8px; }\n" ++
    "</style>\n" ++
    "<div id=\"cb\">\n" ++
    "  <div id=\"ml\"></div>\n" ++
    "  <div id=\"mlc\"></div>\n" ++
    "  <div id=\"mr\"></div>\n" ++
    "</div>\n" ++
    "<div id=\"col\"><div id=\"bleed\"></div></div>\n";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_percent_margin_basis] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "percentage margins resolve against the containing block's content box")) {
        const vp_ok = client.setViewport(1000, 800);
        const set_ok = vp_ok && client.setContent(PERCENT_MARGIN_HTML);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const cb = document.getElementById('cb');" ++
            "  if (!cb) return false;" ++
            "  const contentLeft = cb.getBoundingClientRect().x + parseFloat(getComputedStyle(cb).paddingLeft);" ++
            "  const rel = (id) => {" ++
            "    const r = document.getElementById(id).getBoundingClientRect();" ++
            "    return [Math.round(r.x - contentLeft), Math.round(r.width)];" ++
            "  };" ++
            "  const bleed = document.getElementById('bleed').getBoundingClientRect();" ++
            "  const got = {" ++
            "    ml: rel('ml')," ++
            "    mlc: rel('mlc')," ++
            "    mr: rel('mr')," ++
            "    bleed: [Math.round(bleed.x), Math.round(bleed.right)]," ++
            "  };" ++
            "  return JSON.stringify(got) === JSON.stringify({" ++
            "    ml: [350, 350]," ++
            "    mlc: [250, 450]," ++
            "    mr: [0, 350]," ++
            "    bleed: [0, 1000]," ++
            "  });" ++
            "})()",
        );
        checkCase(
            "e2e_percent_margin_basis",
            *passed,
            *failed,
            "percentage margins resolve against the containing block's content box",
            ok,
        );
    }

    std.debug.print("[e2e_percent_margin_basis] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
