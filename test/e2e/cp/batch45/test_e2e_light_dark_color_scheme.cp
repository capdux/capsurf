import { CdpClient, checkCase, shouldRunCase } from "./batch45_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_light_dark_color_scheme] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "light-dark() resolves against the used color-scheme")) {
        let ok = client.gotoDomContentLoaded("https://ks.invalid/__fixtures/events.html", 30000);
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const style = document.createElement('style');" ++
                "  style.textContent = `" ++
                "    .ld { background-color: light-dark(rgb(1,2,3), rgb(9,8,7)); }" ++
                "    #cs-dark { color-scheme: dark; }" ++
                "    #cs-light { color-scheme: light; }" ++
                "    #cs-normal { color-scheme: normal; }" ++
                "    #cs-host { color-scheme: dark; }" ++
                "    [data-theme=\"dark\"] #cs-themed { color-scheme: dark; }" ++
                "  `;" ++
                "  document.head.appendChild(style);" ++
                "  const host = document.createElement('div');" ++
                "  host.id = 'cs-host';" ++
                "  document.body.appendChild(host);" ++
                "  for (const [id, parent] of [" ++
                "    ['cs-dark', document.body]," ++
                "    ['cs-light', document.body]," ++
                "    ['cs-normal', document.body]," ++
                "    ['cs-inherited', host]," ++
                "    ['cs-themed', document.body]," ++
                "  ]) {" ++
                "    const d = document.createElement('div');" ++
                "    d.id = id;" ++
                "    d.className = 'ld';" ++
                "    parent.appendChild(d);" ++
                "  }" ++
                "  const bg = (id) => getComputedStyle(document.getElementById(id)).backgroundColor;" ++
                "  const LIGHT = 'rgb(1, 2, 3)';" ++
                "  const DARK = 'rgb(9, 8, 7)';" ++
                "  if (!(bg('cs-dark') === DARK && bg('cs-light') === LIGHT && bg('cs-normal') === LIGHT && bg('cs-inherited') === DARK && bg('cs-themed') === LIGHT)) return false;" ++
                "  document.documentElement.setAttribute('data-theme', 'dark');" ++
                "  if (bg('cs-themed') !== DARK) return false;" ++
                "  document.documentElement.removeAttribute('data-theme');" ++
                "  return bg('cs-themed') === LIGHT;" ++
                "})()",
            );
        }
        checkCase(
            "e2e_light_dark_color_scheme",
            *passed,
            *failed,
            "light-dark() resolves against the used color-scheme",
            ok,
        );
    }

    std.debug.print("[e2e_light_dark_color_scheme] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
