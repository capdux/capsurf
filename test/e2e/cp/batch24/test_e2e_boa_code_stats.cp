import { CdpClient, checkCase, extractJsonInt, shouldRunCase } from "./batch24_helpers";

struct BoaCodeStats {
    blocks: i64 = 0,
    source_bytes: i64 = 0,
    packed_bytes: i64 = 0,
    source_map_bytes: i64 = 0,
    other_bytes: i64 = 0,
    blocks_run: i64 = 0,
    expanded_bytes: i64 = 0,
}

fn getBoaCodeStats(client: *CdpClient): BoaCodeStats? {
    let params_buf: [256]u8 = undefined;
    const params = std.fmt.bufPrint(
        &params_buf,
        "{{\"targetId\":\"{s}\"}}",
        .{client.targetId()},
    ) catch return null;
    const res = client.send("Kitesurf.getMemoryStats", params) catch return null;
    defer client.alloc.free(res);

    if (std.mem.indexOf(u8, res, "\"boaCode\"") == null) return null;
    const blocks = extractJsonInt(res, "blocks") orelse return null;
    const source_bytes = extractJsonInt(res, "sourceBytes") orelse return null;
    const packed_bytes = extractJsonInt(res, "packedBytes") orelse return null;
    const source_map_bytes = extractJsonInt(res, "sourceMapBytes") orelse return null;
    const other_bytes = extractJsonInt(res, "otherBytes") orelse return null;
    const blocks_run = extractJsonInt(res, "blocksRun") orelse return null;
    const expanded_bytes = extractJsonInt(res, "expandedBytes") orelse return null;

    return BoaCodeStats{
        blocks: blocks,
        source_bytes: source_bytes,
        packed_bytes: packed_bytes,
        source_map_bytes: source_map_bytes,
        other_bytes: other_bytes,
        blocks_run: blocks_run,
        expanded_bytes: expanded_bytes,
    };
}

fn evalInt(client: *CdpClient, expr: []const u8): i64? {
    const res = client.evaluate(expr) catch return null;
    defer client.alloc.free(res);
    return extractJsonInt(res, "value");
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_boa_code_stats] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "new-function-shows-in-boa-code-counters-by-form")) {
        const set_ok = client.setContent(
            "<script>" ++
            "  let body = '';" ++
            "  for (let i = 0; i < 200; i++) body += 'function f' + i + '(x) { return x + ' + i + '; }\\n';" ++
            "  window.bodyLength = body.length + 'return f7;'.length;" ++
            "  window.compile = () => { window.made = new Function(body + 'return f7;'); };" ++
            "  window.runOne = () => window.made()(1);" ++
            "</script>",
        );

        let ok = set_ok;
        if (ok) {
            const body_len_opt = evalInt(*client, "Number(Reflect.get(globalThis, 'bodyLength'))");
            const before_opt = getBoaCodeStats(*client);
            if (body_len_opt == null || before_opt == null) {
                ok = false;
            } else {
                const body_len = body_len_opt.?;
                const before = before_opt.?;

                const compile_ok = client.evalTrue(
                    "(() => { const c = Reflect.get(globalThis, 'compile'); if (typeof c !== 'function') return false; c(); return true; })()",
                );
                const compiled_opt = getBoaCodeStats(*client);
                if (!compile_ok || compiled_opt == null) {
                    ok = false;
                } else {
                    const compiled = compiled_opt.?;
                    const blocks_diff = compiled.blocks - before.blocks;
                    const src_diff = compiled.source_bytes - before.source_bytes;
                    const packed_diff = compiled.packed_bytes - before.packed_bytes;
                    const map_diff = compiled.source_map_bytes - before.source_map_bytes;
                    const other_diff = compiled.other_bytes - before.other_bytes;

                    const compile_stats_ok = (blocks_diff >= 201) && (blocks_diff < 250) &&
                        (src_diff >= body_len) &&
                        (packed_diff > 0) &&
                        (map_diff > 0) &&
                        (other_diff > 0);

                    const run_val = evalInt(
                        *client,
                        "(() => { const r = Reflect.get(globalThis, 'runOne'); if (typeof r !== 'function') return -1; return r(); })()",
                    );
                    const ran_opt = getBoaCodeStats(*client);
                    if (!compile_stats_ok || run_val == null || run_val.? != 8 || ran_opt == null) {
                        ok = false;
                    } else {
                        const ran = ran_opt.?;
                        const run_blocks_diff = ran.blocks_run - compiled.blocks_run;
                        const expanded_diff = ran.expanded_bytes - compiled.expanded_bytes;
                        ok = (run_blocks_diff >= 2) && (run_blocks_diff < 50) && (expanded_diff > 0);
                    }
                }
            }
        }

        checkCase(
            "e2e_boa_code_stats",
            *passed,
            *failed,
            "new-function-shows-in-boa-code-counters-by-form",
            ok,
        );
    }

    std.debug.print("[e2e_boa_code_stats] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
