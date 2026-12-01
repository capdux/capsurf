import { CdpClient, checkCase, shouldRunCase } from "./batch40_helpers";

const HTML: []const u8 =
    "<!doctype html>" ++
    "<meta charset=\"utf-8\">" ++
    "<div id=\"host\"></div>" ++
    "<script>" ++
    "  const host = document.getElementById('host');" ++
    "  const sr = host.attachShadow({ mode: 'open' });" ++
    "  const style = document.createElement('style');" ++
    "  style.textContent = '.card{height:40px;margin:4px}';" ++
    "  sr.appendChild(style);" ++
    "  const nested = document.createElement('div');" ++
    "  sr.appendChild(nested);" ++
    "  const mk = (i) => { const d = document.createElement('div'); d.className = 'card'; d.textContent = 'card ' + i; return d; };" ++
    "  window.insertShadow = (n) => { for (let i = 0; i < n; i++) sr.appendChild(mk(i)); };" ++
    "  window.insertNested = (n) => { for (let i = 0; i < n; i++) nested.appendChild(mk(i)); };" ++
    "  window.cardHeights = (root) => {" ++
    "    const el = root === 'nested' ? nested : sr;" ++
    "    return [...el.querySelectorAll('.card')].map((c) => Math.round(c.getBoundingClientRect().height));" ++
    "  };" ++
    "</script>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_incremental_shadow_insert] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const case_name = "rows inserted into a shadow tree after first paint get boxes";
    if (shouldRunCase(case_filter, case_name)) {
        const set_ok = client.setContent(HTML);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  document.getElementById('host').getBoundingClientRect();" ++
            "  window.insertShadow(5);" ++
            "  const shadow = window.cardHeights('shadow');" ++
            "  if (JSON.stringify(shadow) !== '[40,40,40,40,40]') return false;" ++
            "  window.insertNested(5);" ++
            "  const nested = window.cardHeights('nested');" ++
            "  return JSON.stringify(nested) === '[40,40,40,40,40]';" ++
            "})()",
        );
        checkCase("e2e_incremental_shadow_insert", *passed, *failed, case_name, ok);
    }

    std.debug.print("[e2e_incremental_shadow_insert] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
