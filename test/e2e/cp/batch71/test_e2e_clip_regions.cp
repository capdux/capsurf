import {
    CdpClient,
    checkCase,
    decodePng,
    redBboxInRange,
    shouldRunCase,
} from "./batch71_helpers";

const CLIP_HTML: []const u8 =
    "<!doctype html>" ++
    "<meta charset=\"utf-8\">" ++
    "<style>" ++
    "  body { margin: 0; background: #fff; font: 16px/1 monospace }" ++
    "  .band { position: relative; height: 60px }" ++
    "  .c { position: absolute; left: 8px; top: 10px; width: 200px; height: 30px; background: #e00 }" ++
    "  #inset50 { clip-path: inset(50%) }" ++
    "  #legacy-zero { clip: rect(0, 0, 0, 0) }" ++
    "  #inset0 { clip-path: inset(0) }" ++
    "  #rect-topleft { clip: rect(0, 60px, 20px, 0) }" ++
    "  #both { clip: rect(0, 60px, 20px, 0); clip-path: inset(0 0 0 20px) }" ++
    "  #one-pixel { clip: rect(14px, 101px, 15px, 100px) }" ++
    "  #outline-only { clip-path: inset(50%); outline: 2px solid #e00 }" ++
    "</style>" ++
    "<div class=\"band\"><div class=\"c\" id=\"inset50\"></div></div>" ++
    "<div class=\"band\"><div class=\"c\" id=\"legacy-zero\"></div></div>" ++
    "<div class=\"band\"><div class=\"c\" id=\"inset0\"></div></div>" ++
    "<div class=\"band\"><div class=\"c\" id=\"rect-topleft\"></div></div>" ++
    "<div class=\"band\"><div class=\"c\" id=\"both\"></div></div>" ++
    "<div class=\"band\"><div class=\"c\" id=\"one-pixel\"></div></div>" ++
    "<div class=\"band\"><div class=\"c\" id=\"outline-only\"></div></div>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_clip_regions] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "empty clip regions hide the box and partial ones keep their extent")) {
        let ok = false;
        if (client.setViewport(400, 480) && client.gotoDataHtmlDomContentLoaded(CLIP_HTML, 15000)) {
            if (png_bytes := client.captureScreenshotPng(alloc)) {
                defer alloc.free(png_bytes);
                if (png := decodePng(alloc, png_bytes)) {
                    defer alloc.free(png.rgba);
                    const b0 = redBboxInRange(png, 0, 60);
                    const b1 = redBboxInRange(png, 60, 120);
                    const b2 = redBboxInRange(png, 120, 180);
                    const b3 = redBboxInRange(png, 180, 240);
                    const b4 = redBboxInRange(png, 240, 300);
                    const b5 = redBboxInRange(png, 300, 360);
                    const b2_ok = if (v := b2) (v.x == 8 && v.w == 200 && v.h == 30) else false;
                    const b3_ok = if (v := b3) (v.x == 8 && v.y == 10 && v.w == 60 && v.h == 20) else false;
                    const b4_ok = if (v := b4) (v.x == 28 && v.y == 10 && v.w == 40 && v.h == 20) else false;
                    const b5_ok = if (v := b5) (v.x == 108 && v.y == 24 && v.w == 1 && v.h == 1) else false;
                    ok = (b0 == null) && (b1 == null) && b2_ok && b3_ok && b4_ok && b5_ok;
                }
            }
        }
        checkCase(
            "e2e_clip_regions",
            *passed,
            *failed,
            "empty clip regions hide the box and partial ones keep their extent",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "an empty clip region still leaves the outline ring")) {
        let ok = false;
        if (client.setViewport(400, 480) && client.gotoDataHtmlDomContentLoaded(CLIP_HTML, 15000)) {
            if (png_bytes := client.captureScreenshotPng(alloc)) {
                defer alloc.free(png_bytes);
                if (png := decodePng(alloc, png_bytes)) {
                    defer alloc.free(png.rgba);
                    const b6 = redBboxInRange(png, 360, 420);
                    ok = if (v := b6) (v.x == 6 && v.y == 8 && v.w == 204 && v.h == 34) else false;
                }
            }
        }
        checkCase(
            "e2e_clip_regions",
            *passed,
            *failed,
            "an empty clip region still leaves the outline ring",
            ok,
        );
    }

    std.debug.print("[e2e_clip_regions] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
