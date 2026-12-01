import { CdpClient, checkCase, shouldRunCase, extractJsonI64, sleepMs, nowMs } from "./batch96_helpers";

struct BridgeStats {
    cc_runs: i64,
    cc_skipped: i64,
    cc_carried: i64,
    cc_weakened: i64,
    cc_dead_reads: i64,
}

fn forceCollect(client: *CdpClient): bool {
    const res = client.sendWithTarget("Kitesurf.boaForceCollect") catch return false;
    defer client.alloc.free(res);
    return std.mem.indexOf(u8, res, "\"error\"") == null;
}

fn collectBoa(client: *CdpClient): bool {
    if (!forceCollect(client)) return false;
    return forceCollect(client);
}

fn getBridgeStats(client: *CdpClient): BridgeStats? {
    const res = client.sendWithTarget("Kitesurf.getMemoryStats") catch return null;
    defer client.alloc.free(res);
    if (std.mem.indexOf(u8, res, "\"error\"") != null) return null;
    if (std.mem.indexOf(u8, res, "\"bridge\"") == null) return null;
    const cc_runs = extractJsonI64(res, "ccRuns") orelse return null;
    const cc_skipped = extractJsonI64(res, "ccSkipped") orelse return null;
    const cc_carried = extractJsonI64(res, "ccCarried") orelse return null;
    const cc_weakened = extractJsonI64(res, "ccWeakened") orelse return null;
    const cc_dead_reads = extractJsonI64(res, "ccDeadReads") orelse return null;
    return BridgeStats{
        cc_runs: cc_runs,
        cc_skipped: cc_skipped,
        cc_carried: cc_carried,
        cc_weakened: cc_weakened,
        cc_dead_reads: cc_dead_reads,
    };
}

const CYCLE_PAGE: []const u8 = "<div id=host></div><script>\nwindow.v8kept = [];\n</script>";

fn makeCycles(client: *CdpClient, n: i64): bool {
    let expr_buf: [512]u8 = undefined;
    const expr = std.fmt.bufPrint(
        &expr_buf,
        "(() => {{ const host = document.getElementById('host'); if (!host) return false; for (let i = 0; i < {d}; i++) {{ const el = document.createElement('div'); Object.assign(el, {{ __fiber: {{ stateNode: el, i }} }}); host.appendChild(el); host.removeChild(el); }} return true; }})()",
        .{n},
    ) catch return false;
    return client.evalTrue(expr);
}

fn runBoundMethodTest(client: *CdpClient, method: []const u8, ns: bool): bool {
    let ok = client.setContent(CYCLE_PAGE);
    const before_opt = if (ok) getBridgeStats(client) else null;
    if (before_opt == null) ok = false;

    if (ok) {
        let expr_buf: [768]u8 = undefined;
        const expr = std.fmt.bufPrint(
            &expr_buf,
            "(() => {{ const getters = []; const host = document.getElementById('host'); if (!host) return false; const m = '{s}'; for (let i = 0; i < 50; i++) {{ const el = document.createElement('i'); el.id = 'g' + i; Object.assign(el, {{ __fiber: {{ stateNode: el, i }} }}); host.appendChild(el); host.removeChild(el); const get = Reflect.get(el, m); if (typeof get !== 'function') return false; getters.push(m === 'getAttribute' ? get.bind(el) : get); }} Reflect.set(globalThis, 'getters', getters); return true; }})()",
            .{method},
        ) catch return false;
        ok = client.evalTrue(expr);
    }
    if (ok) ok = collectBoa(client);
    const after_opt = if (ok) getBridgeStats(client) else null;
    if (b := before_opt) {
        if (a := after_opt) {
            ok = ok && ((a.cc_weakened - b.cc_weakened) >= 50);
        } else {
            ok = false;
        }
    }
    if (ok) {
        let probe_buf: [512]u8 = undefined;
        const ns_str = if (ns) "true" else "false";
        const probe = std.fmt.bufPrint(
            &probe_buf,
            "(() => {{ const raw = Reflect.get(globalThis, 'getters'); if (!Array.isArray(raw)) return false; let n = 0; for (const [i, get] of raw.entries()) {{ if (typeof get !== 'function') continue; try {{ const id = {s} ? get(null, 'id') : get('id'); if (id === 'g' + i) n++; }} catch {{}} }} return n === 50; }})()",
            .{ns_str},
        ) catch return false;
        ok = client.evalTrue(probe);
    }
    if (ok) {
        if (final_s := getBridgeStats(client)) {
            ok = final_s.cc_dead_reads == 0;
        } else {
            ok = false;
        }
    }
    return ok;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_bridge_cycle_collect] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "the collector weakens an unheld boa<->V8 cycle")) {
        let ok = client.setContent(CYCLE_PAGE);
        if (ok) ok = collectBoa(*client);
        const before_opt = if (ok) getBridgeStats(*client) else null;
        if (before_opt == null) ok = false;
        if (ok) ok = makeCycles(*client, 2000);
        if (ok) ok = forceCollect(*client);
        const after_opt = if (ok) getBridgeStats(*client) else null;
        if (b := before_opt) {
            if (a := after_opt) {
                ok = ok && ((a.cc_weakened - b.cc_weakened) >= 2000);
            } else {
                ok = false;
            }
        }
        checkCase("e2e_bridge_cycle_collect", *passed, *failed, "the collector weakens an unheld boa<->V8 cycle", ok);
    }

    if (shouldRunCase(case_filter, "a cycle V8 still holds by its node survives collection")) {
        let ok = client.setContent(CYCLE_PAGE);
        const before_opt = if (ok) getBridgeStats(*client) else null;
        if (before_opt == null) ok = false;
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const kept = Reflect.get(window, 'v8kept');" ++
                "  const host = document.getElementById('host');" ++
                "  if (!Array.isArray(kept) || !host) return false;" ++
                "  for (let i = 0; i < 200; i++) {" ++
                "    const el = document.createElement('div');" ++
                "    Object.assign(el, { __fiber: { stateNode: el, i } });" ++
                "    host.appendChild(el);" ++
                "    host.removeChild(el);" ++
                "    kept.push(el);" ++
                "  }" ++
                "  return true;" ++
                "})()",
            );
        }
        if (ok) ok = collectBoa(*client);
        const after_opt = if (ok) getBridgeStats(*client) else null;
        if (b := before_opt) {
            if (a := after_opt) {
                ok = ok && ((a.cc_weakened - b.cc_weakened) >= 200);
            } else {
                ok = false;
            }
        }
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const intact = (el, i) => {" ++
                "    if (!(el instanceof HTMLDivElement)) return false;" ++
                "    const fiber = Reflect.get(el, '__fiber');" ++
                "    return typeof fiber === 'object' && fiber !== null && Reflect.get(fiber, 'stateNode') === el && Reflect.get(fiber, 'i') === i;" ++
                "  };" ++
                "  const kept = Reflect.get(window, 'v8kept');" ++
                "  return Array.isArray(kept) && kept.every(intact);" ++
                "})()",
            );
        }
        if (ok) {
            if (s := getBridgeStats(*client)) {
                ok = s.cc_dead_reads == 0;
            } else {
                ok = false;
            }
        }
        checkCase("e2e_bridge_cycle_collect", *passed, *failed, "a cycle V8 still holds by its node survives collection", ok);
    }

    if (shouldRunCase(case_filter, "a cycle V8 reaches only through the boa side survives collection")) {
        let ok = client.setContent(CYCLE_PAGE);
        const before_opt = if (ok) getBridgeStats(*client) else null;
        if (before_opt == null) ok = false;
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const fibers = [];" ++
                "  Reflect.set(window, 'fibers', fibers);" ++
                "  const host = document.getElementById('host');" ++
                "  if (!host) return false;" ++
                "  for (let i = 0; i < 200; i++) {" ++
                "    const el = document.createElement('span');" ++
                "    el.id = 'n' + i;" ++
                "    const fiber = { stateNode: el, i };" ++
                "    Object.assign(el, { __fiber: fiber });" ++
                "    host.appendChild(el);" ++
                "    host.removeChild(el);" ++
                "    fibers.push(fiber);" ++
                "  }" ++
                "  return true;" ++
                "})()",
            );
        }
        if (ok) ok = collectBoa(*client);
        const after_opt = if (ok) getBridgeStats(*client) else null;
        if (b := before_opt) {
            if (a := after_opt) {
                ok = ok && ((a.cc_weakened - b.cc_weakened) >= 200);
            } else {
                ok = false;
            }
        }
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const fibers = Reflect.get(window, 'fibers');" ++
                "  if (!Array.isArray(fibers)) return false;" ++
                "  return fibers.every((fiber, i) => {" ++
                "    if (typeof fiber !== 'object' || fiber === null) return false;" ++
                "    const el = Reflect.get(fiber, 'stateNode');" ++
                "    return el instanceof HTMLSpanElement && el.id === 'n' + i;" ++
                "  });" ++
                "})()",
            );
        }
        if (ok) {
            if (s := getBridgeStats(*client)) {
                ok = s.cc_dead_reads == 0;
            } else {
                ok = false;
            }
        }
        checkCase("e2e_bridge_cycle_collect", *passed, *failed, "a cycle V8 reaches only through the boa side survives collection", ok);
    }

    if (shouldRunCase(case_filter, "a bound getAttribute kept by V8 holds its receiver")) {
        const ok = runBoundMethodTest(*client, "getAttribute", false);
        checkCase("e2e_bridge_cycle_collect", *passed, *failed, "a bound getAttribute kept by V8 holds its receiver", ok);
    }

    if (shouldRunCase(case_filter, "a bound getAttributeNS kept by V8 holds its receiver")) {
        const ok = runBoundMethodTest(*client, "getAttributeNS", true);
        checkCase("e2e_bridge_cycle_collect", *passed, *failed, "a bound getAttributeNS kept by V8 holds its receiver", ok);
    }

    if (shouldRunCase(case_filter, "a retained unbound fast method preserves caller receiver semantics after collection")) {
        let ok = client.setContent(CYCLE_PAGE);
        const before_opt = if (ok) getBridgeStats(*client) else null;
        if (before_opt == null) ok = false;
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const host = document.getElementById('host');" ++
                "  if (!host) return false;" ++
                "  const getters = [];" ++
                "  for (let i = 0; i < 50; i++) {" ++
                "    const el = document.createElement('i');" ++
                "    Object.assign(el, { __fiber: { stateNode: el, i } });" ++
                "    host.appendChild(el);" ++
                "    host.removeChild(el);" ++
                "    getters.push(el.getAttribute);" ++
                "  }" ++
                "  Reflect.set(globalThis, 'getters', getters);" ++
                "  return true;" ++
                "})()",
            );
        }
        const probe_expr =
            "(() => {" ++
            "  const raw = Reflect.get(globalThis, 'getters');" ++
            "  const host = document.getElementById('host');" ++
            "  if (!Array.isArray(raw) || !host) return false;" ++
            "  let illegalInvocations = 0;" ++
            "  let foreignReceivers = 0;" ++
            "  for (const get of raw) {" ++
            "    if (typeof get !== 'function') return false;" ++
            "    try { get('id'); } catch (error) { if (String(error) === 'TypeError: Illegal invocation') illegalInvocations++; }" ++
            "    if (get.call(host, 'id') === 'host') foreignReceivers++;" ++
            "  }" ++
            "  return illegalInvocations === 50 && foreignReceivers === 50;" ++
            "})()";
        if (ok) ok = client.evalTrue(probe_expr);
        if (ok) ok = collectBoa(*client);
        const after_opt = if (ok) getBridgeStats(*client) else null;
        if (b := before_opt) {
            if (a := after_opt) {
                ok = ok && ((a.cc_weakened - b.cc_weakened) >= 50);
            } else {
                ok = false;
            }
        }
        if (ok) ok = client.evalTrue(probe_expr);
        if (ok) {
            if (s := getBridgeStats(*client)) {
                ok = s.cc_dead_reads == 0;
            } else {
                ok = false;
            }
        }
        checkCase("e2e_bridge_cycle_collect", *passed, *failed, "a retained unbound fast method preserves caller receiver semantics after collection", ok);
    }

    if (shouldRunCase(case_filter, "the timer skips idle epochs and resumes after a change")) {
        let ok = client.setContent(CYCLE_PAGE);
        if (ok) ok = makeCycles(*client, 50);
        if (ok) {
            const first = getBridgeStats(*client);
            if (first == null) {
                ok = false;
            } else {
                const deadline = nowMs() + 15_000;
                let got_skipped = false;
                while (nowMs() < deadline) {
                    if (s := getBridgeStats(*client)) {
                        if (s.cc_skipped > 0) {
                            got_skipped = true;
                            break;
                        }
                    } else {
                        break;
                    }
                    sleepMs(200);
                }
                ok = got_skipped;
            }
        }
        const idle_opt = if (ok) getBridgeStats(*client) else null;
        if (idle := idle_opt) {
            ok = makeCycles(*client, 50);
            if (ok) {
                const deadline = nowMs() + 15_000;
                let resumed = false;
                while (nowMs() < deadline) {
                    if (s := getBridgeStats(*client)) {
                        if (s.cc_runs > idle.cc_runs) {
                            resumed = true;
                            break;
                        }
                    } else {
                        break;
                    }
                    sleepMs(200);
                }
                ok = resumed;
            }
        } else {
            ok = false;
        }
        checkCase("e2e_bridge_cycle_collect", *passed, *failed, "the timer skips idle epochs and resumes after a change", ok);
    }

    if (shouldRunCase(case_filter, "epochs keep and back off from an unchanged gray graph")) {
        let ok = client.setContent(CYCLE_PAGE);
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const host = document.getElementById('host');" ++
                "  const kept = Reflect.get(window, 'v8kept');" ++
                "  if (!host || !Array.isArray(kept)) return false;" ++
                "  for (let i = 0; i < 20; i++) {" ++
                "    const el = document.createElement('div');" ++
                "    Object.assign(el, { __fiber: { stateNode: el, i } });" ++
                "    kept.push(el);" ++
                "  }" ++
                "  setInterval(() => { Array.from({ length: 64 }, (_, i) => ({ i })); }, 50);" ++
                "  return true;" ++
                "})()",
            );
        }
        if (ok) {
            if (getBridgeStats(*client) == null) {
                ok = false;
            } else {
                const deadline1 = nowMs() + 30_000;
                let got_carried = false;
                while (nowMs() < deadline1) {
                    if (s := getBridgeStats(*client)) {
                        if (s.cc_carried > 0) {
                            got_carried = true;
                            break;
                        }
                    } else break;
                    sleepMs(200);
                }
                ok = got_carried;
                if (ok) {
                    const deadline2 = nowMs() + 30_000;
                    let got_skipped = false;
                    while (nowMs() < deadline2) {
                        if (s := getBridgeStats(*client)) {
                            if (s.cc_skipped > 0) {
                                got_skipped = true;
                                break;
                            }
                        } else break;
                        sleepMs(200);
                    }
                    ok = got_skipped;
                }
                if (ok) {
                    if (s := getBridgeStats(*client)) {
                        ok = s.cc_dead_reads == 0;
                    } else ok = false;
                }
            }
        }
        checkCase("e2e_bridge_cycle_collect", *passed, *failed, "epochs keep and back off from an unchanged gray graph", ok);
    }

    if (shouldRunCase(case_filter, "a WeakMap value stays reachable through its V8-held key")) {
        let ok = client.setContent("<div id=host></div><script>\nwindow.v8kept = [];\n</script><div id=holder></div>");
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const holder = document.getElementById('holder');" ++
                "  if (!holder) return false;" ++
                "  const wm = new WeakMap();" ++
                "  Reflect.set(globalThis, 'wm', wm);" ++
                "  for (let i = 0; i < 200; i++) {" ++
                "    const k = { i };" ++
                "    Reflect.set(holder, '__k' + i, k);" ++
                "    const o = { el: new Event('t' + i) };" ++
                "    wm.set(k, o);" ++
                "    Reflect.set(holder, '__t' + i, o);" ++
                "  }" ++
                "  return true;" ++
                "})()",
            );
        }
        if (ok) ok = collectBoa(*client);
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const holder = document.getElementById('holder');" ++
                "  if (!holder) return false;" ++
                "  for (let i = 0; i < 200; i++) Reflect.set(holder, '__t' + i, null);" ++
                "  return true;" ++
                "})()",
            );
        }
        if (ok) {
            let round: u32 = 0;
            while (round < 20) : (round += 1) {
                if (!client.evalTrue("(() => { const holder = document.getElementById('holder'); if (holder) Reflect.set(holder, '__s', 'x'.repeat(1 << 20) + Math.random()); return true; })()")) {
                    ok = false;
                    break;
                }
            }
        }
        if (ok) ok = collectBoa(*client);
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const holder = document.getElementById('holder');" ++
                "  const wm = Reflect.get(globalThis, 'wm');" ++
                "  if (!holder || !(wm instanceof WeakMap)) return false;" ++
                "  let intact = 0;" ++
                "  for (let i = 0; i < 200; i++) {" ++
                "    try {" ++
                "      const o = wm.get(Reflect.get(holder, '__k' + i));" ++
                "      const el = typeof o === 'object' && o !== null ? Reflect.get(o, 'el') : undefined;" ++
                "      if (el instanceof Event && el.type === 't' + i) intact++;" ++
                "    } catch {}" ++
                "  }" ++
                "  return intact === 200;" ++
                "})()",
            );
        }
        if (ok) {
            if (s := getBridgeStats(*client)) {
                ok = s.cc_dead_reads == 0;
            } else ok = false;
        }
        checkCase("e2e_bridge_cycle_collect", *passed, *failed, "a WeakMap value stays reachable through its V8-held key", ok);
    }

    std.debug.print("[e2e_bridge_cycle_collect] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
