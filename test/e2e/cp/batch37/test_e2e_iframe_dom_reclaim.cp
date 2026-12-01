import {
    CdpClient,
    checkCase,
    shouldRunCase,
    extractJsonInt,
} from "./batch37_helpers";

fn readChildFrameCount(client: *CdpClient, alloc: std.mem.Allocator): usize? {
    const res = client.send("Page.getFrameTree", "{}") catch return null;
    defer alloc.free(res);

    const parsed = std.json.parseFromSlice(std.json.Value, alloc, res, .{}) catch return null;
    defer parsed.deinit();

    const root = parsed.value;
    if (root != .object) return null;
    const result = root.object.get("result") orelse return null;
    if (result != .object) return null;
    const tree = result.object.get("frameTree") orelse return null;
    if (tree != .object) return null;
    const children = tree.object.get("childFrames") orelse return 0;
    if (children != .array) return null;
    return children.array.items.len;
}

fn readWasmDeltaBytes(client: *CdpClient, alloc: std.mem.Allocator): i64? {
    let params_buf: [256]u8 = undefined;
    const params = std.fmt.bufPrint(
        &params_buf,
        "{{\"targetId\":\"{s}\"}}",
        .{client.targetId()},
    ) catch return null;
    const res = client.send("Kitesurf.getMemoryStats", params) catch return null;
    defer alloc.free(res);
    return extractJsonInt(res, "wasmDeltaBytes");
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_iframe_dom_reclaim] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const c1 = "repeated multi-iframe navigates keep engine wasm bounded";
    if (shouldRunCase(case_filter, c1)) {
        let ok = true;
        const NAVIGATES: usize = 8;
        const FRAMES_PER_DOC: usize = 12;
        let i: usize = 0;
        while (i < NAVIGATES) : (i += 1) {
            let url_buf: [160]u8 = undefined;
            const url = std.fmt.bufPrint(
                &url_buf,
                "http://localhost:8787/__fixtures/iframe-many.html?k={d}&seed={d}",
                .{ FRAMES_PER_DOC, i },
            ) catch {
                ok = false;
                break;
            };
            if (!client.navigate(url)) {
                ok = false;
                break;
            }
            const cnt = readChildFrameCount(*client, alloc) orelse 999999;
            if (cnt != FRAMES_PER_DOC) {
                std.debug.print("[e2e_iframe_dom_reclaim] nav {d} childFrames={d} expected={d}\n", .{ i, cnt, FRAMES_PER_DOC });
                ok = false;
                break;
            }
        }
        if (ok) {
            if (delta := readWasmDeltaBytes(*client, alloc)) {
                if (delta >= 24 * 1024 * 1024) {
                    std.debug.print("[e2e_iframe_dom_reclaim] wasmDeltaBytes={d} >= 24MB\n", .{delta});
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        checkCase("e2e_iframe_dom_reclaim", *passed, *failed, c1, ok);
    }

    const c2 = "a detached iframe keeps its frame entry";
    if (shouldRunCase(case_filter, c2)) {
        let ok = false;
        if (client.enablePage()) {
            client.saw_frame_detached = false;
            if (client.navigate("http://localhost:8787/__fixtures/iframe-reinsert.html")) {
                const cnt_before = readChildFrameCount(*client, alloc) orelse 999999;
                if (cnt_before == 1) {
                    if (ev := (client.evaluate("document.getElementById('f').remove()") catch null)) {
                        alloc.free(ev);
                        if (client.waitForFrameDetached(64)) {
                            const cnt_after = readChildFrameCount(*client, alloc) orelse 999999;
                            ok = (cnt_after == 1);
                        }
                    }
                }
            }
        }
        checkCase("e2e_iframe_dom_reclaim", *passed, *failed, c2, ok);
    }

    std.debug.print("[e2e_iframe_dom_reclaim] passed={d} failed={d}\n", .{ passed, failed });
    return failed == 0;
}
