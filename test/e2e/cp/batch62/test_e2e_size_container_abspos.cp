import { CdpClient, checkCase, decodePng, shouldRunCase } from "./batch62_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_size_container_abspos] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const c1 = "an abspos box escapes a size container to its positioned ancestor";
    if (shouldRunCase(case_filter, c1)) {
        let ok = false;
        if (client.setViewport(200, 200)) {
            const html =
                "<!doctype html>" ++
                "<style>body { margin: 0; background: #fff }</style>" ++
                "<div style=\"position: relative; width: 100px; height: 100px; background: #e00\">" ++
                "  <div style=\"container-type: inline-size; height: 0\">" ++
                "    <div style=\"position: absolute; inset: 0; background: rgb(0, 128, 0)\"></div>" ++
                "  </div>" ++
                "</div>";
            if (client.setContent(html)) {
                if (png_bytes := client.captureScreenshotPng(alloc)) {
                    defer alloc.free(png_bytes);
                    if (decoded := decodePng(alloc, png_bytes)) {
                        defer decoded.deinit(alloc);
                        if (box := decoded.bboxGreen(0, 200)) {
                            ok = box.x == 0 && box.y == 0 && box.w == 100 && box.h == 100;
                        }
                    }
                }
            }
        }
        checkCase("e2e_size_container_abspos", *passed, *failed, c1, ok);
    }

    std.debug.print("[e2e_size_container_abspos] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
