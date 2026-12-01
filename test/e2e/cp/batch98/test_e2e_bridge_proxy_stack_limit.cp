import { CdpClient, checkCase, shouldRunCase, containsIgnoreCase } from "./batch98_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_bridge_proxy_stack_limit] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "deep-boa-recursion-that-mints-v8-proxies-hits-the-stack-limit-never-a-panic")) {
        const set_ok = client.setContent("<script>window.mkObj = (i) => ({ i });</script>");
        let stack_limit_count: u32 = 0;
        let panic_count: u32 = 0;
        let other_count: u32 = 0;

        if (set_ok) {
            let pad: u32 = 0;
            while (pad < 64) : (pad += 1) {
                let expr_buf: [1024]u8 = undefined;
                const expr = std.fmt.bufPrint(
                    &expr_buf,
                    "((pad) => {{" ++
                    "  const mkObj = Reflect.get(globalThis, \"mkObj\");" ++
                    "  if (typeof mkObj !== \"function\") throw new Error(\"missing mkObj\");" ++
                    "  const names = Array.from({{ length: 60 }}, (_, k) => \"a\" + k);" ++
                    "  const body = \"var \" + names.map((n, k) => n + \"=n+\" + k).join(\",\") + \";\" +" ++
                    "    \"var o = mkObj(n); return rec(n + 1) + \" + names.join(\"+\") + \";\";" ++
                    "  const make = new Function(\"mkObj\", \"return function rec(n){{\" + body + \"}}\");" ++
                    "  if (typeof make !== \"function\") throw new Error(\"no recursion factory\");" ++
                    "  const rec = Reflect.apply(make, undefined, [mkObj]);" ++
                    "  if (typeof rec !== \"function\") throw new Error(\"no recursion\");" ++
                    "  Reflect.apply(() => Reflect.apply(rec, undefined, [0]), undefined, new Array(pad).fill(0));" ++
                    "  return \"returned\";" ++
                    "}})({d})",
                    .{pad},
                ) catch {
                    other_count += 1;
                    continue;
                };

                const res = client.evaluate(expr) catch {
                    other_count += 1;
                    continue;
                };
                defer alloc.free(res);

                const is_panic = std.mem.indexOf(u8, res, "PanicError") != null ||
                    std.mem.indexOf(u8, res, "cannot throw") != null;
                const is_stack_limit = std.mem.indexOf(u8, res, "\"exceptionDetails\"") != null &&
                    (std.mem.indexOf(u8, res, "RuntimeLimit") != null ||
                    containsIgnoreCase(res, "stack size") ||
                    containsIgnoreCase(res, "call stack"));

                if (is_panic) {
                    panic_count += 1;
                } else if (is_stack_limit) {
                    stack_limit_count += 1;
                } else {
                    if (other_count == 0) {
                        std.debug.print("[e2e_bridge_proxy_stack_limit] pad={d} unexpected res: {s}\n", .{ pad, res });
                    }
                    other_count += 1;
                }
            }
        }

        const after_ok = set_ok && client.evalContains(
            "(() => {" ++
            "  const mkObj = Reflect.get(globalThis, \"mkObj\");" ++
            "  if (typeof mkObj !== \"function\") throw new Error(\"missing mkObj\");" ++
            "  return Reflect.apply(mkObj, undefined, [7]);" ++
            "})()",
            "\"i\":7",
        );

        const ok = set_ok && stack_limit_count == 64 && panic_count == 0 && other_count == 0 && after_ok;
        if (!ok) {
            std.debug.print(
                "[e2e_bridge_proxy_stack_limit] stack_limit={d}, panic={d}, other={d}, after_ok={any}\n",
                .{ stack_limit_count, panic_count, other_count, after_ok },
            );
        }
        checkCase(
            "e2e_bridge_proxy_stack_limit",
            *passed,
            *failed,
            "deep-boa-recursion-that-mints-v8-proxies-hits-the-stack-limit-never-a-panic",
            ok,
        );
    }

    std.debug.print("[e2e_bridge_proxy_stack_limit] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
