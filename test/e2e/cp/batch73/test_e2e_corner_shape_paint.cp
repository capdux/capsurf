import { CdpClient, DecodedPng, decodePng, checkCase, shouldRunCase } from "./batch73_helpers";

struct Probe {
    label: []const u8,
    x: u32,
    y: u32,
    r: i32,
    g: i32,
    b: i32,
}

fn expectProbes(
    client: *CdpClient,
    alloc: std.mem.Allocator,
    boxes: []const u8,
    probes: []const Probe,
): bool {
    if (!client.setViewport(800, 200)) return false;

    let html: std.ArrayList(u8) = .empty;
    defer html.deinit(alloc);
    html.appendSlice(alloc, "<style>body { margin: 0; background: #fff }</style>") catch return false;
    html.appendSlice(alloc, boxes) catch return false;

    if (!client.setContent(html.items)) return false;

    const png_bytes = client.captureScreenshotPng(alloc) orelse return false;
    defer alloc.free(png_bytes);

    let png = decodePng(alloc, png_bytes) orelse return false;
    defer png.deinit(alloc);

    for (p of probes) {
        if (p.x >= png.width || p.y >= png.height) {
            std.debug.print(
                "[e2e_corner_shape_paint] ({d},{d}) outside {d}x{d} screenshot ({s})\n",
                .{ p.x, p.y, png.width, png.height, p.label },
            );
            return false;
        }
        const i: usize = (@as(usize, p.y) * @as(usize, png.width) + @as(usize, p.x)) * 4;
        if (i + 2 >= png.rgba.len) return false;
        const r: i32 = @as(i32, png.rgba[i]);
        const g: i32 = @as(i32, png.rgba[i + 1]);
        const b: i32 = @as(i32, png.rgba[i + 2]);
        const off: i32 = @as(i32, @intCast(@abs(r - p.r))) +
            @as(i32, @intCast(@abs(g - p.g))) +
            @as(i32, @intCast(@abs(b - p.b)));
        if (off >= 40) {
            std.debug.print(
                "[e2e_corner_shape_paint] {s}: rgb({d},{d},{d}) at ({d},{d}), expected ({d},{d},{d}), off={d}\n",
                .{ p.label, r, g, b, p.x, p.y, p.r, p.g, p.b, off },
            );
            return false;
        }
    }
    return true;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_corner_shape_paint] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "corner-shape cuts the background")) {
        const boxes =
            "<div style=\"position:absolute;left:20px;top:20px;width:100px;height:100px;background:rgb(0,128,0);border-radius:50px\"></div>" ++
            "<div style=\"position:absolute;left:160px;top:20px;width:100px;height:100px;background:rgb(0,128,0);border-radius:50px;corner-shape:bevel\"></div>" ++
            "<div style=\"position:absolute;left:300px;top:20px;width:100px;height:100px;background:rgb(0,128,0);border-radius:50px;corner-shape:scoop\"></div>" ++
            "<div style=\"position:absolute;left:440px;top:20px;width:100px;height:100px;background:rgb(0,128,0);border-radius:50px;corner-shape:squircle\"></div>" ++
            "<div style=\"position:absolute;left:580px;top:20px;width:100px;height:100px;background:rgb(0,128,0);border-radius:30px;corner-shape:notch\"></div>";
        const probes: []const Probe = [
            Probe{ label: "round keeps (20,20) of its radius box", x: 40, y: 40, r: 0, g: 128, b: 0 },
            Probe{ label: "round drops (10,10)", x: 30, y: 30, r: 255, g: 255, b: 255 },
            Probe{ label: "bevel cuts (20,20) off below its chord", x: 180, y: 40, r: 255, g: 255, b: 255 },
            Probe{ label: "bevel keeps (40,40)", x: 200, y: 60, r: 0, g: 128, b: 0 },
            Probe{ label: "scoop cuts (20,20) inside its concave arc", x: 320, y: 40, r: 255, g: 255, b: 255 },
            Probe{ label: "scoop keeps (40,40)", x: 340, y: 60, r: 0, g: 128, b: 0 },
            Probe{ label: "squircle keeps (10,10), outside round's arc", x: 450, y: 30, r: 0, g: 128, b: 0 },
            Probe{ label: "notch cuts its whole radius box", x: 605, y: 45, r: 255, g: 255, b: 255 },
            Probe{ label: "notch keeps the cross between its corners", x: 620, y: 60, r: 0, g: 128, b: 0 },
        ];
        const ok = expectProbes(*client, alloc, boxes, probes[0..]);
        checkCase("e2e_corner_shape_paint", *passed, *failed, "corner-shape cuts the background", ok);
    }

    if (shouldRunCase(case_filter, "corner-shape bends a solid border along the shape")) {
        const boxes =
            "<div style=\"position:absolute;left:20px;top:20px;width:80px;height:80px;background:rgb(0,128,0);border:10px solid rgb(0,0,255);border-radius:50px;corner-shape:bevel\"></div>" ++
            "<div style=\"position:absolute;left:160px;top:20px;width:80px;height:80px;background:rgb(0,128,0);border:10px solid rgb(0,0,255);border-top-color:rgb(255,0,0);border-radius:50px;corner-shape:scoop\"></div>";
        const probes: []const Probe = [
            Probe{ label: "the bevel border runs along the chord", x: 50, y: 50, r: 0, g: 0, b: 255 },
            Probe{ label: "the bevel's inner edge is the chord moved 10px in", x: 60, y: 60, r: 0, g: 128, b: 0 },
            Probe{ label: "the scoop's top edge takes the top colour", x: 210, y: 34, r: 255, g: 0, b: 0 },
            Probe{ label: "the scoop's right edge takes the right colour", x: 245, y: 70, r: 0, g: 0, b: 255 },
        ];
        const ok = expectProbes(*client, alloc, boxes, probes[0..]);
        checkCase("e2e_corner_shape_paint", *passed, *failed, "corner-shape bends a solid border along the shape", ok);
    }

    if (shouldRunCase(case_filter, "a thick border side keeps its colour to its own side of a shaped box")) {
        const boxes =
            "<div style=\"position:absolute;left:20px;top:20px;width:192px;height:24px;background:#fff;border-style:solid;border-width:4px 4px 12px 4px;border-color:rgb(255,0,0) rgb(0,200,0) rgb(0,0,255) rgb(255,165,0);border-radius:16px;corner-shape:bevel\"></div>" ++
            "<div style=\"position:absolute;left:300px;top:20px;width:100px;height:60px;background:#fff;border-style:solid;border-width:6px 40px 6px 6px;border-color:rgb(255,0,0) rgb(0,200,0) rgb(0,0,255) rgb(255,165,0);border-radius:30px;corner-shape:scoop\"></div>";
        const probes: []const Probe = [
            Probe{ label: "the 12px bottom leaves the top edge its own colour", x: 120, y: 22, r: 255, g: 0, b: 0 },
            Probe{ label: "the bottom edge takes the bottom colour", x: 120, y: 54, r: 0, g: 0, b: 255 },
            Probe{ label: "the 40px right side leaves the far top-left arc its own colour", x: 325, y: 41, r: 255, g: 0, b: 0 },
            Probe{ label: "the right side takes the right colour", x: 426, y: 56, r: 0, g: 200, b: 0 },
        ];
        const ok = expectProbes(*client, alloc, boxes, probes[0..]);
        checkCase(
            "e2e_corner_shape_paint",
            *passed,
            *failed,
            "a thick border side keeps its colour to its own side of a shaped box",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "outset shadows keep each corner's radius and shape")) {
        const boxes =
            "<div style=\"position:absolute;left:40px;top:40px;width:100px;height:100px;background:rgb(0,128,0);border-radius:50px;corner-shape:bevel;box-shadow:0 0 0 10px #000\"></div>" ++
            "<div style=\"position:absolute;left:200px;top:40px;width:100px;height:100px;background:rgb(0,128,0);border-radius:50px 0 0 0;box-shadow:0 0 0 10px #000\"></div>" ++
            "<div style=\"position:absolute;left:360px;top:40px;width:100px;height:100px;background:rgb(0,128,0);border-radius:20px;box-shadow:0 0 0 10px #000\"></div>";
        const probes: []const Probe = [
            Probe{ label: "the bevel's shadow follows the chord, not an arc", x: 48, y: 48, r: 255, g: 255, b: 255 },
            Probe{ label: "the bevel's shadow reaches 10px out along the chord", x: 56, y: 66, r: 0, g: 0, b: 0 },
            Probe{ label: "a sharp corner's shadow stays sharp", x: 308, y: 32, r: 0, g: 0, b: 0 },
            Probe{ label: "the round corner's radius grows by the spread", x: 200, y: 35, r: 255, g: 255, b: 255 },
            Probe{ label: "a uniform radius grows by the spread too", x: 357, y: 37, r: 255, g: 255, b: 255 },
        ];
        const ok = expectProbes(*client, alloc, boxes, probes[0..]);
        checkCase(
            "e2e_corner_shape_paint",
            *passed,
            *failed,
            "outset shadows keep each corner's radius and shape",
            ok,
        );
    }

    std.debug.print("[e2e_corner_shape_paint] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
