import { CdpClient, checkCase, shouldRunCase, extractJsonU64 } from "./batch88_helpers";

fn extractU64After(json: []const u8, section: []const u8, key: []const u8): u64? {
    const pos = std.mem.indexOf(u8, json, section) orelse return null;
    return extractJsonU64(json[pos..], key);
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_runtime_get_heap_usage] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "Runtime.getHeapUsage returns wasm bytes after a navigate")) {
        let ok = false;
        if (client.gotoDomContentLoaded("https://ks.invalid/__fixtures/lifecycle.html", 30_000)) {
            if (usage_res := client.send("Runtime.getHeapUsage", "{}") catch null) {
                defer alloc.free(usage_res);
                const used = extractJsonU64(usage_res, "usedSize") ?? 0;
                const total = extractJsonU64(usage_res, "totalSize") ?? 0;
                let main_ok = used > 1_000_000 && total >= used;
                if (main_ok && client.captureScreenshot()) {
                    if (rsid := client.attachTarget("kitesurf-page-renderer") catch null) {
                        defer alloc.free(rsid);
                        if (r_res := client.sendWithSession(rsid, "Runtime.getHeapUsage", "{}") catch null) {
                            defer alloc.free(r_res);
                            const r_used = extractJsonU64(r_res, "usedSize") ?? 0;
                            const r_total = extractJsonU64(r_res, "totalSize") ?? 0;
                            ok = r_used > 1_000_000 && r_total >= r_used;
                        }
                    }
                }
            } else {
            }
        }
        checkCase(
            "e2e_runtime_get_heap_usage",
            *passed,
            *failed,
            "Runtime.getHeapUsage returns wasm bytes after a navigate",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "getMemoryStats.total covers engine + pageScripts + renderer")) {
        let ok = false;
        // Bind to the primary target ("capsurf-target-001") so Kitesurf.getMemoryStats and
        // Runtime.getHeapUsage on "kitesurf-engine" inspect the same root session.
        if (primary_sid := client.attachTarget("capsurf-target-001") catch null) {
            defer alloc.free(primary_sid);
            const n = @min(primary_sid.len, client.session_id_buf.len);
            @memcpy(client.session_id_buf[0..n], primary_sid[0..n]);
            client.session_id_len = n;
            client.lifecycle_enabled = false;

            if (client.gotoDomContentLoaded("https://ks.invalid/__fixtures/lifecycle.html", 30_000)) {
                if (client.captureScreenshot()) {
                    if (stats := client.send("Kitesurf.getMemoryStats", "{}") catch null) {
                        defer alloc.free(stats);
                        const t_bytes = extractU64After(stats, "\"total\":", "bytes") ?? 0;
                        const t_eng = extractU64After(stats, "\"total\":", "engineBytes") ?? 0;
                        const t_ps = extractU64After(stats, "\"total\":", "pageScriptBytes") ?? 0;
                        const t_ren = extractU64After(stats, "\"total\":", "rendererBytes") ?? 0;
                        const eng_acc = extractU64After(stats, "\"engine\":", "accountedBytes") ?? 0;
                        const ren_wasm = extractU64After(stats, "\"renderer\":", "wasmBytes") ?? 0;

                        const agg_ok = t_eng > 0 && t_ps > 0 && t_ren > 0 &&
                            t_bytes == (t_eng + t_ps + t_ren) &&
                            t_eng == eng_acc &&
                            t_ren == ren_wasm;

                        if (agg_ok) {
                            let main_row: u64 = 0;
                            let eng_row: u64 = 0;
                            let ren_row: u64 = 0;
                            let rows_ok = true;

                            if (m_res := client.send("Runtime.getHeapUsage", "{}") catch null) {
                                defer alloc.free(m_res);
                                main_row = extractJsonU64(m_res, "usedSize") ?? 0;
                            } else {
                                rows_ok = false;
                            }

                            if (esid := client.attachTarget("kitesurf-engine") catch null) {
                                defer alloc.free(esid);
                                if (e_res := client.sendWithSession(esid, "Runtime.getHeapUsage", "{}") catch null) {
                                    defer alloc.free(e_res);
                                    eng_row = extractJsonU64(e_res, "usedSize") ?? 0;
                                } else {
                                    rows_ok = false;
                                }
                            } else {
                                rows_ok = false;
                            }

                            if (rsid := client.attachTarget("kitesurf-page-renderer") catch null) {
                                defer alloc.free(rsid);
                                if (r_res := client.sendWithSession(rsid, "Runtime.getHeapUsage", "{}") catch null) {
                                    defer alloc.free(r_res);
                                    ren_row = extractJsonU64(r_res, "usedSize") ?? 0;
                                } else {
                                    rows_ok = false;
                                }
                            } else {
                                rows_ok = false;
                            }

                            if (rows_ok) {
                                const slack: u64 = 16 * 1024 * 1024;
                                ok = main_row >= t_ps && main_row <= (t_ps + slack) &&
                                    eng_row >= t_eng && eng_row <= (t_eng + slack) &&
                                    ren_row >= t_ren && ren_row <= (t_ren + slack);
                            }
                        }
                    }
                }
            }
        }
        checkCase(
            "e2e_runtime_get_heap_usage",
            *passed,
            *failed,
            "getMemoryStats.total covers engine + pageScripts + renderer",
            ok,
        );
    }

    std.debug.print("[e2e_runtime_get_heap_usage] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
