import { CdpClient, checkCase, shouldRunCase } from "./batch98_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_bridge_v8_defines_on_boa] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "v8-defines-a-boa-getter-onto-a-boa-object-as-webpacks-d-does")) {
        const set_ok = client.setContent(
            "<script>" ++
            "  window.__wpD = (e, d) => {" ++
            "    if (Array.isArray(d))" ++
            "      for (var a = 0; a < d.length; ) {" ++
            "        var b = d[a++], n = d[a++];" ++
            "        var c = n === 0 ? { enumerable: true, value: d[a++] } : { enumerable: true, get: n };" ++
            "        Object.prototype.hasOwnProperty.call(e, b) || Object.defineProperty(e, b, c);" ++
            "      }" ++
            "    else" ++
            "      for (var k in d)" ++
            "        Object.prototype.hasOwnProperty.call(d, k) &&" ++
            "          !Object.prototype.hasOwnProperty.call(e, k) &&" ++
            "          Object.defineProperty(e, k, { enumerable: true, get: d[k] });" ++
            "  };" ++
            "  window.__same = (a, b) => a === b;" ++
            "  window.__redefineEnumerable = (o, k) => {" ++
            "    Object.defineProperty(o, k, { enumerable: true });" ++
            "    return o[k];" ++
            "  };" ++
            "  window.__descFromV8 = (o, k) => {" ++
            "    const d = Object.getOwnPropertyDescriptor(o, k);" ++
            "    return [typeof d.get, d.get(), d.enumerable, d.configurable].join(\":\");" ++
            "  };" ++
            "</script>",
        );

        let eval_ok = false;
        if (set_ok) {
            const res = client.evaluate(
                "(() => {" ++
                "  const helper = (name) => {" ++
                "    const f = Reflect.get(globalThis, name);" ++
                "    if (typeof f !== \"function\") throw new Error(\"missing \" + name);" ++
                "    return (...args) => Reflect.apply(f, undefined, args);" ++
                "  };" ++
                "  const g = {" ++
                "    __wpD: helper(\"__wpD\")," ++
                "    __same: helper(\"__same\")," ++
                "    __descFromV8: helper(\"__descFromV8\")," ++
                "    __redefineEnumerable: helper(\"__redefineEnumerable\")," ++
                "  };" ++
                "  const attempt = (f) => {" ++
                "    try { return f(); } catch (e) { return \"threw: \" + (e instanceof Error ? e.message : String(e)); }" ++
                "  };" ++
                "  const fn = () => 1;" ++
                "  const objectForm = {};" ++
                "  const arrayForm = {};" ++
                "  const viaDefine = {};" ++
                "  const redefined = {};" ++
                "  const out = {" ++
                "    sameWrapper: g.__same(fn, fn)," ++
                "    objectForm: attempt(() => { g.__wpD(objectForm, { A: () => \"a\", B: () => \"b\" }); return \"\" + objectForm.A + objectForm.B; })," ++
                "    arrayForm: attempt(() => { g.__wpD(arrayForm, [\"V\", 0, 42, \"G\", () => \"g\"]); return \"\" + arrayForm.V + arrayForm.G; })," ++
                "    descFromV8: attempt(() => { g.__wpD(viaDefine, { K: () => \"got\" }); return g.__descFromV8(viaDefine, \"K\") + \" \" + g.__descFromV8(viaDefine, \"K\"); })," ++
                "    partialRedefine: attempt(() => { g.__wpD(redefined, { R: () => \"kept\" }); return g.__redefineEnumerable(redefined, \"R\"); })," ++
                "  };" ++
                "  return out.sameWrapper === true" ++
                "    && out.objectForm === \"ab\"" ++
                "    && out.arrayForm === \"42g\"" ++
                "    && out.descFromV8 === \"function:got:true:false function:got:true:false\"" ++
                "    && out.partialRedefine === \"kept\";" ++
                "})()",
            ) catch "";
            defer if (res.len > 0) alloc.free(res);
            eval_ok = std.mem.indexOf(u8, res, "\"value\":true") != null;
            if (!eval_ok) {
                std.debug.print("[e2e_bridge_v8_defines_on_boa] res={s}\n", .{res});
            }
        }

        checkCase(
            "e2e_bridge_v8_defines_on_boa",
            *passed,
            *failed,
            "v8-defines-a-boa-getter-onto-a-boa-object-as-webpacks-d-does",
            set_ok && eval_ok,
        );
    }

    std.debug.print("[e2e_bridge_v8_defines_on_boa] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
