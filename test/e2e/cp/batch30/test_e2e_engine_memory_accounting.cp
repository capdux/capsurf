import {
    CdpClient,
    checkCase,
    shouldRunCase,
    sleepMs,
    extractJsonInt,
} from "./batch30_helpers";

const MAX_RETAINED_BODY_BYTES: i64 = 12 * 1024 * 1024;

struct EngineMemoryStats {
    retained_body_bytes: i64,
    retained_body_bytes_isolate: i64,
    retained_request_count: i64,
    wasm_bytes: i64,
    font_asset_cache_bytes: i64,
    accounted_bytes: i64,
}

fn readEngineMemory(client: *CdpClient): (EngineMemoryStats)? {
    let params_buf: [256]u8 = undefined;
    const params = std.fmt.bufPrint(
        &params_buf,
        "{{\"targetId\":\"{s}\"}}",
        .{client.targetId()},
    ) catch return null;
    const res = client.send("Kitesurf.getMemoryStats", params) catch return null;
    defer client.alloc.free(res);

    const rb = extractJsonInt(res, "retainedBodyBytes") orelse return null;
    const rbi = extractJsonInt(res, "retainedBodyBytesIsolate") orelse return null;
    const rrc = extractJsonInt(res, "retainedRequestCount") orelse return null;
    const wb = extractJsonInt(res, "wasmBytes") orelse return null;
    const fac = extractJsonInt(res, "fontAssetCacheBytes") orelse return null;
    const ab = extractJsonInt(res, "accountedBytes") orelse return null;

    return EngineMemoryStats{
        retained_body_bytes: rb,
        retained_body_bytes_isolate: rbi,
        retained_request_count: rrc,
        wasm_bytes: wb,
        font_asset_cache_bytes: fac,
        accounted_bytes: ab,
    };
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_engine_memory_accounting] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "engine memory accounting is exposed and the body cache stays bounded")) {
        let ok = false;
        if (before := readEngineMemory(*client)) {
            if (before.retained_body_bytes == 0) {
                const nav_ok = client.navigate(
                    "http://localhost:8787/__fixtures/chatty-xhr.html?n=400&bytes=200000&conc=8",
                );
                if (nav_ok) {
                    let done = false;
                    let tries: usize = 0;
                    while (tries < 600) : (tries += 1) {
                        if (client.evalTrue("!!window.__done")) {
                            done = true;
                            break;
                        }
                        sleepMs(25);
                    }
                    const fetched = client.evalInt("Number(window.__fetched || 0)") orelse 0;
                    if (done && fetched > 100) {
                        if (after := readEngineMemory(*client)) {
                            const expected_accounted =
                                after.wasm_bytes + after.retained_body_bytes_isolate + after.font_asset_cache_bytes;
                            ok = after.retained_body_bytes_isolate <= MAX_RETAINED_BODY_BYTES &&
                                after.retained_body_bytes > 0 &&
                                after.retained_request_count * 400000 > after.retained_body_bytes &&
                                after.wasm_bytes > 0 &&
                                after.retained_body_bytes_isolate >= after.retained_body_bytes &&
                                after.accounted_bytes == expected_accounted &&
                                after.font_asset_cache_bytes > 0 &&
                                after.font_asset_cache_bytes <= 4 * 1024 * 1024;
                        }
                    }
                }
            }
        }

        checkCase(
            "e2e_engine_memory_accounting",
            *passed,
            *failed,
            "engine memory accounting is exposed and the body cache stays bounded",
            ok,
        );
    }

    std.debug.print("[e2e_engine_memory_accounting] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
