import { CdpClient, checkCase, shouldRunCase } from "./batch25_helpers";

const PAGE_HTML =
    "<!doctype html><body style=\"margin:0\">" ++
    "<iframe id=\"f\" src=\"https://ks-other.invalid/__fixtures/oopif-child-red.html\" " ++
    "width=\"40\" height=\"40\" style=\"border:0\"></iframe>" ++
    "<canvas id=\"c\" width=\"2\" height=\"1\"></canvas>" ++
    "<script>" ++
    "  window.readCanvas = function (route) {" ++
    "    const frame = document.getElementById(\"f\");" ++
    "    const ctx = document.getElementById(\"c\").getContext(\"2d\");" ++
    "    const op = { o: \"drawImage\", s: \"img\", id: frame._id, oc: true, a: [0, 0, 2, 1, 0, 0, 2, 1] };" ++
    "    const stringify = JSON.stringify;" ++
    "    const push = Array.prototype.push;" ++
    "    if (route === \"json\") {" ++
    "      JSON.stringify = function (value, ...rest) {" ++
    "        if (Array.isArray(value) && value.some((o) => o && o.o === \"fillRect\")) {" ++
    "          return stringify([{ o: \"resize\", a: [2, 1] }, op]);" ++
    "        }" ++
    "        return stringify(value, ...rest);" ++
    "      };" ++
    "    } else {" ++
    "      Array.prototype.push = function (...items) {" ++
    "        if (items[0] && items[0].o === \"fillRect\") items = [op];" ++
    "        return push.apply(this, items);" ++
    "      };" ++
    "    }" ++
    "    try {" ++
    "      ctx.fillRect(1, 0, 1, 1);" ++
    "      return Array.from(ctx.getImageData(0, 0, 1, 1).data).join(\",\");" ++
    "    } finally {" ++
    "      JSON.stringify = stringify;" ++
    "      Array.prototype.push = push;" ++
    "    }" ++
    "  };" ++
    "</script></body>";

fn runRouteCase(client: *CdpClient, alloc: std.mem.Allocator, route: []const u8): bool {
    if (!client.navigate("https://ks.invalid/canvas-sources.html")) return false;
    if (png := client.captureScreenshotPng(alloc)) {
        alloc.free(png);
    } else {
        return false;
    }
    let expr_buf: [128]u8 = undefined;
    const expr = std.fmt.bufPrint(
        &expr_buf,
        "window.readCanvas('{s}') === '0,0,0,0'",
        .{route},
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
        std.debug.print("[e2e_canvas_batch_sources] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const enc_len = std.base64.standard.Encoder.calcSize(PAGE_HTML.len);
    const b64_buf = alloc.alloc(u8, enc_len) catch return false;
    defer alloc.free(b64_buf);
    const page_b64 = std.base64.standard.Encoder.encode(b64_buf, PAGE_HTML);

    client.setInterceptHtml("/canvas-sources.html", page_b64);
    if (!client.enableFetch()) {
        std.debug.print("[e2e_canvas_batch_sources] Fetch.enable failed\n", .{});
        return false;
    }

    if (shouldRunCase(case_filter, "a-canvas-cannot-read-a-cross-origin-iframess-pixels-json")) {
        const ok = runRouteCase(*client, alloc, "json");
        checkCase(
            "e2e_canvas_batch_sources",
            *passed,
            *failed,
            "a-canvas-cannot-read-a-cross-origin-iframess-pixels-json",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a-canvas-cannot-read-a-cross-origin-iframess-pixels-push")) {
        const ok = runRouteCase(*client, alloc, "push");
        checkCase(
            "e2e_canvas_batch_sources",
            *passed,
            *failed,
            "a-canvas-cannot-read-a-cross-origin-iframess-pixels-push",
            ok,
        );
    }

    std.debug.print("[e2e_canvas_batch_sources] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
