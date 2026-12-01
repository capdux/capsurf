import { CdpClient, checkCase, shouldRunCase, sleepMs } from "./batch26_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_canvas_natural_size] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a canvas keeps its natural size in a narrower container, as in Chrome")) {
        const set_ok = client.setContent(
            "<style>body { margin: 0 } div { width: 200px; height: 100px; position: relative }</style>" ++
            "<div><canvas id=\"flow\" width=\"400\" height=\"300\"></canvas></div>" ++
            "<div><canvas id=\"abspos\" width=\"400\" height=\"300\" style=\"position: absolute; top: 0; left: 0\"></canvas></div>" ++
            "<div style=\"width: 100px\"><canvas id=\"default\"></canvas></div>" ++
            "<div><canvas id=\"capped\" width=\"400\" height=\"300\" style=\"max-width: 100%\"></canvas></div>" ++
            "<div><img id=\"img\" src=\"data:image/svg+xml,%3Csvg%20xmlns%3D%22http%3A%2F%2Fwww.w3.org%2F2000%2Fsvg%22%20width%3D%22400%22%20height%3D%22300%22%2F%3E\"></div>",
        );

        let img_ready = false;
        if (set_ok) {
            let tries: u32 = 0;
            while (tries < 250) : (tries += 1) {
                if (client.evalTrue("(document.getElementById('img')?.getBoundingClientRect().width ?? 0) > 0")) {
                    img_ready = true;
                    break;
                }
                sleepMs(20);
            }
        }

        const sizes_ok = img_ready && client.evalTrue(
            "(() => {" ++
            "  const sizes = Object.fromEntries(['flow', 'abspos', 'default', 'capped', 'img'].map((id) => {" ++
            "    const r = document.getElementById(id)?.getBoundingClientRect();" ++
            "    return [id, r ? [r.width, r.height] : null];" ++
            "  }));" ++
            "  return JSON.stringify(sizes) === JSON.stringify({" ++
            "    flow: [400, 300]," ++
            "    abspos: [400, 300]," ++
            "    default: [300, 150]," ++
            "    capped: [200, 150]," ++
            "    img: [200, 150]" ++
            "  });" ++
            "})()",
        );

        checkCase(
            "e2e_canvas_natural_size",
            *passed,
            *failed,
            "a canvas keeps its natural size in a narrower container, as in Chrome",
            sizes_ok,
        );
    }

    std.debug.print("[e2e_canvas_natural_size] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
