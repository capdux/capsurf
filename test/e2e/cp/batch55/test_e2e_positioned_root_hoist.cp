import { CdpClient, checkCase, shouldRunCase } from "./batch55_helpers";

struct HoistCase {
    name: []const u8,
    css: []const u8,
}

const CASES: [9]HoistCase = [
    HoistCase{ name: "body-fixed", css: "body{position:fixed;top:0;left:0}" },
    HoistCase{ name: "body-abs", css: "body{position:absolute;top:0;left:0}" },
    HoistCase{ name: "html-abs", css: "html{position:absolute;top:0;left:0}" },
    HoistCase{ name: "html-fixed", css: "html{position:fixed;top:0;left:0}" },
    HoistCase{ name: "html-abs-body-abs", css: "html{position:absolute;top:0;left:0}body{position:absolute;top:0;left:0}" },
    HoistCase{ name: "html-fixed-body-fixed", css: "html{position:fixed;top:0;left:0}body{position:fixed;top:0;left:0}" },
    HoistCase{ name: "html-abs-body-fixed", css: "html{position:absolute;top:0;left:0}body{position:fixed;top:0;left:0}" },
    HoistCase{ name: "html-sticky-body-fixed", css: "html{position:sticky;top:0}body{position:fixed;top:0;left:0}" },
    HoistCase{ name: "html-rel-body-fixed", css: "html{position:relative}body{position:fixed;top:0;left:0}" },
];

const PNG_MAGIC: [8]u8 = [ 0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a ];

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_positioned_root_hoist] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    for (c of CASES) {
        let title_buf: [128]u8 = undefined;
        const case_name = std.fmt.bufPrint(&title_buf, "positioned-root-hoist:{s}", .{c.name}) catch c.name;
        if (!shouldRunCase(case_filter, case_name)) continue;

        let html_buf: [512]u8 = undefined;
        const html = std.fmt.bufPrint(
            &html_buf,
            "<!doctype html><html><style>{s}</style><body><div>hoist {s}</div></body></html>",
            .{ c.css, c.name },
        ) catch "";

        let ok = false;
        if (html.len > 0 && client.gotoDataHtml(html, 15000)) {
            if (png := client.captureScreenshotPng(alloc)) {
                defer alloc.free(png);
                if (png.len > 500 && std.mem.eql(u8, png[0..8], &PNG_MAGIC)) {
                    let expr_buf: [256]u8 = undefined;
                    const expr = std.fmt.bufPrint(
                        &expr_buf,
                        "(document.querySelector('div')?.textContent ?? '') === 'hoist {s}'",
                        .{c.name},
                    ) catch "";
                    if (expr.len > 0) {
                        ok = client.evalTrue(expr);
                    }
                }
            }
        }

        checkCase("e2e_positioned_root_hoist", *passed, *failed, case_name, ok);
    }

    std.debug.print("[e2e_positioned_root_hoist] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
