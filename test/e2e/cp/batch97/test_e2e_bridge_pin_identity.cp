import { CdpClient, checkCase, shouldRunCase } from "./batch97_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_bridge_pin_identity] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a boa function round-trips through the DOM to the same object (I3)")) {
        const set_ok = client.setContent("<button id=b>b</button>");
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const el = document.getElementById('b');" ++
            "  if (!el) return false;" ++
            "  const f = function () {};" ++
            "  el.onclick = f;" ++
            "  return el.onclick === f;" ++
            "})()",
        );
        checkCase(
            "e2e_bridge_pin_identity",
            *passed,
            *failed,
            "a boa function round-trips through the DOM to the same object (I3)",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "the same V8 object yields the same boa proxy (I2)")) {
        const set_ok = client.setContent("<p>i2</p>");
        const ok = set_ok && client.evalTrue("document.body === document.body");
        checkCase(
            "e2e_bridge_pin_identity",
            *passed,
            *failed,
            "the same V8 object yields the same boa proxy (I2)",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "repeated method reads yield the same boa proxy (Chrome parity)")) {
        const set_ok = client.setContent("<p>m</p>");
        const ok = set_ok && client.evalTrue("document.createElement === document.createElement");
        checkCase(
            "e2e_bridge_pin_identity",
            *passed,
            *failed,
            "repeated method reads yield the same boa proxy (Chrome parity)",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "the same boa function yields one V8 wrapper across crossings (I2)")) {
        const set_ok = client.setContent("<p>wrap</p>");
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const f = function () {};" ++
            "  const win = Reflect.get(globalThis, 'window');" ++
            "  const ctor = typeof win === 'object' && win !== null ? Reflect.get(win, 'Object') : undefined;" ++
            "  const objectIs = typeof ctor === 'function' ? Reflect.get(ctor, 'is') : undefined;" ++
            "  if (typeof objectIs !== 'function') return false;" ++
            "  return objectIs(f, f) === true;" ++
            "})()",
        );
        checkCase(
            "e2e_bridge_pin_identity",
            *passed,
            *failed,
            "the same boa function yields one V8 wrapper across crossings (I2)",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "removeEventListener with the same boa handler removes it")) {
        const set_ok = client.setContent("<button id=b>b</button>");
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  let n = 0;" ++
            "  const el = document.getElementById('b');" ++
            "  if (!el) return false;" ++
            "  const h = () => { n++; };" ++
            "  el.addEventListener('click', h);" ++
            "  el.click();" ++
            "  el.removeEventListener('click', h);" ++
            "  el.click();" ++
            "  return n === 1;" ++
            "})()",
        );
        checkCase(
            "e2e_bridge_pin_identity",
            *passed,
            *failed,
            "removeEventListener with the same boa handler removes it",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a V8 function stored in a boa object reads back as itself in V8")) {
        const set_ok = client.setContent(
            "<script>" ++
            "  window.f = function () {}.bind(null, 1);" ++
            "  window.getF = () => [f];" ++
            "  window.inObj = (o) => o.x === f && o.x === o.x;" ++
            "  window.inArr = (a) => a[0] === f;" ++
            "</script>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const getF = Reflect.get(globalThis, 'getF');" ++
            "  const inObj = Reflect.get(globalThis, 'inObj');" ++
            "  const inArr = Reflect.get(globalThis, 'inArr');" ++
            "  if (typeof getF !== 'function' || typeof inObj !== 'function' || typeof inArr !== 'function') return false;" ++
            "  const [f] = getF();" ++
            "  return inObj({ x: f }) === true && inArr([f]) === true;" ++
            "})()",
        );
        checkCase(
            "e2e_bridge_pin_identity",
            *passed,
            *failed,
            "a V8 function stored in a boa object reads back as itself in V8",
            ok,
        );
    }

    std.debug.print("[e2e_bridge_pin_identity] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
