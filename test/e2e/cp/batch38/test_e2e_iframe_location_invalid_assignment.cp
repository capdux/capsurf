import { CdpClient, checkCase, shouldRunCase } from "./batch38_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_iframe_location_invalid_assignment] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "iframe location assignment throws SyntaxError without replacing its facade")) {
        const set_ok = client.setContent("<iframe id=frame></iframe>");
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const contentWindow = document.querySelector('#frame').contentWindow;" ++
            "  const previousLocation = contentWindow.location;" ++
            "  const FrameDOMException = contentWindow.DOMException;" ++
            "  let result;" ++
            "  try {" ++
            "    contentWindow.location = 'http://example.com:80:';" ++
            "    result = { threw: false, sameLocation: contentWindow.location === previousLocation };" ++
            "  } catch (error) {" ++
            "    result = {" ++
            "      threw: true," ++
            "      name: error.name," ++
            "      code: error.code," ++
            "      isFrameDOMException: error instanceof FrameDOMException," ++
            "      constructorMatches: error.constructor === FrameDOMException," ++
            "      sameLocation: contentWindow.location === previousLocation," ++
            "    };" ++
            "  }" ++
            "  return JSON.stringify(result) === JSON.stringify({" ++
            "    threw: true," ++
            "    name: 'SyntaxError'," ++
            "    code: 12," ++
            "    isFrameDOMException: true," ++
            "    constructorMatches: true," ++
            "    sameLocation: true," ++
            "  });" ++
            "})()",
        );
        checkCase(
            "e2e_iframe_location_invalid_assignment",
            *passed,
            *failed,
            "iframe location assignment throws SyntaxError without replacing its facade",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "iframe location href preserves string conversion errors")) {
        const set_ok = client.setContent("<iframe id=frame></iframe>");
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const location = document.querySelector('#frame').contentWindow.location;" ++
            "  try {" ++
            "    Reflect.set(location, 'href', Symbol());" ++
            "    return false;" ++
            "  } catch (error) {" ++
            "    return error.name === 'TypeError';" ++
            "  }" ++
            "})()",
        );
        checkCase(
            "e2e_iframe_location_invalid_assignment",
            *passed,
            *failed,
            "iframe location href preserves string conversion errors",
            ok,
        );
    }

    std.debug.print("[e2e_iframe_location_invalid_assignment] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
