import { CdpClient, checkCase, shouldRunCase } from "./batch98_helpers";

fn buildNestedAssignments(alloc: std.mem.Allocator, depth: usize): ([]u8)! {
    let cur: std.ArrayList(u8) = .empty;
    errdefer cur.deinit(alloc);
    cur.appendSlice(alloc, "7")?;

    let i: usize = 0;
    while (i < depth) : (i += 1) {
        let next: std.ArrayList(u8) = .empty;
        errdefer next.deinit(alloc);
        let num_buf: [32]u8 = undefined;
        const num_str = std.fmt.bufPrint(&num_buf, "{d}", .{i})?;
        next.appendSlice(alloc, "o.p")?;
        next.appendSlice(alloc, num_str)?;
        next.appendSlice(alloc, "=(")?;
        next.appendSlice(alloc, cur.items)?;
        next.appendSlice(alloc, ")")?;
        cur.deinit(alloc);
        cur = next;
    }
    return cur.toOwnedSlice(alloc);
}

fn buildNestedOperators(alloc: std.mem.Allocator, depth: usize): ([]u8)! {
    let cur: std.ArrayList(u8) = .empty;
    errdefer cur.deinit(alloc);
    cur.appendSlice(alloc, "0")?;

    let i: usize = 0;
    while (i < depth) : (i += 1) {
        let next: std.ArrayList(u8) = .empty;
        errdefer next.deinit(alloc);
        next.appendSlice(alloc, "(")?;
        next.appendSlice(alloc, cur.items)?;
        next.appendSlice(alloc, " * 1 + 1)")?;
        cur.deinit(alloc);
        cur = next;
    }
    return cur.toOwnedSlice(alloc);
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_boa_deep_nesting] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "deeply-nested-assignments-and-operators-parse-on-boa")) {
        const depth: usize = 150;
        const set_ok = client.setContent("<!doctype html><title>t</title>");

        let chain_ok = false;
        let ops_ok = false;
        let map_ok = false;

        if (set_ok) {
            const assignments = buildNestedAssignments(alloc, depth) catch "";
            defer if (assignments.len > 0) alloc.free(assignments);

            if (assignments.len > 0) {
                let expr: std.ArrayList(u8) = .empty;
                defer expr.deinit(alloc);
                * = expr.appendSlice(alloc, "(function () { var o = {}; ") catch {};
                * = expr.appendSlice(alloc, assignments) catch {};
                * = expr.appendSlice(alloc, "; return JSON.stringify([o.p0, o.p149, Object.keys(o).length]); })()") catch {};
                chain_ok = client.evalContains(expr.items, "[7,7,150]");
            }

            const operators = buildNestedOperators(alloc, depth) catch "";
            defer if (operators.len > 0) alloc.free(operators);
            if (operators.len > 0) {
                ops_ok = client.evalContains(operators, "\"value\":150");
            }

            map_ok = client.evalContains("[1, 2, 3].map((n) => n * 2).join()", "\"value\":\"2,4,6\"");
        }

        const ok = set_ok && chain_ok && ops_ok && map_ok;
        if (!ok) {
            std.debug.print(
                "[e2e_boa_deep_nesting] set_ok={any} chain_ok={any} ops_ok={any} map_ok={any}\n",
                .{ set_ok, chain_ok, ops_ok, map_ok },
            );
        }
        checkCase(
            "e2e_boa_deep_nesting",
            *passed,
            *failed,
            "deeply-nested-assignments-and-operators-parse-on-boa",
            ok,
        );
    }

    std.debug.print("[e2e_boa_deep_nesting] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
