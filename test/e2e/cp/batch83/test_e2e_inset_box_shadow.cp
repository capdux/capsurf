import {
    CdpClient,
    checkCase,
    decodePng,
    DecodedPng,
    shouldRunCase,
} from "./batch83_helpers";

const HTML: []const u8 =
    "<!doctype html><html><body style=\"margin:0;background:#fff\">" ++
    "<div id=\"stack\" style=\"position:relative;margin:10px;height:200px;background:#ff5e1f;border-radius:12px;" ++
    "  box-shadow: 1px 6px 6px 0 #fff3 inset, 0 0 0px 0 #ffffff59 inset, 0 4px 12px 0 #00000005, 0 0 0px 0 #00000005, 0 2px 12px 0 #00000008\"></div>" ++
    "<div id=\"single\" style=\"position:relative;margin:10px;height:200px;background:#ff5e1f;border-radius:12px;" ++
    "  box-shadow: 1px 6px 6px 0 #fff3 inset\"></div>" ++
    "<div id=\"control\" style=\"position:relative;margin:10px;height:100px;background:#ff5e1f;border-radius:12px\"></div>" ++
    "</body></html>";

fn checkOrangePixel(png: DecodedPng, x: u32, y: u32): bool {
    if (x >= png.width || y >= png.height) return false;
    const idx = (@as(usize, y) * @as(usize, png.width) + @as(usize, x)) * 4;
    const r: i32 = @as(i32, png.rgba[idx]);
    const g: i32 = @as(i32, png.rgba[idx + 1]);
    const b: i32 = @as(i32, png.rgba[idx + 2]);
    const a: i32 = @as(i32, png.rgba[idx + 3]);
    if (a != 255) return false;
    const diff: i32 = @intCast(@abs(r - 255) + @abs(g - 94) + @abs(b - 31));
    return diff < 30;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_inset_box_shadow] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const case_name = "inset box-shadow keeps the element background painted";
    if (shouldRunCase(case_filter, case_name)) {
        let ok = false;
        if (client.setViewport(800, 640) && client.gotoDataHtmlDomContentLoaded(HTML, 15000)) {
            if (png_bytes := client.captureScreenshotPng(alloc)) {
                defer alloc.free(png_bytes);
                if (png := decodePng(alloc, png_bytes)) {
                    defer alloc.free(png.rgba);
                    ok = checkOrangePixel(png, 400, 110) &&
                        checkOrangePixel(png, 400, 320) &&
                        checkOrangePixel(png, 400, 480);
                }
            }
        }
        checkCase("e2e_inset_box_shadow", *passed, *failed, case_name, ok);
    }

    std.debug.print("[e2e_inset_box_shadow] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
