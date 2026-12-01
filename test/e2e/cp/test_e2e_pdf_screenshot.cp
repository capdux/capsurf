import { chromium, Browser, BrowserContext, BrowserContextOptions, Page, LaunchOptions, GotoOptions, ScreenshotOptions, CDPSession } from "playwright";
import { checkCase } from "./e2e_helpers";

fn extractJsonDataField(json: []const u8): []const u8 {
    const key = "\"data\":\"";
    const start = std.mem.indexOf(u8, json, key) orelse return "";
    const rest = json[(start + key.len)..];
    const end = std.mem.indexOfScalar(u8, rest, '"') orelse return "";
    return rest[0..end];
}

fn countPdfPages(pdf_bytes: []const u8): u32 {
    let count: u32 = 0;
    let idx: usize = 0;
    while (idx < pdf_bytes.len) {
        const pos = std.mem.indexOfPos(u8, pdf_bytes, idx, "/Type") orelse break;
        let j = pos + "/Type".len;
        while (j < pdf_bytes.len && (pdf_bytes[j] == ' ' || pdf_bytes[j] == '\t' || pdf_bytes[j] == '\r' || pdf_bytes[j] == '\n')) : (j += 1) {}
        if (j + 5 <= pdf_bytes.len && std.mem.eql(u8, pdf_bytes[j..(j + 5)], "/Page")) {
            const next_ch: u8 = if (j + 5 < pdf_bytes.len) pdf_bytes[j + 5] else 0;
            if (next_ch != 's' && !(next_ch >= 'A' && next_ch <= 'Z') && !(next_ch >= 'a' && next_ch <= 'z') && !(next_ch >= '0' && next_ch <= '9') && next_ch != '_') {
                count += 1;
            }
        }
        idx = pos + 5;
    }
    return count;
}

fn pdfPageCountForRule(alloc: std.mem.Allocator, page: *Page, cdp: *CDPSession, page_rule: []const u8): u32 {
    let html_buf: [8192]u8 = undefined;
    let pos: usize = 0;
    const head = std.fmt.bufPrint(html_buf[pos..], "<!doctype html><html><head><style>{s} body{{margin:0;font:16px sans-serif}}</style></head><body>", .{page_rule}) catch return 0;
    pos += head.len;
    let i: u32 = 0;
    while (i < 40) : (i += 1) {
        const p = std.fmt.bufPrint(html_buf[pos..], "<p style=\"height:100px;margin:0\">block {d}</p>", .{i}) catch return 0;
        pos += p.len;
    }
    const tail = "</body></html>";
    if (pos + tail.len > html_buf.len) return 0;
    @memcpy(html_buf[pos..(pos + tail.len)], tail);
    pos += tail.len;
    const html = html_buf[0..pos];
    page.setContent(html) catch return 0;

    const reply = cdp.send("Page.printToPDF", "{\"paperWidth\":8.5,\"paperHeight\":11}") catch return 0;
    const b64 = extractJsonDataField(reply);
    if (b64.len == 0) return 0;

    const dec_len = std.base64.standard.Decoder.calcSizeForSlice(b64) catch return 0;
    const pdf_buf = alloc.alloc(u8, dec_len) catch return 0;
    defer alloc.free(pdf_buf);
    std.base64.standard.Decoder.decode(pdf_buf, b64) catch return 0;
    return countPdfPages(pdf_buf);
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
        std.debug.print("[e2e_pdf_screenshot] launch error: {any}\n", .{e});
        return false;
    };
    defer browser.deinit();
    defer browser.close();

    const ctx: *BrowserContext = browser.newContext(BrowserContextOptions{
        viewport_width: 200,
        viewport_height: 200,
    }) catch return false;
    const page: *Page = ctx.newPage() catch return false;
    let cdp: CDPSession = ctx.newCDPSession(page) catch return false;

    // Case 1: @page margins shrink content box and add pages (4 vs 7)
    const count_default = pdfPageCountForRule(alloc, page, *cdp, "");
    const count_margin = pdfPageCountForRule(alloc, page, *cdp, "@page { margin: 2in }");
    const ok1 = count_default == 4 && count_margin == 7;
    if (!ok1) {
        std.debug.print("[e2e_pdf_screenshot] pdf counts: default={d}, margin2in={d} (expected 4, 7)\n", .{ count_default, count_margin });
    }
    checkCase("e2e_pdf_screenshot", *passed, *failed, "pdf-page-margins-4-vs-7", ok1);

    // Case 2: screenshot returns valid PNG bytes
    let ok2: bool = false;
    let g2 = true;
    * = page.goto("data:text/html,<style>body{margin:0;background:%23ff0000}</style><div style='width:100px;height:100px;background:%23ff0000'></div>", GotoOptions{}) catch {
        g2 = false;
    };
    if (g2) {
        const b64 = page.screenshot(ScreenshotOptions{}) catch "";
        if (b64.len > 16) {
            const dec_len = std.base64.standard.Decoder.calcSizeForSlice(b64) catch 0;
            if (dec_len >= 8) {
                let alloc_ok = true;
                const png_buf = alloc.alloc(u8, dec_len) catch blk: {
                    alloc_ok = false;
                    break :blk undefined;
                };
                if (alloc_ok && png_buf.len >= 8) {
                    defer alloc.free(png_buf);
                    let dec_ok = true;
                    std.base64.standard.Decoder.decode(png_buf, b64) catch {
                        dec_ok = false;
                    };
                    if (dec_ok) {
                        ok2 = png_buf[0] == 0x89 && png_buf[1] == 'P' && png_buf[2] == 'N' && png_buf[3] == 'G';
                    }
                }
            }
        }
    }
    checkCase("e2e_pdf_screenshot", *passed, *failed, "screenshot-returns-valid-png", ok2);

    std.debug.print("[e2e_pdf_screenshot] SUMMARY: {d}/{d} passed\n", .{ passed, passed + failed });
    return failed == 0;
}
