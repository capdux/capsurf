import { CdpClient, checkCase, shouldRunCase } from "./batch74_helpers";

const COUNTERS_HTML: []const u8 =
    "<style>" ++
    "  body { margin: 0; font: 16px monospace; }" ++
    "  #toc h3 { margin: 0; }" ++
    "  #nested ol, #nested li { list-style: none; }" ++
    "  #roman { list-style-type: upper-roman; }" ++
    "  #toc { counter-reset: chapter; }" ++
    "  #toc h3 { counter-increment: chapter; }" ++
    "  #toc h3::before { content: \"Ch \" counter(chapter) \": \"; }" ++
    "  #nested { counter-reset: item; }" ++
    "  #nested ol { counter-reset: item; }" ++
    "  #nested li { counter-increment: item; }" ++
    "  #nested li::before { content: counters(item, \".\") \" \"; }" ++
    "  #attr::after { content: \" [\" attr(data-tag) \"]\"; }" ++
    "</style>" ++
    "<div id=\"toc\"><h3>Intro</h3><h3>Body</h3><h3>End</h3></div>" ++
    "<ol id=\"nested\"><li>a<ol><li>b</li><li>c</li></ol></li><li>d</li></ol>" ++
    "<ol id=\"roman\" start=\"4\"><li id=\"rv\">four</li></ol>" ++
    "<ol reversed><li>three</li><li>two</li><li>one</li></ol>" ++
    "<div id=\"attr\" data-tag=\"badge\">label</div>";

const COUNTERS_REF_HTML: []const u8 =
    "<style>" ++
    "  body { margin: 0; font: 16px monospace; }" ++
    "  #toc h3 { margin: 0; }" ++
    "  #nested ol, #nested li { list-style: none; }" ++
    "  #roman { list-style-type: upper-roman; }" ++
    "  #toc h3:nth-child(1)::before { content: \"Ch 1: \"; }" ++
    "  #toc h3:nth-child(2)::before { content: \"Ch 2: \"; }" ++
    "  #toc h3:nth-child(3)::before { content: \"Ch 3: \"; }" ++
    "  #nested > li:nth-child(1)::before { content: \"1 \"; }" ++
    "  #nested ol li:nth-child(1)::before { content: \"1.1 \"; }" ++
    "  #nested ol li:nth-child(2)::before { content: \"1.2 \"; }" ++
    "  #nested > li:nth-child(2)::before { content: \"2 \"; }" ++
    "  #attr::after { content: \" [badge]\"; }" ++
    "</style>" ++
    "<div id=\"toc\"><h3>Intro</h3><h3>Body</h3><h3>End</h3></div>" ++
    "<ol id=\"nested\"><li>a<ol><li>b</li><li>c</li></ol></li><li>d</li></ol>" ++
    "<ol id=\"roman\" start=\"4\"><li id=\"rv\">four</li></ol>" ++
    "<ol><li value=\"3\">three</li><li value=\"2\">two</li><li value=\"1\">one</li></ol>" ++
    "<div id=\"attr\" data-tag=\"badge\">label</div>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_css_counters] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "counters, list numbering and attr() render like literal values")) {
        let ok = false;
        if (client.setViewport(600, 400) && client.setContent(COUNTERS_HTML)) {
            if (test_shot := client.captureScreenshotBase64(alloc)) {
                defer alloc.free(test_shot);
                if (client.setContent(COUNTERS_REF_HTML)) {
                    if (ref_shot := client.captureScreenshotBase64(alloc)) {
                        defer alloc.free(ref_shot);
                        ok = test_shot.len > 2000 && std.mem.eql(u8, test_shot, ref_shot);
                    }
                }
            }
        }
        checkCase(
            "e2e_css_counters",
            *passed,
            *failed,
            "counters, list numbering and attr() render like literal values",
            ok,
        );
    }

    std.debug.print("[e2e_css_counters] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
