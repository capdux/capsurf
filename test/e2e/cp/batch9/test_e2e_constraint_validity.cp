import { CdpClient, checkCase, shouldRunCase } from "./batch9_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_constraint_validity] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: disabled controls retain custom-error validity but skip checkValidity
    if (shouldRunCase(case_filter, "disabled-controls-retain-custom-error-validity-skip-checkValidity")) {
        const set_ok = client.setContent("<input id=\"custom\" disabled>");
        const ok1 = set_ok && client.evalTrue(
            "(() => {" ++
            "  const custom = document.querySelector('#custom');" ++
            "  custom.setCustomValidity('custom error');" ++
            "  return custom.willValidate === false" ++
            "    && custom.validity.customError === true" ++
            "    && custom.validity.valid === false" ++
            "    && custom.checkValidity() === true;" ++
            "})()",
        );
        checkCase(
            "e2e_constraint_validity",
            *passed,
            *failed,
            "disabled-controls-retain-custom-error-validity-skip-checkValidity",
            ok1,
        );
    }

    // Case 2: willValidate updates as a control enters and leaves a datalist ancestor
    if (shouldRunCase(case_filter, "willValidate-updates-across-datalist-ancestor")) {
        const set_ok = client.setContent(
            "<datalist id=\"list\"></datalist><div id=\"wrapper\"></div><input id=\"control\">",
        );
        const ok2 = set_ok && client.evalTrue(
            "(() => {" ++
            "  const control = document.querySelector('#control');" ++
            "  const list = document.querySelector('#list');" ++
            "  const wrapper = document.querySelector('#wrapper');" ++
            "  const result = [control.willValidate];" ++
            "  list.appendChild(control);" ++
            "  result.push(control.willValidate);" ++
            "  control.remove();" ++
            "  result.push(control.willValidate);" ++
            "  wrapper.appendChild(control);" ++
            "  list.appendChild(wrapper);" ++
            "  result.push(control.willValidate);" ++
            "  wrapper.remove();" ++
            "  result.push(control.willValidate);" ++
            "  return JSON.stringify(result) === '[true,false,true,false,true]';" ++
            "})()",
        );
        checkCase(
            "e2e_constraint_validity",
            *passed,
            *failed,
            "willValidate-updates-across-datalist-ancestor",
            ok2,
        );
    }

    std.debug.print(
        "[e2e_constraint_validity] SUMMARY: {d}/{d} passed\n",
        .{ passed, passed + failed },
    );
    return failed == 0;
}
