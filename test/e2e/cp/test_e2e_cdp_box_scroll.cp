import { chromium, Browser, BrowserContext, BrowserContextOptions, Page, LaunchOptions, CDPSession } from "playwright";
import { evalTrue, checkCase } from "./e2e_helpers";

fn extractIntField(json: []const u8, key: []const u8): i64 {
    let pat_buf: [64]u8 = undefined;
    const pat = std.fmt.bufPrint(&pat_buf, "\"{s}\":", .{key}) catch return -1;
    const pos = std.mem.indexOf(u8, json, pat) orelse return -1;
    let rest = json[(pos + pat.len)..];
    while (rest.len > 0 && rest[0] == ' ') : (rest = rest[1..]) {}
    let end: usize = 0;
    while (end < rest.len && (rest[end] == '-' || (rest[end] >= '0' && rest[end] <= '9'))) : (end += 1) {}
    if (end == 0) return -1;
    return std.fmt.parseInt(i64, rest[0..end], 10) catch -1;
}

pub fn runSuite(port: u16, dir: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[e2e_cdp_box_scroll] launch error: {any}\n", .{e});
        return false;
    };
    defer browser.deinit();
    defer browser.close();

    const ctx: *BrowserContext = browser.newContext(BrowserContextOptions{}) catch return false;
    const page: *Page = ctx.newPage() catch return false;
    let cdp: CDPSession = ctx.newCDPSession(page) catch return false;

    // Case 1: DOM.getBoxModel returns width/height for visible box, errors on display:none
    let ok1: bool = false;
    const html1 = "<div id='blocky' style='width:120px;height:40px'>hi</div><div id='hidden' style='display:none'>no</div>";
    let s1 = true;
    page.setContent(html1) catch {
        s1 = false;
    };
    if (s1) {
        * = cdp.send("DOM.enable", "{}") catch "";
        const doc_res = cdp.send("DOM.getDocument", "{\"depth\":-1}") catch "";
        const root_id = extractIntField(doc_res, "nodeId");
        if (root_id > 0) {
            let q_buf: [128]u8 = undefined;
            const q_blocky = std.fmt.bufPrint(&q_buf, "{{\"nodeId\":{d},\"selector\":\"#blocky\"}}", .{root_id}) catch "";
            const blocky_res = cdp.send("DOM.querySelector", q_blocky) catch "";
            const blocky_id = extractIntField(blocky_res, "nodeId");

            const q_hidden = std.fmt.bufPrint(&q_buf, "{{\"nodeId\":{d},\"selector\":\"#hidden\"}}", .{root_id}) catch "";
            const hidden_res = cdp.send("DOM.querySelector", q_hidden) catch "";
            const hidden_id = extractIntField(hidden_res, "nodeId");

            if (blocky_id > 0 && hidden_id > 0) {
                const b_params = std.fmt.bufPrint(&q_buf, "{{\"nodeId\":{d}}}", .{blocky_id}) catch "";
                const box_res = cdp.send("DOM.getBoxModel", b_params) catch "";
                const w = extractIntField(box_res, "width");
                const h = extractIntField(box_res, "height");

                const h_params = std.fmt.bufPrint(&q_buf, "{{\"nodeId\":{d}}}", .{hidden_id}) catch "";
                const h_res = cdp.send("DOM.getBoxModel", h_params) catch "";
                const hidden_errored = h_res.len == 0 || std.mem.indexOf(u8, h_res, "error") != null;
                ok1 = w == 120 && h == 40 && hidden_errored;
            }
        }
    }
    checkCase("e2e_cdp_box_scroll", *passed, *failed, "dom-getBoxModel-visible-vs-hidden", ok1);

    // Case 2: DOM.scrollIntoViewIfNeeded scrolls off-screen node into viewport and rejects invalid nodeId
    let ok2: bool = false;
    const html2 = "<button id='top'>Top</button><div style='height:3000px'></div><button id='far'>Far</button><div style='height:3000px'></div>";
    let s2 = true;
    page.setContent(html2) catch {
        s2 = false;
    };
    if (s2) {
        const doc_res2 = cdp.send("DOM.getDocument", "{\"depth\":-1}") catch "";
        const root_id2 = extractIntField(doc_res2, "nodeId");
        if (root_id2 > 0) {
            let q_buf2: [128]u8 = undefined;
            const q_top = std.fmt.bufPrint(&q_buf2, "{{\"nodeId\":{d},\"selector\":\"#top\"}}", .{root_id2}) catch "";
            const top_id = extractIntField(cdp.send("DOM.querySelector", q_top) catch "", "nodeId");
            const q_far = std.fmt.bufPrint(&q_buf2, "{{\"nodeId\":{d},\"selector\":\"#far\"}}", .{root_id2}) catch "";
            const far_id = extractIntField(cdp.send("DOM.querySelector", q_far) catch "", "nodeId");

            if (top_id > 0 && far_id > 0) {
                const p_top = std.fmt.bufPrint(&q_buf2, "{{\"nodeId\":{d}}}", .{top_id}) catch "";
                * = cdp.send("DOM.scrollIntoViewIfNeeded", p_top) catch "";
                const stay_zero = evalTrue(page, "window.scrollY === 0");

                const p_far = std.fmt.bufPrint(&q_buf2, "{{\"nodeId\":{d}}}", .{far_id}) catch "";
                * = cdp.send("DOM.scrollIntoViewIfNeeded", p_far) catch "";
                const scrolled_into_view = evalTrue(
                    page,
                    "(() => { const r = document.getElementById('far').getBoundingClientRect(); return window.scrollY > 0 && r.top >= 0 && r.bottom <= window.innerHeight; })()",
                );

                const bad_res = cdp.send("DOM.scrollIntoViewIfNeeded", "{\"nodeId\":987654}") catch "";
                const bad_rejected = bad_res.len == 0 || std.mem.indexOf(u8, bad_res, "error") != null;
                ok2 = stay_zero && scrolled_into_view && bad_rejected;
            }
        }
    }
    checkCase("e2e_cdp_box_scroll", *passed, *failed, "dom-scrollIntoViewIfNeeded-and-invalid-nodeId", ok2);

    std.debug.print("[e2e_cdp_box_scroll] SUMMARY: {d}/{d} passed\n", .{ passed, passed + failed });
    return failed == 0;
}
