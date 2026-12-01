import { CdpClient, BridgeStats, checkCase, shouldRunCase } from "./batch97_helpers";

fn mints(b: BridgeStats): i64 {
    return b.boa_pins + b.released_boa;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_bridge_pin_stats] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "bridge pin counters are exposed and numeric")) {
        const set_ok = client.setContent("<p>pins</p>");
        const ev_ok = client.evalContains("document.body.tagName", "\"P\"");
        const b = client.getBridgeStats();
        const ok = set_ok && ev_ok && b.ok && b.has_pin_counters && b.v8_pins > 0;
        checkCase(
            "e2e_bridge_pin_stats",
            *passed,
            *failed,
            "bridge pin counters are exposed and numeric",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "fresh crossings mint pins; identical crossings dedupe")) {
        const set_ok = client.setContent("<div id=t>x</div>");
        const warm_ok = client.evalContains("document.getElementById('t')?.tagName ?? 'missing #t'", "\"DIV\"");
        const before = client.getBridgeStats();
        const fresh_ok = client.evalTrue(
            "(() => {" ++
            "  const d = document.getElementById('t');" ++
            "  if (!d) return false;" ++
            "  for (let i = 0; i < 300; i++) d.onclick = function () {};" ++
            "  return true;" ++
            "})()",
        );
        const after_fresh = client.getBridgeStats();
        const same_ok = client.evalTrue(
            "(() => {" ++
            "  const d = document.getElementById('t');" ++
            "  if (!d) return false;" ++
            "  const f = function () {};" ++
            "  for (let i = 0; i < 300; i++) d.onclick = f;" ++
            "  return true;" ++
            "})()",
        );
        const after_same = client.getBridgeStats();
        const ok = set_ok && warm_ok && before.has_pin_counters && fresh_ok && after_fresh.has_pin_counters && same_ok && after_same.has_pin_counters &&
            ((mints(after_fresh) - mints(before)) >= 300) &&
            ((mints(after_same) - mints(after_fresh)) < 100);
        checkCase(
            "e2e_bridge_pin_stats",
            *passed,
            *failed,
            "fresh crossings mint pins; identical crossings dedupe",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "wrapper death releases the boa pin (Phase 3 eviction)")) {
        const set_ok = client.setContent(
            "<div id=t>gc</div><script>globalThis.__pressure = function () {" ++
            "  let a = []; for (let i = 0; i < 16; i++) a.push(new Array(1 << 17).fill(i));" ++
            "  return a.length;" ++
            "};</script>",
        );
        const before = client.getBridgeStats();
        const mint_ok = client.evalTrue(
            "(() => {" ++
            "  const d = document.getElementById('t');" ++
            "  if (!d) return false;" ++
            "  for (let i = 0; i < 200; i++) d.onclick = function () {};" ++
            "  return true;" ++
            "})()",
        );
        let released: i64 = 0;
        if (set_ok && before.has_pin_counters && mint_ok) {
            const init_now = client.getBridgeStats();
            if (init_now.ok) {
                released = init_now.released_boa - before.released_boa;
            }
            let round: u32 = 0;
            while (round < 200 && released < 150) : (round += 1) {
                * = client.evalContains("globalThis.__pressure()", "\"value\":16");
                const now = client.getBridgeStats();
                if (now.ok) {
                    released = now.released_boa - before.released_boa;
                }
            }
        }
        const ok = set_ok && before.has_pin_counters && mint_ok && released >= 150;
        checkCase(
            "e2e_bridge_pin_stats",
            *passed,
            *failed,
            "wrapper death releases the boa pin (Phase 3 eviction)",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "burst-minted wrappers release under GC pressure (stranding regression)")) {
        const set_ok = client.setContent(
            "<p>burst</p><script>" ++
            "  globalThis.__hammer = (n) => { const cb = globalThis.__cb; for (let i = 0; i < n; i++) cb(); return n; };" ++
            "  globalThis.__pressure = () => { let a = []; for (let i = 0; i < 200000; i++) a.push({ x: i }); return a.length; };" ++
            "</script>",
        );
        const cb_ok = client.evalContains("(() => { globalThis.__cb = () => ({}); return 1; })()", "\"value\":1");
        const before = client.getBridgeStats();
        const hammer_ok = client.evalContains("globalThis.__hammer(5000)", "\"value\":5000");
        let released: i64 = 0;
        if (set_ok && cb_ok && before.has_pin_counters && hammer_ok) {
            let round: u32 = 0;
            while (round < 40 && released < 4500) : (round += 1) {
                * = client.evalContains("globalThis.__pressure()", "\"value\":200000");
                const now = client.getBridgeStats();
                if (now.ok) {
                    released = now.released_boa - before.released_boa;
                }
            }
        }
        const ok = set_ok && cb_ok && before.has_pin_counters && hammer_ok && released >= 4500;
        checkCase(
            "e2e_bridge_pin_stats",
            *passed,
            *failed,
            "burst-minted wrappers release under GC pressure (stranding regression)",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "boa GC collecting a proxy releases its V8 pin (Phase 4 eviction)")) {
        const set_ok = client.setContent("<div id=t>p4</div>");
        const before = client.getBridgeStats();
        const rects_ok = client.evalTrue(
            "(() => {" ++
            "  const d = document.getElementById('t');" ++
            "  if (!d) return false;" ++
            "  for (let i = 0; i < 500; i++) d.getBoundingClientRect();" ++
            "  return true;" ++
            "})()",
        );
        let released_v8: i64 = 0;
        if (set_ok && before.has_pin_counters && rects_ok) {
            let round: u32 = 0;
            while (round < 30 && released_v8 == 0) : (round += 1) {
                * = client.evalContains(
                    "(() => { const a = []; for (let i = 0; i < 50000; i++) a.push({ x: i }); return a.length; })()",
                    "\"value\":50000",
                );
                const now = client.getBridgeStats();
                if (now.ok) {
                    released_v8 = now.released_v8 - before.released_v8;
                }
            }
        }
        const ok = set_ok && before.has_pin_counters && rects_ok && released_v8 > 0;
        checkCase(
            "e2e_bridge_pin_stats",
            *passed,
            *failed,
            "boa GC collecting a proxy releases its V8 pin (Phase 4 eviction)",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "repeated method reads reuse one pin (Phase 1 dedupe)")) {
        const set_ok = client.setContent("<div id=t>m</div>");
        const warm_ok = client.evalContains("document.getElementById('t') ? true : false", "\"value\":true");
        const before = client.getBridgeStats();
        const read_ok = client.evalTrue(
            "(() => {" ++
            "  for (let i = 0; i < 300; i++) {" ++
            "    document.getElementById('t');" ++
            "    void document.body.appendChild;" ++
            "  }" ++
            "  return true;" ++
            "})()",
        );
        const after = client.getBridgeStats();
        const ok = set_ok && warm_ok && before.has_pin_counters && read_ok && after.has_pin_counters && ((after.v8_pins - before.v8_pins) < 100);
        checkCase(
            "e2e_bridge_pin_stats",
            *passed,
            *failed,
            "repeated method reads reuse one pin (Phase 1 dedupe)",
            ok,
        );
    }

    std.debug.print("[e2e_bridge_pin_stats] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
