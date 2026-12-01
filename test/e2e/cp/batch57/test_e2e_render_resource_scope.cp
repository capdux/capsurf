import { CdpClient, checkCase, decodePng, shouldRunCase } from "./batch57_helpers";

const GREEN: []const u8 =
    "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAQAAAAECAIAAAAmkwkpAAAAD0lEQVR4nGNgWMCAQMRxAARDCgHeFFL0AAAAAElFTkSuQmCC";
const IMG: []const u8 =
    "<img src=\"" ++ GREEN ++ "\" style=\"display:block;width:100px;height:100px\">";

const REPLACE_PIXELS: []const u8 =
    "<script>" ++
    "  const dom = globalThis[Symbol.for(\"kitesurf.internals\")].domDebug;" ++
    "  dom.renderRbiResources = function (a, b, imageHashes) {" ++
    "    const count = imageHashes.length / 8;" ++
    "    const entry = 13 + 9 + 4 * 4 * 4;" ++
    "    const out = new Uint8Array(4 + count * entry);" ++
    "    const view = new DataView(out.buffer);" ++
    "    view.setUint32(0, count, true);" ++
    "    for (let i = 0; i < count; i++) {" ++
    "      const at = 4 + i * entry;" ++
    "      out[at] = 2;" ++
    "      out.set(imageHashes.subarray(i * 8, i * 8 + 8), at + 1);" ++
    "      view.setUint32(at + 9, 9 + 64, true);" ++
    "      view.setUint32(at + 13, 4, true);" ++
    "      view.setUint32(at + 17, 4, true);" ++
    "      out[at + 21] = 0;" ++
    "      for (let p = 0; p < 16; p++) out.set([255, 0, 0, 255], at + 22 + p * 4);" ++
    "    }" ++
    "    return out;" ++
    "  };" ++
    "</script>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_render_resource_scope] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a-documents-render-resources-do-not-reach-the-next-documents-screenshot")) {
        let ok = client.setViewport(200, 200) &&
            client.setContent("<!doctype html><body style=\"margin:0\">" ++ IMG ++ REPLACE_PIXELS);
        if (ok) {
            if (shot1 := client.captureScreenshotPng(alloc)) {
                defer alloc.free(shot1);
                if (png1 := decodePng(alloc, shot1)) {
                    defer png1.deinit(alloc);
                    const px = png1.scaledX(50);
                    const py = png1.scaledY(50);
                    ok = png1.channelAt(px, py, 0) > 200;
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        if (ok) {
            ok = client.setContent("<!doctype html><body style=\"margin:0\">" ++ IMG ++ "<!-- next -->");
        }
        if (ok) {
            if (shot2 := client.captureScreenshotPng(alloc)) {
                defer alloc.free(shot2);
                if (png2 := decodePng(alloc, shot2)) {
                    defer png2.deinit(alloc);
                    const px = png2.scaledX(50);
                    const py = png2.scaledY(50);
                    const r = png2.channelAt(px, py, 0);
                    const g = png2.channelAt(px, py, 1);
                    ok = r < 80 && g > 120;
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        checkCase(
            "e2e_render_resource_scope",
            *passed,
            *failed,
            "a-documents-render-resources-do-not-reach-the-next-documents-screenshot",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a-font-key-on-an-image-response-does-not-re-key-the-image")) {
        let ok = client.resetTarget() &&
            client.setViewport(200, 200) &&
            client.gotoLoad("https://ks.invalid/__fixtures/font-key-images.html", 30_000);
        if (ok) {
            if (shot := client.captureScreenshotPng(alloc)) {
                defer alloc.free(shot);
                if (png := decodePng(alloc, shot)) {
                    defer png.deinit(alloc);
                    const red_g = png.channelAt(png.scaledX(50), png.scaledY(50), 1);
                    const orange_g = png.channelAt(png.scaledX(50), png.scaledY(150), 1);
                    ok = red_g < 20 && orange_g > 30;
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        checkCase(
            "e2e_render_resource_scope",
            *passed,
            *failed,
            "a-font-key-on-an-image-response-does-not-re-key-the-image",
            ok,
        );
    }

    std.debug.print("[e2e_render_resource_scope] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
