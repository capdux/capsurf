import { CdpClient, checkCase, shouldRunCase } from "./batch9_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_domexception_binding_shape] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: DOMException has the WebIDL binding shape
    if (shouldRunCase(case_filter, "domexception-has-webidl-binding-shape")) {
        const set_ok = client.setContent(
            "<script>" ++
            "  const proto = DOMException.prototype;" ++
            "  const e = new DOMException('msg', 'InvalidCharacterError');" ++
            "  const msgDesc = Object.getOwnPropertyDescriptor(proto, 'message');" ++
            "  const ctorDesc = Object.getOwnPropertyDescriptor(DOMException, 'INDEX_SIZE_ERR');" ++
            "  let brandThrows = false;" ++
            "  try { msgDesc.get.apply({}); } catch (err) { brandThrows = err instanceof TypeError; }" ++
            "  let protoToStringThrows = false;" ++
            "  try { proto.toString(); } catch { protoToStringThrows = true; }" ++
            "  document.title = JSON.stringify({" ++
            "    messageIsOwn: Object.prototype.hasOwnProperty.call(e, 'message')," ++
            "    getterOnProto: typeof msgDesc.get," ++
            "    brandThrows," ++
            "    protoToStringThrows," ++
            "    code: e.code," ++
            "    droppedNameCode: new DOMException('m', 'ValidationError').code," ++
            "    constantConfigurable: ctorDesc.configurable," ++
            "    toStringTag: Object.prototype.toString.call(e)," ++
            "    classSideProto: Object.getPrototypeOf(DOMException) === Function.prototype," ++
            "    isError: Error.isError(e)," ++
            "    toString: e.toString()" ++
            "  });" ++
            "</" ++ "script>",
        );
        const ok1 = set_ok && client.evalTrue(
            "(() => {" ++
            "  const r = JSON.parse(String(document.title));" ++
            "  return r.messageIsOwn === false" ++
            "    && r.getterOnProto === 'function'" ++
            "    && r.brandThrows === true" ++
            "    && r.protoToStringThrows === true" ++
            "    && r.code === 5" ++
            "    && r.droppedNameCode === 0" ++
            "    && r.constantConfigurable === false" ++
            "    && r.toStringTag === '[object DOMException]'" ++
            "    && r.classSideProto === true" ++
            "    && r.isError === true" ++
            "    && r.toString === 'InvalidCharacterError: msg';" ++
            "})()",
        );
        checkCase(
            "e2e_domexception_binding_shape",
            *passed,
            *failed,
            "domexception-has-webidl-binding-shape",
            ok1,
        );
    }

    // Case 2: runtime-thrown native DOMExceptions still pass instanceof
    if (shouldRunCase(case_filter, "runtime-thrown-native-domexceptions-pass-instanceof")) {
        const set_ok = client.setContent(
            "<script>" ++
            "  try {" ++
            "    structuredClone(Symbol('x'));" ++
            "    document.title = JSON.stringify({ threw: false });" ++
            "  } catch (err) {" ++
            "    document.title = JSON.stringify({" ++
            "      threw: true," ++
            "      isDOMException: err instanceof DOMException," ++
            "      name: err.name" ++
            "    });" ++
            "  }" ++
            "</" ++ "script>",
        );
        const ok2 = set_ok && client.evalTrue(
            "(() => {" ++
            "  const r = JSON.parse(String(document.title));" ++
            "  return r.threw === true && r.isDOMException === true && r.name === 'DataCloneError';" ++
            "})()",
        );
        checkCase(
            "e2e_domexception_binding_shape",
            *passed,
            *failed,
            "runtime-thrown-native-domexceptions-pass-instanceof",
            ok2,
        );
    }

    std.debug.print(
        "[e2e_domexception_binding_shape] SUMMARY: {d}/{d} passed\n",
        .{ passed, passed + failed },
    );
    return failed == 0;
}
