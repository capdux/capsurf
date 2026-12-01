import {
    CdpClient,
    checkCase,
    shouldRunCase,
    extractJsonString,
    countBlueishPixelsInPngBox,
} from "./batch25_helpers";

const FIXTURE = "https://ks.invalid/__fixtures/canvas-drawimage.html";

fn runRecheckCase(client: *CdpClient, changed: []const u8): bool {
    if (!client.navigate(FIXTURE)) return false;
    if (!client.evalTrue("(async () => { await window.__ks_canvas_ready; return true; })()")) {
        return false;
    }
    let expr_buf: [2048]u8 = undefined;
    const expr = std.fmt.bufPrint(
        &expr_buf,
        "(() => {{" ++
        "  const changed = '{s}';" ++
        "  const image = document.getElementById('same');" ++
        "  if (!(image instanceof HTMLImageElement)) return false;" ++
        "  const canvas = document.createElement('canvas');" ++
        "  canvas.width = canvas.height = 8;" ++
        "  const context = canvas.getContext('2d');" ++
        "  if (!context) return false;" ++
        "  context.drawImage(image, 0, 0);" ++
        "  const same = Array.from(context.getImageData(4, 4, 1, 1).data);" ++
        "  if (changed === 'src') {{" ++
        "    image.setAttribute('src', 'https://ks-other.invalid/__fixtures/solid-red.png');" ++
        "  }} else if (changed === 'base') {{" ++
        "    const base = document.createElement('base');" ++
        "    base.href = 'https://ks-other.invalid/';" ++
        "    document.head.appendChild(base);" ++
        "  }} else {{" ++
        "    image.setAttribute('src', 'http://[');" ++
        "  }}" ++
        "  const imageId = Reflect.get(image, '_id');" ++
        "  if (typeof imageId !== 'number') return false;" ++
        "  const forged = {{ _id: imageId, tagName: 'CANVAS', src: 'data:,', complete: true, naturalWidth: 8 }};" ++
        "  const taint = (usePattern) => {{" ++
        "    canvas.width = 8;" ++
        "    if (usePattern) {{" ++
        "      const pattern = Reflect.apply(context.createPattern, context, [forged, 'repeat']);" ++
        "      if (!pattern) return 'no-pattern';" ++
        "      if (!Reflect.set(context, 'fillStyle', pattern)) return 'reject-pattern';" ++
        "      context.fillRect(0, 0, 8, 8);" ++
        "    }} else {{" ++
        "      Reflect.apply(context.drawImage, context, [forged, 0, 0]);" ++
        "    }}" ++
        "    try {{ context.getImageData(0, 0, 1, 1); return 'readable'; }}" ++
        "    catch (err) {{ return (err && err.name) ? err.name : String(err); }}" ++
        "  }};" ++
        "  return same.length === 4 && same[0] === 255 && same[1] === 0 && same[2] === 0 && same[3] === 255" ++
        "    && taint(false) === 'SecurityError' && taint(true) === 'SecurityError';" ++
        "}})()",
        .{changed},
    ) catch return false;
    return client.evalTrue(expr);
}

fn runSrcsetOrPictureCase(client: *CdpClient, kind: []const u8): bool {
    if (!client.navigate(FIXTURE)) return false;
    let expr_buf: [1536]u8 = undefined;
    const expr = std.fmt.bufPrint(
        &expr_buf,
        "(async () => {{" ++
        "  const kind = '{s}';" ++
        "  const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));" ++
        "  const img = document.createElement('img');" ++
        "  img.setAttribute('src', '/__fixtures/tiny.png');" ++
        "  const cross = 'https://ks-other.invalid/__fixtures/solid-red.png 2x';" ++
        "  if (kind === 'srcset') {{" ++
        "    img.setAttribute('srcset', cross);" ++
        "    document.body.appendChild(img);" ++
        "  }} else {{" ++
        "    const picture = document.createElement('picture');" ++
        "    const source = document.createElement('source');" ++
        "    source.setAttribute('srcset', cross);" ++
        "    picture.appendChild(source);" ++
        "    picture.appendChild(img);" ++
        "    document.body.appendChild(picture);" ++
        "  }}" ++
        "  for (let i = 0; i < 100 && img.naturalWidth === 0; i++) await sleep(50);" ++
        "  const natural = img.naturalWidth + 'x' + img.naturalHeight;" ++
        "  const canvas = document.createElement('canvas');" ++
        "  canvas.width = canvas.height = 8;" ++
        "  const context = canvas.getContext('2d');" ++
        "  if (!context) return false;" ++
        "  context.drawImage(img, 0, 0);" ++
        "  await sleep(300);" ++
        "  try {{" ++
        "    const pixel = context.getImageData(4, 4, 1, 1).data;" ++
        "    return false;" ++
        "  }} catch (err) {{" ++
        "    const name = (err && err.name) ? err.name : String(err);" ++
        "    return (name + ':' + natural) === 'SecurityError:8x8';" ++
        "  }}" ++
        "}})()",
        .{kind},
    ) catch return false;
    return client.evalTrue(expr);
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_canvas_image_bytes] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "same-origin-drawimage-composites-and-stays-readable")) {
        let ok = false;
        if (client.navigate(FIXTURE)) {
            ok = client.evalTrue(
                "(async () => {" ++
                "  await window.__ks_canvas_ready;" ++
                "  const r = window.__ks_canvas;" ++
                "  return r !== null && r.sameNat === '8x8:true' && r.crossNat === '8x8:true' && r.same === '255,0,0,255';" ++
                "})()",
            );
        }
        checkCase(
            "e2e_canvas_image_bytes",
            *passed,
            *failed,
            "same-origin-drawimage-composites-and-stays-readable",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "canvas-sources-recheck-src-changes-rather-than-caller-fields")) {
        const ok = runRecheckCase(*client, "src");
        checkCase(
            "e2e_canvas_image_bytes",
            *passed,
            *failed,
            "canvas-sources-recheck-src-changes-rather-than-caller-fields",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "canvas-sources-recheck-base-changes-rather-than-caller-fields")) {
        const ok = runRecheckCase(*client, "base");
        checkCase(
            "e2e_canvas_image_bytes",
            *passed,
            *failed,
            "canvas-sources-recheck-base-changes-rather-than-caller-fields",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "canvas-sources-recheck-invalid-changes-rather-than-caller-fields")) {
        const ok = runRecheckCase(*client, "invalid");
        checkCase(
            "e2e_canvas_image_bytes",
            *passed,
            *failed,
            "canvas-sources-recheck-invalid-changes-rather-than-caller-fields",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a-cross-origin-srcset-candidate-taints-the-canvas")) {
        const ok = runSrcsetOrPictureCase(*client, "srcset");
        checkCase(
            "e2e_canvas_image_bytes",
            *passed,
            *failed,
            "a-cross-origin-srcset-candidate-taints-the-canvas",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a-cross-origin-picture-candidate-taints-the-canvas")) {
        const ok = runSrcsetOrPictureCase(*client, "picture");
        checkCase(
            "e2e_canvas_image_bytes",
            *passed,
            *failed,
            "a-cross-origin-picture-candidate-taints-the-canvas",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "cross-origin-drawimage-taints-the-canvas-and-paints-nothing")) {
        let ok = false;
        if (client.navigate(FIXTURE)) {
            const taint_ok = client.evalTrue(
                "(async () => {" ++
                "  await window.__ks_canvas_ready;" ++
                "  const r = window.__ks_canvas;" ++
                "  return r !== null" ++
                "    && typeof r.cross === 'string' && r.cross.startsWith('THREW:') && r.cross.includes('SecurityError')" ++
                "    && typeof r.crossSvg === 'string' && r.crossSvg.startsWith('THREW:') && r.crossSvg.includes('SecurityError');" ++
                "})()",
            );
            if (taint_ok) {
                if (box_res := client.evaluate(
                    "(() => {" ++
                    "  const c = document.getElementById('c3');" ++
                    "  if (!(c instanceof HTMLCanvasElement)) return 'err';" ++
                    "  const r = c.getBoundingClientRect();" ++
                    "  return Math.round(r.x) + '|' + Math.round(r.y) + '|' + Math.round(r.width) + '|' + Math.round(r.height);" ++
                    "})()",
                ) catch null) {
                    defer alloc.free(box_res);
                    if (val := extractJsonString(box_res, "value")) {
                        let it = std.mem.splitScalar(u8, val, '|');
                        const sx = it.next() orelse "";
                        const sy = it.next() orelse "";
                        const sw = it.next() orelse "";
                        const sh = it.next() orelse "";
                        const bx = std.fmt.parseInt(i32, sx, 10) catch -1;
                        const by = std.fmt.parseInt(i32, sy, 10) catch -1;
                        const bw = std.fmt.parseInt(i32, sw, 10) catch -1;
                        const bh = std.fmt.parseInt(i32, sh, 10) catch -1;
                        if (bx >= 0 && by >= 0 && bw > 0 && bh > 0) {
                            if (png := client.captureScreenshotPng(alloc)) {
                                defer alloc.free(png);
                                if (cnt := countBlueishPixelsInPngBox(alloc, png, bx, by, bw, bh)) {
                                    ok = (cnt == 0);
                                }
                            }
                        }
                    }
                }
            }
        }
        checkCase(
            "e2e_canvas_image_bytes",
            *passed,
            *failed,
            "cross-origin-drawimage-taints-the-canvas-and-paints-nothing",
            ok,
        );
    }

    std.debug.print("[e2e_canvas_image_bytes] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
