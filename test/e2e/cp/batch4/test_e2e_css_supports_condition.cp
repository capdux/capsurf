import { CdpClient, checkCase, shouldRunCase } from "./batch4_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_css_supports_condition] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: CSS.supports evaluates the full supports-condition grammar
    if (shouldRunCase(case_filter, "css-supports-condition-grammar")) {
        let ok1 = false;
        if (client.setContent("<div></div>")) {
            ok1 = client.evalTrue(
                "(() => {" ++
                "  const S = (x) => CSS.supports(x);" ++
                "  return S('(display: grid) and (display: flex)') === true" ++
                "    && S('(display: grid) or (display: bogus)') === true" ++
                "    && S('not (display: bogus)') === true" ++
                "    && S('((display: grid) and ((display: flex) or (display: block)))') === true" ++
                "    && S('(display: grid) and (display: flex) or (display: block)') === false" ++
                "    && S('not random-function(foo)') === false" ++
                "    && S('(display: grid) or random-function(foo)') === true" ++
                "    && S('(display: grid) and random-function(foo)') === false" ++
                "    && S('selector(:has(a))') === true" ++
                "    && S('selector(!!)') === false" ++
                "    && S('(--x: 1)') === true" ++
                "    && S('(background: url(http://a/b.png))') === true;" ++
                "})()",
            );
        }
        checkCase(
            "e2e_css_supports_condition",
            *passed,
            *failed,
            "css-supports-condition-grammar",
            ok1,
        );
    }

    // Case 2: CSSStyleDeclaration exposes every property CSS.supports accepts
    if (shouldRunCase(case_filter, "css-style-declaration-exposes-supported-properties")) {
        let ok2 = false;
        if (client.setContent("<div></div>")) {
            ok2 = client.evalTrue(
                "(() => {" ++
                "  const style = document.createElement('div').style;" ++
                "  const checks = [" ++
                "    ['color', 'color']," ++
                "    ['background-color', 'backgroundColor']," ++
                "    ['-webkit-transform', 'webkitTransform']," ++
                "    ['-moz-animation', 'MozAnimation']" ++
                "  ];" ++
                "  style.setProperty('--declared', 'yes');" ++
                "  for (const [prop, attr] of checks) {" ++
                "    const sup = CSS.supports(prop, 'inherit');" ++
                "    if ((prop in style) !== sup) return false;" ++
                "    if ((attr in style) !== sup) return false;" ++
                "  }" ++
                "  if ('mozAnimation' in style) return false;" ++
                "  if ('webkit-transform' in style) return false;" ++
                "  if ('notAProperty' in style) return false;" ++
                "  if ('--missing' in style) return false;" ++
                "  if ('--declared' in style) return false;" ++
                "  const members = ['cssText', 'length', 'setProperty', 'getPropertyValue', 'removeProperty', 'item']" ++
                "    .every((m) => m in style) && (Symbol.iterator in style);" ++
                "  return members === true;" ++
                "})()",
            );
        }
        checkCase(
            "e2e_css_supports_condition",
            *passed,
            *failed,
            "css-style-declaration-exposes-supported-properties",
            ok2,
        );
    }

    std.debug.print(
        "[e2e_css_supports_condition] SUMMARY: {d}/{d} passed\n",
        .{ passed, passed + failed },
    );
    return failed == 0;
}
