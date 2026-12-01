import { test, expect_eq } from "cap:test";
import {
    Puppeteer,
    Browser,
    Page,
    ElementHandle,
    BoundingBox,
    LaunchOptions,
    GoToOptions,
    EvaluateResult,
} from "puppeteer";

fn runQuerySelectorTests(): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let alloc: std.mem.Allocator = gpa.allocator();

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        remote_debugging_port: 19322,
        user_data_dir: "/tmp/pptr-pkg-test-19322",
    }) catch return false;
    defer browser.deinit();

    let page = browser.newPage() catch return false;
    page.setContent("<html><head><style>body{margin:0}#target{width:120px;height:40px;}</style></head><body><div id='target'><span class='item'>A</span><span class='item'>B</span><span class='item'>C</span></div></body></html>") catch return false;

    // 1. querySelector
    let target = page.querySelector("#target") catch {
        std.debug.print("querySelector(#target) failed\n", .{});
        return false;
    };
    if (target.nodeId() <= 0) {
        std.debug.print("invalid nodeId\n", .{});
        return false;
    }

    // 2. ElementHandle.boundingBox
    if (bb := target.boundingBox()) {
        std.debug.print("boundingBox: x={d:.1} y={d:.1} w={d:.1} h={d:.1}\n", .{ bb.x, bb.y, bb.width, bb.height });
        if (bb.width <= 0.0 || bb.height <= 0.0) {
            return false;
        }
    } else {
        std.debug.print("boundingBox returned null\n", .{});
        return false;
    }

    // 3. ElementHandle.querySelector (sub-selector)
    let sub = target.querySelector(".item") catch {
        std.debug.print("sub querySelector(.item) failed\n", .{});
        return false;
    };
    let ebuf: [256]u8 = undefined;
    let sub_text = sub.evaluate("el => el.textContent", &ebuf) catch EvaluateResult{};
    if (!std.mem.eql(u8, sub_text.value_json, "A")) {
        std.debug.print("sub evaluate mismatch: {s}\n", .{sub_text.value_json});
        return false;
    }
    sub.dispose() catch {};
    target.dispose() catch {};

    // 4. querySelectorAll
    let handles: [16]ElementHandle = undefined;
    let count = page.querySelectorAll(".item", &handles) catch {
        std.debug.print("querySelectorAll(.item) failed\n", .{});
        return false;
    };
    if (count != 3) {
        std.debug.print("expected 3 items, got {d}\n", .{count});
        return false;
    }
    let i: usize = 0;
    while (i < count) : (i += 1) {
        handles[i].dispose() catch {};
    }

    // 5. non-existent selector should error ElementNotFound
    let missing_ok = false;
    * = page.querySelector("#does-not-exist") catch {
        missing_ok = true;
    };
    if (!missing_ok) {
        std.debug.print("expected ElementNotFound for #does-not-exist\n", .{});
        return false;
    }

    browser.close() catch {};
    return true;
}

fn main() {
    test("Page.querySelector, querySelectorAll, ElementHandle", () => {
        expect_eq(runQuerySelectorTests(), true);
    });
}
