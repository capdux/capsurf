import { CdpClient, checkCase, extractJsonU64, shouldRunCase } from "./batch95_helpers";

const PROBE_HTML =
    "<div id=t>arr</div><script>\n" ++
    "  globalThis.__isArr = (a) => Array.isArray(a);\n" ++
    "  globalThis.__inst = (a) => a instanceof Array;\n" ++
    "  globalThis.__json = (a) => JSON.stringify(a);\n" ++
    "  globalThis.__spread = (a) => [...a].join(\",\");\n" ++
    "  globalThis.__forof = (a) => { let s = 0; for (const x of a) s += x; return s; };\n" ++
    "  globalThis.__from = (a) => Array.from(a).length;\n" ++
    "  globalThis.__concat = (a) => a.concat([9]).length;\n" ++
    "  globalThis.__slice = (a) => a.slice(1).join(\",\");\n" ++
    "  globalThis.__map = (a) => a.map((x) => x * 2).join(\",\");\n" ++
    "  globalThis.__u8 = (a) => new Uint8Array(a).join(\",\");\n" ++
    "  globalThis.__len = (a) => a.length;\n" ++
    "  globalThis.__gopdLen = (a) => {\n" ++
    "    const d = Object.getOwnPropertyDescriptor(a, \"length\");\n" ++
    "    return { c: d.configurable, w: d.writable, v: d.value };\n" ++
    "  };\n" ++
    "  globalThis.__names = (a) => Object.getOwnPropertyNames(a).join(\",\");\n" ++
    "  globalThis.__mutate = (a) => { a[0] = 42; a.push(7); return a.length; };\n" ++
    "  globalThis.__truncate = (a) => { a.length = 1; return a.length; };\n" ++
    "  globalThis.__delLen = (a) => Reflect.deleteProperty(a, \"length\");\n" ++
    "  globalThis.__keepLen = () => globalThis.__keep.length;\n" ++
    "  globalThis.__is = (a, b) => Object.is(a, b);\n" ++
    "  globalThis.__read3 = () => {\n" ++
    "    const b = globalThis.__big;\n" ++
    "    return [b[0].i, b[1].i, b[2].i].join(\",\");\n" ++
    "  };\n" ++
    "  globalThis.__dropBig = () => { globalThis.__big = null; };\n" ++
    "  globalThis.__pressure = () => {\n" ++
    "    let a = []; for (let i = 0; i < 200000; i++) a.push({ x: i }); return a.length;\n" ++
    "  };\n" ++
    "  globalThis.__cloneV8Holey = () => {\n" ++
    "    const a = [1, , 3]; a.foo = \"bar\";\n" ++
    "    const c = structuredClone(a);\n" ++
    "    return { hole: !(1 in c), foo: c.foo, len: c.length };\n" ++
    "  };\n" ++
    "</script>";

struct BridgeMints {
    ok: bool = false,
    mints: u64 = 0,
    released_boa: u64 = 0,
}

fn queryBridgeMints(client: *CdpClient, alloc: std.mem.Allocator): BridgeMints {
    let params_buf: [256]u8 = undefined;
    const params = std.fmt.bufPrint(&params_buf, "{{\"targetId\":\"{s}\"}}", .{client.targetId()}) catch return BridgeMints{};
    const res = client.send("Kitesurf.getMemoryStats", params) catch return BridgeMints{};
    defer alloc.free(res);
    const boa_pins = extractJsonU64(res, "boaPins") orelse return BridgeMints{};
    const rel_boa = extractJsonU64(res, "releasedBoa") orelse return BridgeMints{};
    return BridgeMints{
        ok: true,
        mints: boa_pins + rel_boa,
        released_boa: rel_boa,
    };
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_bridge_array_lazy] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "V8 sees an Array: isArray, instanceof, CDP subtype, by-value round-trip")) {
        const set_ok = client.setContent(PROBE_HTML);
        const ok1 = set_ok && client.evalTrue(
            "(() => { const a = [1, 2, 3]; return globalThis.__isArr(a) === true && globalThis.__inst(a) === true; })()",
        );
        let ok2 = false;
        if (ok1) {
            const eval_res = client.send("Runtime.evaluate", "{\"expression\":\"[1,2,3]\"}") catch "";
            defer if (eval_res.len > 0) alloc.free(eval_res);
            ok2 = std.mem.indexOf(u8, eval_res, "\"subtype\":\"array\"") != null;
        }
        const ok3 = ok2 && client.evalTrue(
            "(() => JSON.stringify([1, { a: 2 }, [3]]) === '[1,{\"a\":2},[3]]')()",
        );
        checkCase(
            "e2e_bridge_array_lazy",
            *passed,
            *failed,
            "V8 sees an Array: isArray, instanceof, CDP subtype, by-value round-trip",
            ok3,
        );
    }

    if (shouldRunCase(case_filter, "reads through [[Get]]: JSON, holes, iteration, natives, typed arrays")) {
        const set_ok = client.setContent(PROBE_HTML);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const g = globalThis;" ++
            "  const holey = [1, , 3];" ++
            "  return g.__json([1, [2, 3], { x: 1 }]) === '[1,[2,3],{\"x\":1}]'" ++
            "    && g.__json(holey) === '[1,null,3]'" ++
            "    && g.__spread([1, 2, 3]) === '1,2,3'" ++
            "    && g.__forof([1, 2, 3]) === 6" ++
            "    && g.__from([4, 5]) === 2" ++
            "    && g.__concat([1, 2]) === 3" ++
            "    && g.__slice([1, 2, 3]) === '2,3'" ++
            "    && g.__map([1, 2, 3]) === '2,4,6'" ++
            "    && g.__u8([1, 2, 255]) === '1,2,255'" ++
            "    && g.__len([9, 9, 9, 9]) === 4;" ++
            "})()",
        );
        checkCase(
            "e2e_bridge_array_lazy",
            *passed,
            *failed,
            "reads through [[Get]]: JSON, holes, iteration, natives, typed arrays",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "Array-target proxy invariants: gopd(length) and ownKeys")) {
        const set_ok = client.setContent(PROBE_HTML);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const a = [7, 8];" ++
            "  const gopd = globalThis.__gopdLen(a);" ++
            "  const names = String(globalThis.__names(a)).split(',');" ++
            "  return gopd.c === false && gopd.w === true && gopd.v === 2" ++
            "    && names.includes('length') && names.includes('0') && names.includes('1');" ++
            "})()",
        );
        checkCase(
            "e2e_bridge_array_lazy",
            *passed,
            *failed,
            "Array-target proxy invariants: gopd(length) and ownKeys",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "V8-side writes reach the boa original")) {
        const set_ok = client.setContent(PROBE_HTML);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const g = globalThis;" ++
            "  const a = [1, 2, 3];" ++
            "  const lenAfter = g.__mutate(a);" ++
            "  const localView = a.join(',');" ++
            "  const truncated = g.__truncate(a);" ++
            "  const after = a.join(',');" ++
            "  const del = g.__delLen(a);" ++
            "  return lenAfter === 4 && localView === '42,2,3,7' && truncated === 1 && after === '42' && del === false;" ++
            "})()",
        );
        checkCase(
            "e2e_bridge_array_lazy",
            *passed,
            *failed,
            "V8-side writes reach the boa original",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "live view + identity across crossings (I2/I3)")) {
        const set_ok = client.setContent(PROBE_HTML);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const g = globalThis;" ++
            "  const a = [1, 2, 3];" ++
            "  g.window.__keep = a;" ++
            "  a.push(4);" ++
            "  return g.__keepLen() === 4 && g.__is(a, a) === true && g.window.__keep === a;" ++
            "})()",
        );
        checkCase(
            "e2e_bridge_array_lazy",
            *passed,
            *failed,
            "live view + identity across crossings (I2/I3)",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "structuredClone materializes bridged arrays with snapshot semantics")) {
        const set_ok = client.setContent(PROBE_HTML);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const src = [1, { x: 2 }, [3]];" ++
            "  const c = globalThis.structuredClone(src);" ++
            "  const deep = JSON.stringify(c);" ++
            "  src[1].x = 99;" ++
            "  return deep === '[1,{\"x\":2},[3]]' && c[1].x === 2 && c !== src;" ++
            "})()",
        );
        checkCase(
            "e2e_bridge_array_lazy",
            *passed,
            *failed,
            "structuredClone materializes bridged arrays with snapshot semantics",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "array args to jsg natives materialize (File/Blob C++ IsArray)")) {
        const set_ok = client.setContent(PROBE_HTML);
        const ok = set_ok && client.evalTrue(
            "(async () => {" ++
            "  const file = new File(['hello ', 'world'], 'a.txt', { type: 'text/plain' });" ++
            "  const blob = new Blob(['bin']);" ++
            "  const text = await file.text();" ++
            "  const sliced = blob.slice(0, 1);" ++
            "  return file.name === 'a.txt'" ++
            "    && file.size === 11" ++
            "    && text === 'hello world'" ++
            "    && blob.size === 3" ++
            "    && (blob instanceof Blob) === true" ++
            "    && (sliced instanceof Blob) === true" ++
            "    && (file instanceof File) === true" ++
            "    && (file instanceof Blob) === true;" ++
            "})()",
        );
        checkCase(
            "e2e_bridge_array_lazy",
            *passed,
            *failed,
            "array args to jsg natives materialize (File/Blob C++ IsArray)",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "Blob shim preserves the native prototype's introspection surface")) {
        const set_ok = client.setContent(PROBE_HTML);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const keys = Reflect.ownKeys(Blob.prototype).map(String);" ++
            "  let newless = '';" ++
            "  try { Blob(['x']); } catch (e) { newless = e.constructor.name; }" ++
            "  return keys.includes('slice')" ++
            "    && keys.includes('size')" ++
            "    && Blob.prototype.constructor.name === 'Blob'" ++
            "    && Blob.name === 'Blob'" ++
            "    && Blob.length === 0" ++
            "    && newless === 'TypeError';" ++
            "})()",
        );
        checkCase(
            "e2e_bridge_array_lazy",
            *passed,
            *failed,
            "Blob shim preserves the native prototype's introspection surface",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "bridged builtins throw loudly instead of flattening silently")) {
        const set_ok = client.setContent(PROBE_HTML);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  try {" ++
            "    globalThis.structuredClone(new Map([['a', 1]]));" ++
            "    return false;" ++
            "  } catch (e) {" ++
            "    return e && e.name === 'DataCloneError';" ++
            "  }" ++
            "})()",
        );
        checkCase(
            "e2e_bridge_array_lazy",
            *passed,
            *failed,
            "bridged builtins throw loudly instead of flattening silently",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "clone preserves holes and non-index props on arrays, both realms")) {
        const set_ok = client.setContent(PROBE_HTML);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const v8 = globalThis.__cloneV8Holey();" ++
            "  const a = [1, , 3]; a.foo = 'bar';" ++
            "  const c = globalThis.structuredClone(a);" ++
            "  return v8.hole === true && v8.foo === 'bar' && v8.len === 3" ++
            "    && !(1 in c) && c.foo === 'bar' && c.length === 3;" ++
            "})()",
        );
        checkCase(
            "e2e_bridge_array_lazy",
            *passed,
            *failed,
            "clone preserves holes and non-index props on arrays, both realms",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "structuredClone still throws DataCloneError on functions")) {
        const set_ok = client.setContent(PROBE_HTML);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  try {" ++
            "    globalThis.structuredClone({ f: function () {} });" ++
            "    return false;" ++
            "  } catch (e) {" ++
            "    return e && e.name === 'DataCloneError';" ++
            "  }" ++
            "})()",
        );
        checkCase(
            "e2e_bridge_array_lazy",
            *passed,
            *failed,
            "structuredClone still throws DataCloneError on functions",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "cyclic arrays cross without crashing and clone preserves the cycle")) {
        const set_ok = client.setContent(PROBE_HTML);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const a = [1];" ++
            "  a.push(a);" ++
            "  globalThis.window.__cyc = a;" ++
            "  const len = globalThis.__len(a);" ++
            "  const c = globalThis.structuredClone(a);" ++
            "  return len === 2 && c[1] === c;" ++
            "})()",
        );
        checkCase(
            "e2e_bridge_array_lazy",
            *passed,
            *failed,
            "cyclic arrays cross without crashing and clone preserves the cycle",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "MessageChannel delivers an unmutated snapshot of a bridged array")) {
        const set_ok = client.setContent(PROBE_HTML);
        const ok = set_ok && client.evalTrue(
            "(async () => {" ++
            "  const r = await new Promise((resolve) => {" ++
            "    const mc = new globalThis.MessageChannel();" ++
            "    const msg = [1, { x: 2 }];" ++
            "    mc.port1.onmessage = (ev) => resolve({ data: JSON.stringify(ev.data), snap: ev.data[1].x });" ++
            "    mc.port2.postMessage(msg);" ++
            "    msg[1].x = 99;" ++
            "  });" ++
            "  return r.data === '[1,{\"x\":2}]' && r.snap === 2;" ++
            "})()",
        );
        checkCase(
            "e2e_bridge_array_lazy",
            *passed,
            *failed,
            "MessageChannel delivers an unmutated snapshot of a bridged array",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "pushState state deep-equals (pins today's by-reference storage)")) {
        const set_ok = client.setContent(PROBE_HTML);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const h = globalThis.history;" ++
            "  const st = { a: [1, 2] };" ++
            "  h.pushState(st, '', '#lazy');" ++
            "  return JSON.stringify(h.state) === '{\"a\":[1,2]}' && h.state === st;" ++
            "})()",
        );
        checkCase(
            "e2e_bridge_array_lazy",
            *passed,
            *failed,
            "pushState state deep-equals (pins today's by-reference storage)",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "pin economy: big array crossing is O(1), elements pin lazily")) {
        const set_ok = client.setContent(PROBE_HTML);
        let ok = false;
        if (set_ok) {
            const warm_ok = client.evalContains("(() => { globalThis.window.__warm = [{ i: 0 }]; return true; })()", "\"value\":true");
            const before = queryBridgeMints(*client, alloc);
            const cross_ok = warm_ok && before.ok && client.evalContains(
                "(() => { const arr = []; for (let i = 0; i < 5000; i++) arr.push({ i }); globalThis.window.__big = arr; return true; })()",
                "\"value\":true",
            );
            const after_cross = queryBridgeMints(*client, alloc);
            if (cross_ok && after_cross.ok && (after_cross.mints - before.mints) < 100) {
                const read_ok = client.evalTrue("(() => globalThis.__read3() === '0,1,2')()");
                const after_read = queryBridgeMints(*client, alloc);
                if (read_ok && after_read.ok) {
                    const delta = after_read.mints - after_cross.mints;
                    ok = delta >= 3 && delta < 50;
                }
            }
        }
        checkCase(
            "e2e_bridge_array_lazy",
            *passed,
            *failed,
            "pin economy: big array crossing is O(1), elements pin lazily",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a dropped V8-held array releases its pins under GC pressure")) {
        const set_ok = client.setContent(PROBE_HTML);
        let ok = false;
        if (set_ok) {
            const prep_ok = client.evalTrue(
                "(() => {" ++
                "  const arr = [];" ++
                "  for (let i = 0; i < 50; i++) arr.push({ i });" ++
                "  globalThis.window.__big = arr;" ++
                "  globalThis.__read3();" ++
                "  return true;" ++
                "})()",
            );
            const before = queryBridgeMints(*client, alloc);
            const drop_ok = prep_ok && before.ok && client.evalTrue("(() => { globalThis.__dropBig(); return true; })()");
            if (drop_ok) {
                let round: u32 = 0;
                let released: u64 = 0;
                while (round < 40 && released == 0) : (round += 1) {
                    * = client.evalTrue("(() => { globalThis.__pressure(); return true; })()");
                    const now = queryBridgeMints(*client, alloc);
                    if (now.ok && now.released_boa > before.released_boa) {
                        released = now.released_boa - before.released_boa;
                    }
                }
                ok = released > 0;
            }
        }
        checkCase(
            "e2e_bridge_array_lazy",
            *passed,
            *failed,
            "a dropped V8-held array releases its pins under GC pressure",
            ok,
        );
    }

    std.debug.print("[e2e_bridge_array_lazy] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
