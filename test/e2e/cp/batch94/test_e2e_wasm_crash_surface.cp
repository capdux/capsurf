import { CdpClient, checkCase, shouldRunCase, nowMs } from "./batch94_helpers";

fn buildOverflowingChain(alloc: std.mem.Allocator, depth: usize): ([]u8)! {
    let cur = std.ArrayList(u8).empty;
    defer cur.deinit(alloc);
    cur.appendSlice(alloc, "1")?;

    let i: usize = 0;
    while (i < depth) : (i += 1) {
        let next = std.ArrayList(u8).empty;
        errdefer next.deinit(alloc);
        let p_buf: [64]u8 = undefined;
        const prefix = std.fmt.bufPrint(&p_buf, "o.p{d}=(", .{i})?;
        next.appendSlice(alloc, prefix)?;
        next.appendSlice(alloc, cur.items)?;
        next.appendSlice(alloc, ")")?;
        cur.deinit(alloc);
        cur = next;
    }

    let out = std.ArrayList(u8).empty;
    errdefer out.deinit(alloc);
    out.appendSlice(alloc, "var o = {}; ")?;
    out.appendSlice(alloc, cur.items)?;
    out.appendSlice(alloc, ";")?;
    return out.toOwnedSlice(alloc);
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_wasm_crash_surface] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const chain_expr = buildOverflowingChain(alloc, 3000) catch |e| {
        std.debug.print("[e2e_wasm_crash_surface] build chain error: {any}\n", .{e});
        return false;
    };
    defer alloc.free(chain_expr);

    if (shouldRunCase(case_filter, "a-trap-inside-runtime-evaluate-settles-it-and-crashes-the-target")) {
        let ok = client.setContent("<!doctype html><title>t</title>");
        if (ok) {
            const re = client.send("Runtime.enable", "{}") catch null;
            if (r := re) alloc.free(r);
            client.clearEvents();

            let trap_matched = false;
            if (eval_res := client.evaluate(chain_expr) catch null) {
                defer alloc.free(eval_res);
                trap_matched = std.mem.indexOf(u8, eval_res, "page engine crashed (memory access out of bounds)") != null;
            }

            const t0 = nowMs();
            while (!client.saw_target_crashed && (nowMs() - t0) < 3000) {
                client.pumpEvents(25);
            }

            let dead_matched = false;
            if (dead_res := client.evaluate("1 + [1].length") catch null) {
                defer alloc.free(dead_res);
                dead_matched = std.mem.indexOf(u8, dead_res, "session is dead (page engine crashed") != null;
            }

            const rec_set = client.setContent("<!doctype html><title>again</title>");
            const rec_eval = client.evalContains(
                "document.title + [1, 2].map((n) => n * 2)",
                "\"value\":\"again2,4\"",
            );

            ok = trap_matched &&
                client.saw_target_crashed &&
                client.saw_engine_crashed_console &&
                dead_matched &&
                rec_set &&
                rec_eval;
        }
        checkCase(
            "e2e_wasm_crash_surface",
            *passed,
            *failed,
            "a-trap-inside-runtime-evaluate-settles-it-and-crashes-the-target",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a-trap-in-page-script-during-load-crashes-the-target")) {
        client.newPage() catch {
            checkCase("e2e_wasm_crash_surface", *passed, *failed, "a-trap-in-page-script-during-load-crashes-the-target", false);
            std.debug.print("[e2e_wasm_crash_surface] Summary: passed={d}, failed={d}\n", .{ passed, failed });
            return failed == 0;
        };
        const re = client.send("Runtime.enable", "{}") catch null;
        if (r := re) alloc.free(r);
        client.clearEvents();

        let html = std.ArrayList(u8).empty;
        defer html.deinit(alloc);
        html.appendSlice(alloc, "<title>t</title><script>try { eval(\"") catch return false;
        html.appendSlice(alloc, chain_expr) catch return false;
        html.appendSlice(alloc, "\"); } catch {}</script>") catch return false;

        * = client.setContent(html.items);

        const t0 = nowMs();
        while (!client.saw_target_crashed && (nowMs() - t0) < 3000) {
            client.pumpEvents(25);
        }

        let dead_matched = false;
        if (dead_res := client.evaluate("1 + [1].length") catch null) {
            defer alloc.free(dead_res);
            dead_matched = std.mem.indexOf(u8, dead_res, "session is dead (page engine crashed") != null;
        }

        const ok = client.saw_target_crashed && dead_matched;
        checkCase(
            "e2e_wasm_crash_surface",
            *passed,
            *failed,
            "a-trap-in-page-script-during-load-crashes-the-target",
            ok,
        );
    }

    std.debug.print("[e2e_wasm_crash_surface] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
