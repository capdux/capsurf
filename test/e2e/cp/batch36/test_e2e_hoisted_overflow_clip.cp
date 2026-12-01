import {
    CdpClient,
    checkCase,
    shouldRunCase,
    decodePng,
    bboxColorInRange,
    Bbox,
} from "./batch36_helpers";

const HTML: []const u8 =
    "<!doctype html>" ++
    "<meta charset=\"utf-8\">" ++
    "<style>" ++
    "  body { margin: 0; background: #fff }" ++
    "  .z { position: absolute; z-index: 1 }" ++
    "  .band { height: 120px; position: relative }" ++
    "</style>" ++
    "<div class=\"band\">" ++
    "  <div style=\"position: absolute; left: 20px; top: 20px; width: 60px; height: 60px; overflow: hidden\">" ++
    "    <div style=\"position: relative\">" ++
    "      <div class=\"z\" style=\"left: 20px; top: 20px; width: 100px; height: 100px; background: #e00\"></div>" ++
    "    </div>" ++
    "  </div>" ++
    "</div>" ++
    "<div class=\"band\">" ++
    "  <div id=\"scroller\" style=\"position: absolute; left: 20px; top: 0; width: 120px; height: 80px; overflow: auto\">" ++
    "    <div style=\"height: 300px; position: relative\">" ++
    "      <div class=\"z\" style=\"left: 10px; top: 50px; width: 50px; height: 200px; background: #00e\"></div>" ++
    "    </div>" ++
    "  </div>" ++
    "</div>" ++
    "<div class=\"band\">" ++
    "  <div style=\"width: 20px; height: 20px; overflow: hidden\">" ++
    "    <div class=\"z\" style=\"left: 40px; top: 0; width: 40px; height: 40px; background: #080\"></div>" ++
    "  </div>" ++
    "</div>" ++
    "<div style=\"height: 0; overflow: hidden\">" ++
    "  <div style=\"position: relative\">" ++
    "    <div class=\"z\" style=\"left: 0; top: 0; width: 300px; height: 300px; background: #e00\"></div>" ++
    "  </div>" ++
    "</div>" ++
    "<script>document.getElementById(\"scroller\").scrollTop = 40</script>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_hoisted_overflow_clip] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const case_name = "overflow clips between a stacking context and a hoisted box still clip it";
    if (shouldRunCase(case_filter, case_name)) {
        let ok = false;
        if (client.setViewport(400, 480) && client.setContent(HTML)) {
            if (shot := client.captureScreenshotPng(alloc)) {
                defer alloc.free(shot);
                if (png := decodePng(alloc, shot)) {
                    defer alloc.free(png.rgba);
                    const red_box = bboxColorInRange(png, 0, 120, 1);
                    const blue_box = bboxColorInRange(png, 120, 240, 2);
                    const green_box = bboxColorInRange(png, 240, 360, 3);
                    const collapsed_red = bboxColorInRange(png, 120, 480, 1);

                    let r_ok = false;
                    if (rb := red_box) {
                        r_ok = rb.eql(Bbox{ x: 40, y: 40, w: 40, h: 40 });
                    }
                    let b_ok = false;
                    if (bb := blue_box) {
                        b_ok = bb.eql(Bbox{ x: 30, y: 10, w: 50, h: 70 });
                    }
                    let g_ok = false;
                    if (gb := green_box) {
                        g_ok = gb.eql(Bbox{ x: 40, y: 0, w: 40, h: 40 });
                    }
                    const c_ok = collapsed_red == null;
                    ok = r_ok && b_ok && g_ok && c_ok;
                }
            }
        }
        checkCase("e2e_hoisted_overflow_clip", *passed, *failed, case_name, ok);
    }

    std.debug.print("[e2e_hoisted_overflow_clip] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
