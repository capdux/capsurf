import { CdpClient, checkCase, shouldRunCase } from "./batch93_helpers";

const INSTALL_SPY_JS: []const u8 =
    "(() => {" ++
    "  const node = document.querySelector('#i');" ++
    "  const w = globalThis;" ++
    "  w.__ks_spy = { setterCalls: 0, inputEvents: 0 };" ++
    "  Object.defineProperty(node, 'value', {" ++
    "    configurable: true," ++
    "    get() { return '(spied)'; }," ++
    "    set() { w.__ks_spy.setterCalls++; }" ++
    "  });" ++
    "  if (!w.__ks_spyBound) {" ++
    "    w.__ks_spyBound = true;" ++
    "    node.addEventListener('input', () => { w.__ks_spy.inputEvents++; });" ++
    "  }" ++
    "  node.focus();" ++
    "  return true;" ++
    "})()";

fn checkRealValue(client: *CdpClient, expected_value: []const u8): bool {
    let expr_buf: [512]u8 = undefined;
    const expr = std.fmt.bufPrint(
        &expr_buf,
        "(() => {{" ++
        "  const node = document.querySelector('#i');" ++
        "  const w = globalThis;" ++
        "  const spy = {{ setterCalls: w.__ks_spy.setterCalls, inputEvents: w.__ks_spy.inputEvents }};" ++
        "  delete node.value;" ++
        "  return node.value === '{s}' && spy.setterCalls === 0 && spy.inputEvents === 1;" ++
        "}})()",
        .{expected_value},
    ) catch return false;
    return client.evalTrue(expr);
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_typed_input_value_tracker] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "typed input bypasses a framework value descriptor")) {
        let ok = client.gotoDomContentLoaded("https://ks.invalid/__fixtures/keyboard.html", 15000);

        if (ok) {
            ok = client.evalTrue(INSTALL_SPY_JS);
        }
        if (ok) {
            const kd = client.send("Input.dispatchKeyEvent", "{\"type\":\"keyDown\",\"key\":\"a\",\"text\":\"a\"}") catch "";
            defer if (kd.len > 0) alloc.free(kd);
            const ku = client.send("Input.dispatchKeyEvent", "{\"type\":\"keyUp\",\"key\":\"a\"}") catch "";
            defer if (ku.len > 0) alloc.free(ku);
            ok = kd.len > 0 && std.mem.indexOf(u8, kd, "\"error\"") == null &&
                ku.len > 0 && std.mem.indexOf(u8, ku, "\"error\"") == null &&
                checkRealValue(*client, "a");
        }

        if (ok) {
            ok = client.evalTrue(INSTALL_SPY_JS);
        }
        if (ok) {
            const ins = client.send("Input.insertText", "{\"text\":\"bc\"}") catch "";
            defer if (ins.len > 0) alloc.free(ins);
            ok = ins.len > 0 && std.mem.indexOf(u8, ins, "\"error\"") == null &&
                checkRealValue(*client, "abc");
        }

        if (ok) {
            ok = client.evalTrue(INSTALL_SPY_JS);
        }
        if (ok) {
            const bs = client.send("Input.dispatchKeyEvent", "{\"type\":\"keyDown\",\"key\":\"Backspace\"}") catch "";
            defer if (bs.len > 0) alloc.free(bs);
            ok = bs.len > 0 && std.mem.indexOf(u8, bs, "\"error\"") == null &&
                checkRealValue(*client, "ab");
        }

        checkCase(
            "e2e_typed_input_value_tracker",
            *passed,
            *failed,
            "typed input bypasses a framework value descriptor",
            ok,
        );
    }

    std.debug.print("[e2e_typed_input_value_tracker] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
