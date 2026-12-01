import { CdpClient, checkCase, shouldRunCase, nowMs, sleepMs } from "./batch86_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_pseudo_text_font_arrival] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "element-before-text-reshapes-when-webfont-arrives")) {
        let url_buf: [256]u8 = undefined;
        const url = std.fmt.bufPrint(
            &url_buf,
            "https://ks.invalid/__fixtures/font-defer.html?probe=pseudo-{d}&ms=1500",
            .{nowMs()},
        ) catch "https://ks.invalid/__fixtures/font-defer.html?probe=pseudo-1&ms=1500";

        let ok = client.gotoDomContentLoaded(url, 15000);
        if (ok) {
            const inject_expr =
                "(() => {" ++
                "  const markup = '<style>.ic { font-family: KsDeferMono; font-size: 24px; } .ic::before { content: \"WiWi\"; }</style>' +" ++
                "    '<i id=\"block\" class=\"ic\" style=\"display:block;width:max-content\"></i>' +" ++
                "    '<i id=\"inline-block\" class=\"ic\" style=\"display:inline-block\"></i>' +" ++
                "    '<div style=\"display:flex\"><i id=\"flex-item\" class=\"ic\"></i></div>' +" ++
                "    '<button><i id=\"button\" class=\"ic\"></i></button>' +" ++
                "    '<span id=\"control\" style=\"display:inline-block;font:24px KsDeferMono\">WiWi</span>';" ++
                "  document.body.insertAdjacentHTML('beforeend', markup);" ++
                "  const control = document.getElementById('control');" ++
                "  if (!control) return false;" ++
                "  globalThis.__ks_fallback_w = control.getBoundingClientRect().width;" ++
                "  return typeof globalThis.__ks_fallback_w === 'number' && globalThis.__ks_fallback_w > 0;" ++
                "})()";

            ok = client.evalTrue(inject_expr);
        }

        if (ok) {
            let changed = false;
            const t0 = nowMs();
            while (!changed && (nowMs() - t0) < 15000) {
                if (client.evalTrue(
                    "(() => { const c = document.getElementById('control'); return !!c && c.getBoundingClientRect().width !== globalThis.__ks_fallback_w; })()",
                )) {
                    changed = true;
                    break;
                }
                sleepMs(100);
            }
            ok = changed;
        }

        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const fb = globalThis.__ks_fallback_w;" ++
                "  const width = (el) => Math.round(el.getBoundingClientRect().width * 10) / 10;" ++
                "  for (const id of ['block', 'inline-block', 'flex-item', 'button']) {" ++
                "    const el = document.getElementById(id);" ++
                "    if (!el) return false;" ++
                "    const fresh = el.cloneNode(true);" ++
                "    if (!(fresh instanceof Element)) return false;" ++
                "    fresh.removeAttribute('id');" ++
                "    el.after(fresh);" ++
                "    const shaped = width(el);" ++
                "    const fw = width(fresh);" ++
                "    if (shaped !== fw || fw === fb) return false;" ++
                "  }" ++
                "  return true;" ++
                "})()",
            );
        }

        checkCase(
            "e2e_pseudo_text_font_arrival",
            *passed,
            *failed,
            "element-before-text-reshapes-when-webfont-arrives",
            ok,
        );
    }

    std.debug.print("[e2e_pseudo_text_font_arrival] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
