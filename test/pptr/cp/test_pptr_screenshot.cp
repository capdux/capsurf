import { test, expect_eq } from "cap:test";
import {
    Puppeteer,
    Browser,
    Page,
    Viewport,
    LaunchOptions,
    GoToOptions,
    ScreenshotOptions,
    PdfOptions,
    EvaluateResult,
} from "puppeteer";

fn runScreenshotAndPdfTests(): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let alloc: std.mem.Allocator = gpa.allocator();

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        remote_debugging_port: 19324,
        user_data_dir: "/tmp/pptr-pkg-test-19324",
    }) catch return false;
    defer browser.deinit();

    let page = browser.newPage() catch return false;
    page.setViewport(Viewport{ width: 640, height: 480 }) catch return false;
    let vp = page.viewport();
    if (vp.width != 640 || vp.height != 480) return false;

    page.goto("data:text/html,<body style='background:#09f;margin:0'><h1>Screenshot</h1></body>", GoToOptions{}) catch return false;

    let ebuf: [128]u8 = undefined;
    let r_w = page.evaluate("window.innerWidth", &ebuf) catch EvaluateResult{};
    if (!std.mem.eql(u8, r_w.value_json, "640")) {
        std.debug.print("viewport innerWidth mismatch: {s}\n", .{r_w.value_json});
        return false;
    }

    // 1. screenshot (base64 PNG starts with "iVBORw0KGgo")
    let sbuf = alloc.alloc(u8, 256 * 1024) catch return false;
    defer alloc.free(sbuf);
    let shot = page.screenshot(ScreenshotOptions{ format: "png" }, sbuf) catch {
        std.debug.print("screenshot failed\n", .{});
        return false;
    };
    if (shot.len < 32 || !std.mem.startsWith(u8, shot, "iVBORw0KGgo")) {
        std.debug.print("screenshot not valid base64 PNG (len={d})\n", .{shot.len});
        return false;
    }
    std.debug.print("screenshot base64 len={d}\n", .{shot.len});

    // 2. pdf (base64 PDF starts with "JVBERi0")
    let pbuf = alloc.alloc(u8, 256 * 1024) catch return false;
    defer alloc.free(pbuf);
    let pdf_data = page.pdf(PdfOptions{}, pbuf) catch {
        std.debug.print("pdf failed\n", .{});
        return false;
    };
    if (pdf_data.len < 32 || !std.mem.startsWith(u8, pdf_data, "JVBERi0")) {
        std.debug.print("pdf not valid base64 PDF (len={d})\n", .{pdf_data.len});
        return false;
    }
    std.debug.print("pdf base64 len={d}\n", .{pdf_data.len});

    browser.close() catch {};
    return true;
}

fn main() {
    test("Page.setViewport, screenshot, pdf", () => {
        expect_eq(runScreenshotAndPdfTests(), true);
    });
}
