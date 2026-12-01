import { CdpClient, checkCase, shouldRunCase, sleepMs } from "./batch60_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_script_redirect_policy] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const c1 = "script-src applies to the target of a script's redirect";
    if (shouldRunCase(case_filter, c1)) {
        const set_ok = client.setContent(
            "<!doctype html>" ++
            "<meta http-equiv=\"Content-Security-Policy\" content=\"script-src https://ks.invalid\">" ++
            "<title>start</title>" ++
            "<script src=\"https://ks.invalid/__fixtures/loud-redirect?to=https%3A%2F%2Fks-other.invalid%2F__fixtures%2Finserted-ok.js\"></script>",
        );
        let ok = false;
        if (set_ok) {
            sleepMs(200);
            ok = client.evalTrue("(Reflect.get(window, '__insertedRan') ?? false) === false");
        }
        checkCase("e2e_script_redirect_policy", *passed, *failed, c1, ok);
    }

    const c2 = "a script that redirects within script-src still runs";
    if (shouldRunCase(case_filter, c2)) {
        let ok = false;
        if (client.resetTarget()) {
            const set_ok = client.setContent(
                "<!doctype html>" ++
                "<meta http-equiv=\"Content-Security-Policy\" content=\"script-src https://ks.invalid\">" ++
                "<title>start</title>" ++
                "<script src=\"https://ks.invalid/__fixtures/loud-redirect?to=https%3A%2F%2Fks.invalid%2F__fixtures%2Finserted-ok.js\"></script>",
            );
            if (set_ok) {
                ok = client.waitForTrue("(Reflect.get(window, '__insertedRan') ?? false) === true", 5000);
            }
        }
        checkCase("e2e_script_redirect_policy", *passed, *failed, c2, ok);
    }

    const c3 = "a cross-origin frame never fetches a redirect hop its CSP refuses";
    if (shouldRunCase(case_filter, c3)) {
        let ok = false;
        if (client.resetTarget() && client.gotoLoad("https://ks.invalid/__fixtures/lifecycle.html", 30000)) {
            const setup_ok = client.evalTrue(
                "(() => {" ++
                "  window.__msgs = [];" ++
                "  window.__testKey = Math.random().toString(36).slice(2);" ++
                "  addEventListener('message', (e) => window.__msgs.push(String(e.data)));" ++
                "  const hop = 'https://ks-alt.invalid/__fixtures/oopif-csp-hop/' + window.__testKey + '.js';" ++
                "  const src = 'https://ks-other.invalid/__fixtures/loud-redirect?to=' + encodeURIComponent(hop);" ++
                "  const qs = new URLSearchParams({ csp: \"script-src https://ks-other.invalid 'nonce-n0nce'\", src });" ++
                "  const frame = document.createElement('iframe');" ++
                "  frame.src = 'https://ks-other.invalid/__fixtures/oopif-csp-frame.html?' + qs.toString();" ++
                "  document.body.appendChild(frame);" ++
                "  return true;" ++
                "})()",
            );
            if (setup_ok && client.waitForTrue("(window.__msgs ?? []).includes('parsed')", 20000)) {
                const msgs_ok = client.evalTrue(
                    "(window.__msgs ?? []).filter((m) => m !== 'parsed').length === 0",
                );
                const hits_ok = client.evalTrue(
                    "fetch('/__fixtures/oopif-csp-hits/' + window.__testKey).then((r) => r.json()).then((b) => b.hits === 0)",
                );
                ok = msgs_ok && hits_ok;
            }
        }
        checkCase("e2e_script_redirect_policy", *passed, *failed, c3, ok);
    }

    const c4 = "a cross-origin frame refuses an inline script without a nonce";
    if (shouldRunCase(case_filter, c4)) {
        let ok = false;
        if (client.resetTarget() && client.gotoLoad("https://ks.invalid/__fixtures/lifecycle.html", 30000)) {
            const setup_ok = client.evalTrue(
                "(() => {" ++
                "  window.__msgs = [];" ++
                "  addEventListener('message', (e) => window.__msgs.push(String(e.data)));" ++
                "  const qs = new URLSearchParams({ csp: \"script-src 'nonce-n0nce'\", inline: '1' });" ++
                "  const frame = document.createElement('iframe');" ++
                "  frame.src = 'https://ks-other.invalid/__fixtures/oopif-csp-frame.html?' + qs.toString();" ++
                "  document.body.appendChild(frame);" ++
                "  return true;" ++
                "})()",
            );
            if (setup_ok && client.waitForTrue("(window.__msgs ?? []).includes('parsed')", 20000)) {
                ok = client.evalTrue(
                    "(window.__msgs ?? []).filter((m) => m !== 'parsed').length === 0",
                );
            }
        }
        checkCase("e2e_script_redirect_policy", *passed, *failed, c4, ok);
    }

    std.debug.print("[e2e_script_redirect_policy] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
