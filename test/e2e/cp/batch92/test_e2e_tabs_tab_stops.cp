import { CdpClient, checkCase, shouldRunCase } from "./batch92_helpers";

const URL_TABS_INDENT =
    "data:text/html,<!doctype%20html><html><body%20style%3D%22margin%3A0%3Bfont%3A16px%2F24px%20ui-monospace%2Cmonospace%22>%0A" ++
    "<pre%20style%3D%22margin%3A0%3Bpadding%3A0%22%20id%3D%22pre%22><span%20id%3D%22l1%22>%09%09<%2Fspan><span%20id%3D%22t1%22>X<%2Fspan>%0A" ++
    "<span%20id%3D%22l2%22>%20%20%20%20%20%20%20%20%20%20%20%20%20%20%20%20<%2Fspan><span%20id%3D%22t2%22>Y<%2Fspan>%0A" ++
    "<%2Fpre><%2Fbody><%2Fhtml>";

const URL_PROPORTIONAL =
    "data:text/html,<!doctype%20html><html><body%20style%3D%22margin%3A0%22><pre%20style%3D%22margin%3A0%3Bfont%3A16px%2F24px%20sans-serif%22><span>iiiiiiii%09<%2Fspan><span%20id%3D%22near%22>X<%2Fspan>%0A" ++
    "<span>%20%20%20%20%20%20%20%20%20%20%20%20%20%20%20%20<%2Fspan><span%20id%3D%22control%22>Y<%2Fspan><%2Fpre><%2Fbody><%2Fhtml>";

const URL_SHRINK =
    "data:text/html,<!doctype%20html><html><body%20style%3D%22margin%3A0%3Bfont%3A16px%2F24px%20ui-monospace%2Cmonospace%22>%0A" ++
    "<div%20id%3D%22tabbox%22%20style%3D%22display%3Ainline-block%22><pre%20style%3D%22margin%3A0%3Bpadding%3A0%22>%09<span%20id%3D%22tabtext%22>X<%2Fspan><%2Fpre><%2Fdiv>%0A" ++
    "<div%20id%3D%22spacebox%22%20style%3D%22display%3Ainline-block%22><pre%20style%3D%22margin%3A0%3Bpadding%3A0%22>%20%20%20%20%20%20%20%20<span%20id%3D%22spacetext%22>X<%2Fspan><%2Fpre><%2Fdiv>%0A" ++
    "<%2Fbody><%2Fhtml>";

const URL_WRAP =
    "data:text/html,<!doctype%20html><html><body%20style%3D%22margin%3A0%3Bfont%3A16px%2F24px%20ui-monospace%2Cmonospace%22>%0A" ++
    "<div%20id%3D%22box%22%20style%3D%22width%3A200px%22><pre%20id%3D%22pre%22%20style%3D%22margin%3A0%3Bpadding%3A0%3Bwhite-space%3Apre-wrap%22>%09<span%20id%3D%22w1%22>alpha<%2Fspan>%20<span%20id%3D%22w2%22>beta<%2Fspan>%20<span%20id%3D%22w3%22>gamma<%2Fspan><%2Fpre><%2Fdiv>%0A" ++
    "<%2Fbody><%2Fhtml>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_tabs_tab_stops] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "tabs-advance-to-tab-stops-matching-8-space-indentation")) {
        const nav_ok = client.gotoLoad(URL_TABS_INDENT, 15000);
        const ok = nav_ok && client.evalTrue(
            "(() => {" ++
            "  const g = (id) => { const b = document.getElementById(id).getBoundingClientRect(); return { x: Math.round(b.x * 100) / 100, w: Math.round(b.width * 100) / 100 }; };" ++
            "  const r = { l1: g('l1'), t1: g('t1'), l2: g('l2'), t2: g('t2') };" ++
            "  return Math.abs(r.t1.x - r.t2.x) < 0.6 && r.t1.x > 100 && r.l1.w > 120;" ++
            "})()",
        );
        checkCase(
            "e2e_tabs_tab_stops",
            *passed,
            *failed,
            "tabs-advance-to-tab-stops-matching-8-space-indentation",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a-proportional-tab-near-a-stop-advances-to-the-following-stop")) {
        const nav_ok = client.gotoLoad(URL_PROPORTIONAL, 15000);
        const ok = nav_ok && client.evalTrue(
            "(() => {" ++
            "  const near = document.getElementById('near').getBoundingClientRect().x;" ++
            "  const control = document.getElementById('control').getBoundingClientRect().x;" ++
            "  return Math.abs(near - control) < 0.6;" ++
            "})()",
        );
        checkCase(
            "e2e_tabs_tab_stops",
            *passed,
            *failed,
            "a-proportional-tab-near-a-stop-advances-to-the-following-stop",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "shrink-to-fit-width-contains-the-text-after-a-tab")) {
        const nav_ok = client.gotoLoad(URL_SHRINK, 15000);
        const ok = nav_ok && client.evalTrue(
            "(() => {" ++
            "  const g = (id) => { const b = document.getElementById(id).getBoundingClientRect(); return { x: Math.round(b.x * 100) / 100, w: Math.round(b.width * 100) / 100 }; };" ++
            "  const r = { tabbox: g('tabbox'), tabtext: g('tabtext'), spacebox: g('spacebox') };" ++
            "  return (r.tabtext.x - r.tabbox.x) > 50" ++
            "    && (r.tabtext.x + r.tabtext.w) <= (r.tabbox.x + r.tabbox.w + 0.5)" ++
            "    && Math.abs(r.tabbox.w - r.spacebox.w) < 1;" ++
            "})()",
        );
        checkCase(
            "e2e_tabs_tab_stops",
            *passed,
            *failed,
            "shrink-to-fit-width-contains-the-text-after-a-tab",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "constrained-pre-wrap-keeps-words-inside-the-box-after-a-tab")) {
        const nav_ok = client.gotoLoad(URL_WRAP, 15000);
        const ok = nav_ok && client.evalTrue(
            "(() => {" ++
            "  const g = (id) => { const b = document.getElementById(id).getBoundingClientRect(); return { x: Math.round(b.x * 100) / 100, right: Math.round(b.right * 100) / 100 }; };" ++
            "  const r = { box: g('box'), w1: g('w1'), w2: g('w2'), w3: g('w3') };" ++
            "  return r.w1.right <= r.box.right + 0.5" ++
            "    && r.w2.right <= r.box.right + 0.5" ++
            "    && r.w3.right <= r.box.right + 0.5" ++
            "    && (r.w1.x - r.box.x) > 50;" ++
            "})()",
        );
        checkCase(
            "e2e_tabs_tab_stops",
            *passed,
            *failed,
            "constrained-pre-wrap-keeps-words-inside-the-box-after-a-tab",
            ok,
        );
    }

    std.debug.print("[e2e_tabs_tab_stops] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
