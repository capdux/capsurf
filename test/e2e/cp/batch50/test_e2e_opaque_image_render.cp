import {
    CdpClient,
    checkCase,
    shouldRunCase,
    extractJsonI64,
    decodePng,
    sleepMs,
} from "./batch50_helpers";

const FIXTURE = "https://ks.invalid/__fixtures/image-paint.html";
const CROSS_IMAGE = "https://ks-other.invalid/__fixtures/solid-red.png";
const SAME_IMAGE = "/__fixtures/solid-red.png";

struct ImageStats {
    count: i64,
    bytes: i64,
}

fn readImageStore(client: *CdpClient): ImageStats? {
    const res = client.send("Kitesurf.getMemoryStats", "{}") catch return null;
    defer client.alloc.free(res);
    const count = extractJsonI64(res, "retainedImageCount") orelse return null;
    const bytes = extractJsonI64(res, "retainedImageBytes") orelse return null;
    return ImageStats{ count: count, bytes: bytes };
}

fn settleImages(client: *CdpClient): bool {
    let i: usize = 0;
    while (i < 60) : (i += 1) {
        if (client.evalTrue("['a', 'b'].every((id) => document.getElementById(id).naturalWidth > 0)")) {
            return true;
        }
        sleepMs(100);
    }
    return false;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_opaque_image_render] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a withheld cross-origin image still rasters, alongside a same-origin one")) {
        let ok = false;
        if (client.setViewport(200, 200) && client.gotoLoad(FIXTURE, 15000)) {
            const ax = client.evalI64("(() => { const b = document.getElementById('a').getBoundingClientRect(); return Math.round(b.x + b.width / 2); })()") orelse -1;
            const ay = client.evalI64("(() => { const b = document.getElementById('a').getBoundingClientRect(); return Math.round(b.y + b.height / 2); })()") orelse -1;
            const bx = client.evalI64("(() => { const b = document.getElementById('b').getBoundingClientRect(); return Math.round(b.x + b.width / 2); })()") orelse -1;
            const by = client.evalI64("(() => { const b = document.getElementById('b').getBoundingClientRect(); return Math.round(b.y + b.height / 2); })()") orelse -1;
            if (ax >= 0 && ay >= 0 && bx >= 0 && by >= 0 && ay != by) {
                if (png_bytes := client.captureScreenshotPng(alloc)) {
                    defer alloc.free(png_bytes);
                    if (decoded := decodePng(alloc, png_bytes)) {
                        defer decoded.deinit(alloc);
                        ok = decoded.isRedAt(@intCast(ax), @intCast(ay)) &&
                            decoded.isRedAt(@intCast(bx), @intCast(by));
                    }
                }
            }
        }
        checkCase(
            "e2e_opaque_image_render",
            *passed,
            *failed,
            "a withheld cross-origin image still rasters, alongside a same-origin one",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "only a withheld image is keyed")) {
        let ok = false;
        const before_opt = readImageStore(*client);
        if (before := before_opt) {
            if (client.gotoLoad(FIXTURE, 15000) && settleImages(*client)) {
                if (after := readImageStore(*client)) {
                    if ((after.count - before.count) == 1 && after.bytes > before.bytes) {
                        ok = client.evalTrue(
                            "(async () => {" ++
                            "  const read = async (u) => {" ++
                            "    try {" ++
                            "      const r = await fetch(u);" ++
                            "      return { key: r.headers.get('x-kitesurf-resource-key'), bytes: (await r.arrayBuffer()).byteLength };" ++
                            "    } catch (e) {" ++
                            "      return { threw: (e && e.name) ? e.name : String(e) };" ++
                            "    }" ++
                            "  };" ++
                            "  const same = await read('" ++ SAME_IMAGE ++ "');" ++
                            "  const cross = await read('" ++ CROSS_IMAGE ++ "');" ++
                            "  return same.threw === undefined && same.key === null && same.bytes > 0 && cross.threw === 'TypeError';" ++
                            "})()",
                        );
                    }
                }
            }
        }
        checkCase(
            "e2e_opaque_image_render",
            *passed,
            *failed,
            "only a withheld image is keyed — a readable one keeps its bytes",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a withheld image arrives as dimensions, and nothing else")) {
        let ok = false;
        if (client.gotoLoad(FIXTURE, 15000) && settleImages(*client)) {
            ok = client.evalTrue(
                "(async () => {" ++
                "  const b = document.getElementById('b');" ++
                "  const w = b.naturalWidth;" ++
                "  const h = b.naturalHeight;" ++
                "  const complete = b.complete;" ++
                "  const cv = document.createElement('canvas');" ++
                "  cv.width = 8;" ++
                "  cv.height = 8;" ++
                "  document.body.appendChild(cv);" ++
                "  const cx = cv.getContext('2d');" ++
                "  let read = '';" ++
                "  try {" ++
                "    cx.drawImage(b, 0, 0);" ++
                "    await new Promise((r) => setTimeout(r, 300));" ++
                "    const d = cx.getImageData(4, 4, 1, 1).data;" ++
                "    read = d[0] + ',' + d[1] + ',' + d[2] + ',' + d[3];" ++
                "  } catch (e) {" ++
                "    read = 'THREW:' + ((e && e.name) ? e.name : String(e));" ++
                "  }" ++
                "  let fetched = '';" ++
                "  try {" ++
                "    const r = await fetch('" ++ CROSS_IMAGE ++ "');" ++
                "    fetched = 'OK:' + (await r.arrayBuffer()).byteLength;" ++
                "  } catch (e) {" ++
                "    fetched = 'THREW:' + ((e && e.name) ? e.name : String(e));" ++
                "  }" ++
                "  return w === 8 && h === 8 && complete === true && read.includes('SecurityError') && fetched === 'THREW:TypeError';" ++
                "})()",
            );
        }
        checkCase(
            "e2e_opaque_image_render",
            *passed,
            *failed,
            "a withheld image arrives as dimensions, and nothing else",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "there is no route back: the engine store is not page-reachable")) {
        let ok = false;
        if (before := readImageStore(*client)) {
            if (client.gotoLoad(FIXTURE, 15000) && settleImages(*client)) {
                if (after := readImageStore(*client)) {
                    if ((after.count - before.count) == 1) {
                        ok = client.evalTrue(
                            "(async () => {" ++
                            "  const pull = async (u) => {" ++
                            "    try {" ++
                            "      const p = await fetch(u);" ++
                            "      return p.ok ? 'BYTES:' + (await p.arrayBuffer()).byteLength : 'STATUS:' + p.status;" ++
                            "    } catch (e) {" ++
                            "      return 'THREW:' + (e && e.name ? e.name : String(e));" ++
                            "    }" ++
                            "  };" ++
                            "  const key = '9223372036854775809';" ++
                            "  const sentinel = await pull('http://kitesurf-resources/' + key);" ++
                            "  const asPath = await pull('/__ks_resource/' + key);" ++
                            "  const learnKey = await pull('" ++ CROSS_IMAGE ++ "');" ++
                            "  return !sentinel.startsWith('BYTES:') && !asPath.startsWith('BYTES:') && !learnKey.startsWith('BYTES:');" ++
                            "})()",
                        );
                    }
                }
            }
        }
        checkCase(
            "e2e_opaque_image_render",
            *passed,
            *failed,
            "there is no route back: the engine store is not page-reachable",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "same-origin SVG keeps its bytes, since usvg parses in the isolate")) {
        let ok = false;
        if (client.gotoDomContentLoaded(FIXTURE, 15000)) {
            ok = client.evalTrue(
                "fetch('/__fixtures/svg-document.svg?case=sized').then(async (r) => {" ++
                "  return r.headers.get('x-kitesurf-image-width') === null && (await r.arrayBuffer()).byteLength > 0;" ++
                "})",
            );
        }
        checkCase(
            "e2e_opaque_image_render",
            *passed,
            *failed,
            "same-origin SVG keeps its bytes, since usvg parses in the isolate",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "an image with no engine key still paints (hash fallback)")) {
        let ok = false;
        const html =
            "<html><body style=\"margin:0;background:#fff\">" ++
            "<img id=\"d\" style=\"display:block;width:40px;height:40px\" " ++
            "src=\"data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAgAAAAICAYAAADED76LAAAAEklEQVR42mP4z8DwHx9mGBkKAMLXf4HVAzL9AAAAAElFTkSuQmCC\">" ++
            "</body></html>";
        if (client.setViewport(200, 200) && client.setContent(html)) {
            if (png_bytes := client.captureScreenshotPng(alloc)) {
                defer alloc.free(png_bytes);
                if (decoded := decodePng(alloc, png_bytes)) {
                    defer decoded.deinit(alloc);
                    ok = decoded.isRedAt(20, 20);
                }
            }
        }
        checkCase(
            "e2e_opaque_image_render",
            *passed,
            *failed,
            "an image with no engine key still paints (hash fallback)",
            ok,
        );
    }

    std.debug.print("[e2e_opaque_image_render] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
