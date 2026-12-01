import {
    CdpClient,
    checkCase,
    shouldRunCase,
    sleepMs,
    decodePng,
    redBboxInRange,
} from "./batch26_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_canvas_text_upgrade] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "canvas fillText rasterizes with ink on a paint session")) {
        let ok = client.setViewport(600, 300);
        if (ok) {
            ok = client.setContent(
                "<style>body { margin: 0; background: #fff }</style>" ++
                "<script>" ++
                "  var c = document.createElement('canvas');" ++
                "  c.id = 'c';" ++
                "  c.width = 400;" ++
                "  c.height = 100;" ++
                "  document.body.appendChild(c);" ++
                "  var ctx = c.getContext('2d');" ++
                "  ctx.fillStyle = '#f00';" ++
                "  ctx.font = '32px sans-serif';" ++
                "  ctx.fillText('Canvas Text', 10, 60);" ++
                "  setTimeout(function () { document.title = 'DRAWN'; }, 300);" ++
                "</script>",
            );
        }

        let drawn = false;
        if (ok) {
            let tries: u32 = 0;
            while (tries < 400) : (tries += 1) {
                if (client.evalTrue("document.title === 'DRAWN'")) {
                    drawn = true;
                    break;
                }
                sleepMs(50);
            }
        }

        let ink_ok = false;
        if (drawn) {
            sleepMs(500);
            if (shot := client.captureScreenshotPng(alloc)) {
                defer alloc.free(shot);
                if (png := decodePng(alloc, shot)) {
                    defer alloc.free(png.rgba);
                    if (red := redBboxInRange(png, 0, 100)) {
                        ink_ok = red.w > 60 && red.w < 300 && red.h > 10 && red.h < 60;
                    }
                }
            }
        }

        checkCase(
            "e2e_canvas_text_upgrade",
            *passed,
            *failed,
            "canvas fillText rasterizes with ink on a paint session",
            ink_ok,
        );
    }

    std.debug.print("[e2e_canvas_text_upgrade] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
