import {
    CdpClient,
    checkCase,
    shouldRunCase,
    extractJsonInt,
} from "./batch34_helpers";

const HOST: []const u8 = "https://ks.invalid/__fixtures/webfont.html";

struct RetainedMem {
    count: i64,
    bytes: i64,
}

struct FontLoad {
    width_ok: bool,
    retained_count: i64,
    retained_bytes: i64,
}

fn readRetained(client: *CdpClient): (RetainedMem)? {
    let params_buf: [256]u8 = undefined;
    const params = std.fmt.bufPrint(
        &params_buf,
        "{{\"targetId\":\"{s}\"}}",
        .{client.targetId()},
    ) catch return null;
    const res = client.send("Kitesurf.getMemoryStats", params) catch return null;
    defer client.alloc.free(res);

    const cnt = extractJsonInt(res, "retainedImageCount") orelse return null;
    const bytes = extractJsonInt(res, "retainedImageBytes") orelse return null;
    return RetainedMem{ count: cnt, bytes: bytes };
}

fn loadWebfont(client: *CdpClient): (FontLoad)? {
    const before = readRetained(client) orelse return null;
    if (!client.navigate(HOST)) return null;
    if (!client.waitForTitle("FONTSETTLED", 20000)) return null;
    const width_ok = client.evalTrue(
        "(() => {" ++
        "  const w = (id) => document.getElementById(id).getBoundingClientRect().width;" ++
        "  const wf = w('wf');" ++
        "  const fb = w('fallback');" ++
        "  return typeof wf === 'number' && typeof fb === 'number' && Number.isFinite(wf) && Number.isFinite(fb) && wf > fb * 1.1;" ++
        "})()",
    );
    const after = readRetained(client) orelse return null;
    return FontLoad{
        width_ok: width_ok,
        retained_count: after.count - before.count,
        retained_bytes: after.bytes - before.bytes,
    };
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    if (shouldRunCase(case_filter, "a pixel-free session retains nothing: the face is substituted, not kept")) {
        let ok = false;
        if (client := CdpClient.launchSkipRaster(alloc, port, dir) catch |e| {
            std.debug.print("[e2e_gateway_font_shaping] launchSkipRaster error: {any}\n", .{e});
            null
        }) {
            let c = client;
            defer c.deinit();
            defer c.close();
            if (r := loadWebfont(*c)) {
                ok = r.width_ok && r.retained_count == 0 && r.retained_bytes == 0;
            }
        }
        checkCase(
            "e2e_gateway_font_shaping",
            *passed,
            *failed,
            "a pixel-free session retains nothing: the face is substituted, not kept",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a paint session keeps the full face for the renderer to pull")) {
        let ok = false;
        if (client := CdpClient.launch(alloc, port, dir) catch |e| {
            std.debug.print("[e2e_gateway_font_shaping] launch error: {any}\n", .{e});
            null
        }) {
            let c = client;
            defer c.deinit();
            defer c.close();
            if (r := loadWebfont(*c)) {
                ok = r.width_ok && r.retained_count == 1 && r.retained_bytes > 1000;
            }
        }
        checkCase(
            "e2e_gateway_font_shaping",
            *passed,
            *failed,
            "a paint session keeps the full face for the renderer to pull",
            ok,
        );
    }

    std.debug.print("[e2e_gateway_font_shaping] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
