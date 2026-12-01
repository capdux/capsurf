import { CdpClient, checkCase, shouldRunCase, countPngMagentaPixels } from "./batch33_helpers";

const FIXED_HTML: []const u8 =
    "<!doctype html><html><head><meta charset=\"utf-8\" /><title>fixed position</title>" ++
    "<style>" ++
    "  body { margin: 0 }" ++
    "  #bar { position: fixed; top: 10px; left: 20px; width: 200px; height: 40px; background: #0c0 }" ++
    "  #inbar { position: relative; top: 5px; left: 5px; width: 50px; height: 10px; background: #00c }" ++
    "  #rel1, #rel2 { position: relative }" ++
    "  #churn { width: 10px; height: 2px; background: #0c0 }" ++
    "  #sronly { position: absolute; top: 20px; left: 10px; width: 1px; height: 1px; overflow: hidden; clip: rect(0, 0, 0, 0); clip-path: inset(50%); font: 16px monospace; color: #f0f; white-space: pre }" ++
    "  #abs { position: absolute; top: 60px; left: 30px; width: 80px; height: 20px; background: #c00 }" ++
    "  #stick { position: sticky; top: 15px; width: 100px; height: 30px; background: #cc0 }" ++
    "  #spacer { height: 3000px }" ++
    "</style></head><body>" ++
    "  <div id=\"bar\"><div id=\"inbar\"></div><div id=\"churn\"></div>" ++
    "    <div id=\"rel1\"><div id=\"rel2\"><div><span id=\"sronly\">HIDDEN LABEL TEXT</span></div></div></div>" ++
    "  </div>" ++
    "  <div id=\"abs\"></div>" ++
    "  <div id=\"stick\"></div>" ++
    "  <div id=\"spacer\"></div>" ++
    "  <script>" ++
    "    addEventListener(\"scroll\", () => {" ++
    "      document.getElementById(\"churn\").style.width = (10 + (Math.round(window.pageYOffset / 100) % 7)) + \"px\";" ++
    "    });" ++
    "  </script>" ++
    "</body></html>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_fixed_position_scroll] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "position:fixed stays pinned to the viewport while the document scrolls")) {
        let ok = false;
        if (client.setViewport(600, 300) && client.setContent(FIXED_HTML)) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const r = (id) => {" ++
                "    const b = document.getElementById(id).getBoundingClientRect();" ++
                "    return [Math.round(b.x), Math.round(b.y), Math.round(b.width), Math.round(b.height)];" ++
                "  };" ++
                "  const before = r('bar');" ++
                "  window.scrollTo(0, 500);" ++
                "  const rects = { before, scrollY: window.pageYOffset, bar: r('bar'), inbar: r('inbar'), abs: r('abs'), stick: r('stick') };" ++
                "  return JSON.stringify(rects) === JSON.stringify({" ++
                "    before: [20, 10, 200, 40]," ++
                "    scrollY: 500," ++
                "    bar: [20, 10, 200, 40]," ++
                "    inbar: [25, 15, 50, 10]," ++
                "    abs: [30, -440, 80, 20]," ++
                "    stick: [0, 15, 100, 30]," ++
                "  });" ++
                "})()",
            );
        }
        checkCase(
            "e2e_fixed_position_scroll",
            *passed,
            *failed,
            "position:fixed stays pinned to the viewport while the document scrolls",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "position:fixed stays pinned after wheel-scrolling to the document end")) {
        let ok = false;
        if (client.setViewport(600, 300) && client.setContent(FIXED_HTML)) {
            let sent = client.dispatchMouseMove(300.0, 150.0);
            let i: usize = 0;
            while (i < 20 && sent) : (i += 1) {
                sent = client.dispatchMouseWheel(300.0, 150.0, 200.0);
            }
            if (sent) {
                const state_ok = client.evalTrue(
                    "(() => {" ++
                    "  const b = document.getElementById('bar').getBoundingClientRect();" ++
                    "  const s = document.getElementById('stick').getBoundingClientRect();" ++
                    "  const scrollY = Math.round(window.pageYOffset);" ++
                    "  const bar = [Math.round(b.x), Math.round(b.y)];" ++
                    "  const stick = [Math.round(s.x), Math.round(s.y)];" ++
                    "  return scrollY > 1000 && JSON.stringify(bar) === '[20,10]' && JSON.stringify(stick) === '[0,15]';" ++
                    "})()",
                );
                if (state_ok) {
                    if (png := client.captureScreenshotPng(alloc)) {
                        defer alloc.free(png);
                        const magenta = countPngMagentaPixels(alloc, png);
                        ok = (magenta == 0);
                    }
                }
            }
        }
        checkCase(
            "e2e_fixed_position_scroll",
            *passed,
            *failed,
            "position:fixed stays pinned after wheel-scrolling to the document end",
            ok,
        );
    }

    std.debug.print("[e2e_fixed_position_scroll] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
