import {
    CdpClient,
    checkCase,
    shouldRunCase,
    extractJsonString,
    extractJsonInt,
    sleepMs,
} from "./batch32_helpers";

const FIXTURE: []const u8 = "https://ks.invalid/__fixtures/lifecycle.html";

fn enableDomains(client: *CdpClient): bool {
    const r1 = client.send("Runtime.enable", "{}") catch return false;
    client.alloc.free(r1);
    const r2 = client.send("Page.enable", "{}") catch return false;
    client.alloc.free(r2);
    return true;
}

fn findDefaultContextId(client: *CdpClient): i64 {
    let ctx_id: i64 = 0;
    for (ev of client.events.items) {
        if (std.mem.indexOf(u8, ev, "\"Runtime.executionContextCreated\"") != null &&
            std.mem.indexOf(u8, ev, "\"isDefault\":true") != null)
        {
            if (id := extractJsonInt(ev, "id")) {
                ctx_id = id;
            }
        }
    }
    return ctx_id;
}

fn countBindingCalled(client: *CdpClient, binding_name: []const u8): usize {
    let count: usize = 0;
    for (ev of client.events.items) {
        if (std.mem.indexOf(u8, ev, "\"Runtime.bindingCalled\"") != null) {
            if (nm := extractJsonString(ev, "name")) {
                if (std.mem.eql(u8, nm, binding_name)) {
                    count += 1;
                }
            }
        }
    }
    return count;
}

fn findLastBindingCalled(client: *CdpClient, binding_name: []const u8): ([]const u8)? {
    let i: usize = client.events.items.len;
    while (i > 0) {
        i -= 1;
        const ev = client.events.items[i];
        if (std.mem.indexOf(u8, ev, "\"Runtime.bindingCalled\"") != null) {
            if (nm := extractJsonString(ev, "name")) {
                if (std.mem.eql(u8, nm, binding_name)) {
                    return ev;
                }
            }
        }
    }
    return null;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_expose_function] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (!enableDomains(*client)) {
        std.debug.print("[e2e_expose_function] failed to enable Runtime/Page\n", .{});
        return false;
    }

    if (shouldRunCase(case_filter, "raw CDP: addBinding before navigate emits bindingCalled")) {
        client.clearEvents();
        let ok = false;
        const add_res = client.send("Runtime.addBinding", "{\"name\":\"ksProbe\"}") catch "";
        if (add_res.len > 0) {
            alloc.free(add_res);
            if (client.navigate(FIXTURE)) {
                const ev_res = client.evaluate("window.ksProbe('hello-from-page'); null") catch "";
                if (ev_res.len > 0) alloc.free(ev_res);

                // Pump once if bindingCalled wasn't flushed yet
                if (findLastBindingCalled(*client, "ksProbe") == null) {
                    sleepMs(20);
                    const p_res = client.evaluate("null") catch "";
                    if (p_res.len > 0) alloc.free(p_res);
                }

                const live_ctx = findDefaultContextId(*client);
                if (ev := findLastBindingCalled(*client, "ksProbe")) {
                    const nm_ok = if (nm := extractJsonString(ev, "name")) std.mem.eql(u8, nm, "ksProbe") else false;
                    const pl_ok = if (pl := extractJsonString(ev, "payload")) std.mem.eql(u8, pl, "hello-from-page") else false;
                    const ctx_ev = extractJsonInt(ev, "executionContextId") orelse 0;
                    ok = nm_ok && pl_ok && live_ctx > 0 && ctx_ev == live_ctx;
                }
            }
        }
        checkCase(
            "e2e_expose_function",
            *passed,
            *failed,
            "raw CDP: addBinding before navigate emits bindingCalled",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "raw CDP: addBinding after load live-installs; removeBinding stops events")) {
        let ok = false;
        if (client.navigate(FIXTURE)) {
            client.clearEvents();
            const add_res = client.send("Runtime.addBinding", "{\"name\":\"ksLive\"}") catch "";
            if (add_res.len > 0) {
                alloc.free(add_res);
                const r1 = client.evaluate("window.ksLive('live-install'); null") catch "";
                if (r1.len > 0) alloc.free(r1);
                if (findLastBindingCalled(*client, "ksLive") == null) {
                    sleepMs(20);
                    const p1 = client.evaluate("null") catch "";
                    if (p1.len > 0) alloc.free(p1);
                }

                const r2 = client.evaluate("window.ksLive(42); null") catch "";
                if (r2.len > 0) alloc.free(r2);

                const rem_res = client.send("Runtime.removeBinding", "{\"name\":\"ksLive\"}") catch "";
                if (rem_res.len > 0) alloc.free(rem_res);

                const still_fn = client.evalContains(
                    "window.ksLive('after-remove'); typeof window.ksLive",
                    "\"value\":\"function\"",
                );

                sleepMs(100);
                const p2 = client.evaluate("null") catch "";
                if (p2.len > 0) alloc.free(p2);

                const cnt = countBindingCalled(*client, "ksLive");
                let pl_ok = false;
                if (ev := findLastBindingCalled(*client, "ksLive")) {
                    if (pl := extractJsonString(ev, "payload")) {
                        pl_ok = std.mem.eql(u8, pl, "live-install");
                    }
                }
                ok = still_fn && cnt == 1 && pl_ok;
            }
        }
        checkCase(
            "e2e_expose_function",
            *passed,
            *failed,
            "raw CDP: addBinding after load live-installs; removeBinding stops events",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "puppeteer exposeFunction before goto round-trips")) {
        client.clearEvents();
        let ok = false;
        const add_res = client.send("Runtime.addBinding", "{\"name\":\"puppeteer_ksCompute\"}") catch "";
        if (add_res.len > 0) {
            alloc.free(add_res);
            const init_script =
                "{\"source\":\"(() => {" ++
                "  const cbs = globalThis.__ks_cbs = globalThis.__ks_cbs || {};" ++
                "  let seq = 0;" ++
                "  globalThis.ksCompute = (...args) => new Promise((resolve, reject) => {" ++
                "    const id = ++seq;" ++
                "    cbs[id] = { resolve, reject };" ++
                "    globalThis.puppeteer_ksCompute(JSON.stringify({ name: 'ksCompute', seq: id, args }));" ++
                "  });" ++
                "})()\"}";
            const sc_res = client.send("Page.addScriptToEvaluateOnNewDocument", init_script) catch "";
            if (sc_res.len > 0) {
                alloc.free(sc_res);
                if (client.navigate(FIXTURE)) {
                    const kicked = client.evalContains(
                        "(() => {" ++
                        "  window.__done = 'pending';" ++
                        "  window.ksCompute(9, 4).then(" ++
                        "    (v) => { window.__done = 'resolved:' + v; }," ++
                        "    (e) => { window.__done = 'rejected:' + String(e); }" ++
                        "  );" ++
                        "  return 'kicked';" ++
                        "})()",
                        "\"value\":\"kicked\"",
                    );
                    if (findLastBindingCalled(*client, "puppeteer_ksCompute") == null) {
                        sleepMs(20);
                        const p1 = client.evaluate("null") catch "";
                        if (p1.len > 0) alloc.free(p1);
                    }
                    const seen_ev = findLastBindingCalled(*client, "puppeteer_ksCompute") != null;
                    if (seen_ev) {
                        const res_call = client.evaluate(
                            "(() => { const c = globalThis.__ks_cbs[1]; if (c) { delete globalThis.__ks_cbs[1]; c.resolve(9 * 4); } return true; })()",
                        ) catch "";
                        if (res_call.len > 0) alloc.free(res_call);
                    }
                    const done_ok = client.evalContains("window.__done", "\"value\":\"resolved:36\"");
                    ok = kicked && seen_ev && done_ok;
                }
            }
        }
        checkCase(
            "e2e_expose_function",
            *passed,
            *failed,
            "puppeteer exposeFunction before goto round-trips",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "puppeteer exposeFunction added after load round-trips")) {
        let ok = false;
        if (client.navigate(FIXTURE)) {
            client.clearEvents();
            const add_res = client.send("Runtime.addBinding", "{\"name\":\"puppeteer_ksLate\"}") catch "";
            if (add_res.len > 0) {
                alloc.free(add_res);
                const kicked = client.evalContains(
                    "(() => {" ++
                    "  const cbs = globalThis.__ks_late_cbs = {};" ++
                    "  let seq = 0;" ++
                    "  globalThis.ksLate = (s) => new Promise((resolve, reject) => {" ++
                    "    const id = ++seq;" ++
                    "    cbs[id] = { resolve, reject };" ++
                    "    globalThis.puppeteer_ksLate(JSON.stringify({ name: 'ksLate', seq: id, args: [s] }));" ++
                    "  });" ++
                    "  window.__lateResult = null;" ++
                    "  window.ksLate('kitesurf').then((v) => { window.__lateResult = v; });" ++
                    "  return 'kicked';" ++
                    "})()",
                    "\"value\":\"kicked\"",
                );
                if (findLastBindingCalled(*client, "puppeteer_ksLate") == null) {
                    sleepMs(20);
                    const p1 = client.evaluate("null") catch "";
                    if (p1.len > 0) alloc.free(p1);
                }
                if (findLastBindingCalled(*client, "puppeteer_ksLate") != null) {
                    const res_call = client.evaluate(
                        "(() => { const c = globalThis.__ks_late_cbs[1]; if (c) { delete globalThis.__ks_late_cbs[1]; c.resolve('kitesurf'.toUpperCase()); } return true; })()",
                    ) catch "";
                    if (res_call.len > 0) alloc.free(res_call);
                }
                const late_ok = client.evalContains("window.__lateResult", "\"value\":\"KITESURF\"");
                ok = kicked && late_ok;
            }
        }
        checkCase(
            "e2e_expose_function",
            *passed,
            *failed,
            "puppeteer exposeFunction added after load round-trips",
            ok,
        );
    }

    std.debug.print("[e2e_expose_function] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
