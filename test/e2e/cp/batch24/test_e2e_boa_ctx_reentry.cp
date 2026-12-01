import { CdpClient, checkCase, extractJsonInt, shouldRunCase } from "./batch24_helpers";

struct ReentryStats {
    depth: i64 = 0,
    max: i64 = 0,
    unchaperoned: i64 = 0,
}

fn getReentryStats(client: *CdpClient): ReentryStats? {
    let params_buf: [256]u8 = undefined;
    const params = std.fmt.bufPrint(
        &params_buf,
        "{{\"targetId\":\"{s}\"}}",
        .{client.targetId()},
    ) catch return null;
    const res = client.send("Kitesurf.getMemoryStats", params) catch return null;
    defer client.alloc.free(res);

    const depth = extractJsonInt(res, "ctxReentryDepth") orelse return null;
    const max = extractJsonInt(res, "ctxReentryMax") orelse return null;
    const unchaperoned = extractJsonInt(res, "ctxUnchaperoned") orelse return null;
    return ReentryStats{
        depth: depth,
        max: max,
        unchaperoned: unchaperoned,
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
        std.debug.print("[e2e_boa_ctx_reentry] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "v8-callback-invoked-from-boa-nests-context-borrow")) {
        const set_ok = client.setContent(
            "<p>nest</p><script>globalThis.__apply = (fn, arg) => fn(arg);</script>",
        );
        let ok = false;
        if (set_ok) {
            const out = evalInt(*client, "globalThis.__apply((o) => o.n * 6, { n: 7 })");
            if (out != null && out.? == 42) {
                if (stats := getReentryStats(*client)) {
                    ok = (stats.max > 1) && (stats.unchaperoned == 0);
                }
            }
        }
        checkCase(
            "e2e_boa_ctx_reentry",
            *passed,
            *failed,
            "v8-callback-invoked-from-boa-nests-context-borrow",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "v8-native-reading-boa-object-properties-nests")) {
        const set_ok = client.setContent("<p>walk</p>");
        let ok = false;
        if (set_ok && client.evalStr("new globalThis.URLSearchParams({ a: '1', b: '2' }).toString()", "a=1&b=2")) {
            if (stats := getReentryStats(*client)) {
                ok = (stats.max > 1) && (stats.unchaperoned == 0);
            }
        }
        checkCase(
            "e2e_boa_ctx_reentry",
            *passed,
            *failed,
            "v8-native-reading-boa-object-properties-nests",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "depth-counter-unwinds-depth-not-total")) {
        const set_ok = client.setContent(
            "<p>unwind</p><script>globalThis.__apply = (fn, arg) => fn(arg);</script>",
        );
        let ok = false;
        if (set_ok) {
            const total = evalInt(
                *client,
                "(() => { let n = 0; for (let i = 0; i < 50; i++) n += globalThis.__apply((o) => o.i, { i }); return n; })()",
            );
            if (total != null && total.? == 1225) {
                if (stats := getReentryStats(*client)) {
                    ok = (stats.depth == 0) && (stats.max > 1);
                }
            }
        }
        checkCase(
            "e2e_boa_ctx_reentry",
            *passed,
            *failed,
            "depth-counter-unwinds-depth-not-total",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "chaperone-counter-names-unwrapped-boa-v8-call-site")) {
        const set_ok = client.setContent("<p>chaperone</p>");
        let ok = false;
        if (set_ok) {
            if (clean := getReentryStats(*client)) {
                if (clean.unchaperoned == 0) {
                    const eval_ok = client.evalTrue(
                        "(() => {" ++
                        "  globalThis.__probe = { marker: 7 };" ++
                        "  const internals = Reflect.get(globalThis, Symbol.for('kitesurf.internals'));" ++
                        "  if (typeof internals !== 'object' || internals === null) return false;" ++
                        "  const original = Reflect.get(internals, 'wrapBoaFunction');" ++
                        "  if (typeof original !== 'function') return false;" ++
                        "  Reflect.set(internals, 'wrapBoaFunction', function (...args) {" ++
                        "    void globalThis.__probe.marker;" ++
                        "    return original(...args);" ++
                        "  });" ++
                        "  globalThis.__cb = () => 1;" ++
                        "  return true;" ++
                        "})()",
                    );
                    if (eval_ok) {
                        if (after := getReentryStats(*client)) {
                            ok = (after.unchaperoned > 0) && (after.depth == 0);
                        }
                    }
                }
            }
        }
        checkCase(
            "e2e_boa_ctx_reentry",
            *passed,
            *failed,
            "chaperone-counter-names-unwrapped-boa-v8-call-site",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "broad-sweep-of-traps-leaves-chaperone-counter-clean")) {
        const set_ok = client.setContent("<div id=t data-x=1>sweep</div>");
        let ok = false;
        if (set_ok) {
            const sweep_ok = client.evalStr(
                "(async () => {" ++
                "  const el = document.getElementById('t');" ++
                "  if (!el) return 'missing';" ++
                "  const seen = [];" ++
                "  el.__mine = { deep: { n: 3 } };" ++
                "  seen.push(String('__mine' in el));" ++
                "  seen.push(String(el.__mine.deep.n));" ++
                "  delete el.__mine;" ++
                "  seen.push(String('__mine' in el));" ++
                "  const rect = el.getBoundingClientRect().toJSON();" ++
                "  seen.push(String(Object.keys(rect).length > 0));" ++
                "  seen.push(String(Object.getOwnPropertyDescriptor(rect, 'width') !== undefined));" ++
                "  Object.defineProperty(el, '__def', { value: 9, enumerable: true, configurable: true });" ++
                "  seen.push(String(el.__def));" ++
                "  seen.push(el.getAttribute('data-x') ?? 'null');" ++
                "  seen.push(String(new globalThis.URL('https://x.test/a').protocol));" ++
                "  const settled = await Promise.resolve(41).then((n) => n + 1);" ++
                "  seen.push(String(settled));" ++
                "  return seen.join('|');" ++
                "})()",
                "true|3|false|true|true|9|1|https:|42",
            );
            if (sweep_ok) {
                if (stats := getReentryStats(*client)) {
                    ok = (stats.unchaperoned == 0);
                }
            }
        }
        checkCase(
            "e2e_boa_ctx_reentry",
            *passed,
            *failed,
            "broad-sweep-of-traps-leaves-chaperone-counter-clean",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "set-through-boa-v8-boa-prototype-chain-stays-chaperoned")) {
        const set_ok = client.setContent(
            "<p>chain</p><script>globalThis.__v8CreateFrom = (proto) => Object.create(proto);</script>",
        );
        let ok = false;
        if (set_ok) {
            if (clean := getReentryStats(*client)) {
                if (clean.unchaperoned == 0) {
                    const out = evalInt(
                        *client,
                        "(() => { const crossed = globalThis.__v8CreateFrom({ a: 1 }); const receiver = Object.create(crossed); receiver.k = 1; receiver.k = 2; return receiver.k; })()",
                    );
                    if (out != null && out.? == 2) {
                        if (after := getReentryStats(*client)) {
                            ok = (after.unchaperoned == 0);
                        }
                    }
                }
            }
        }
        checkCase(
            "e2e_boa_ctx_reentry",
            *passed,
            *failed,
            "set-through-boa-v8-boa-prototype-chain-stays-chaperoned",
            ok,
        );
    }

    std.debug.print("[e2e_boa_ctx_reentry] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
