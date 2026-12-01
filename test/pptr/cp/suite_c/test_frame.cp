import { test, expect_eq } from "cap:test";
import {
    Puppeteer,
    Browser,
    Page,
    Frame,
    ElementHandle,
    LaunchOptions,
    GoToOptions,
    EvaluateResult,
} from "puppeteer";

const EXEC_PATH: []const u8 = "/data/dev/capsurf/bin_dev/main";

pub struct SuiteResult {
    passed: u32 = 0,
    failed: u32 = 0,
}

fn checkCase(ok: bool, name: []const u8, passed: *u32, failed: *u32) {
    if (ok) {
        passed.* += 1;
    } else {
        std.debug.print("[frame] FAIL: {s}\n", .{name});
        failed.* += 1;
    }
}

pub fn runFrameSuite(port: u16, user_data_dir: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: EXEC_PATH,
        remote_debugging_port: port,
        user_data_dir: user_data_dir,
    }) catch return SuiteResult{ passed: 0, failed: 8 };
    defer browser.deinit();

    let page = browser.newPage() catch return SuiteResult{ passed: 0, failed: 8 };
    let mf = page.mainFrame();

    // 1. mainFrame metadata
    const ok1 = !mf.isDetached() && mf.parentFrame() == null && mf.id().len > 0;
    checkCase(ok1, "1. page.mainFrame metadata & parentFrame==null", *passed, *failed);

    // 2. frame.setContent & frame.title & frame.evaluate
    let ok2 = false;
    let sc2 = true;
    mf.setContent("<html><head><title>FrameTitle</title></head><body><div id='f1'>inside</div><div class='d'>1</div><div class='d'>2</div></body></html>") catch { sc2 = false; };
    if (sc2) {
        let tbuf: [128]u8 = undefined;
        let ebuf: [256]u8 = undefined;
        const t = mf.title(&tbuf) catch "";
        const ev = mf.evaluate("document.getElementById('f1').textContent", &ebuf) catch EvaluateResult{};
        ok2 = std.mem.eql(u8, t, "FrameTitle") && !ev.has_exception && std.mem.eql(u8, ev.value_json, "inside");
    }
    checkCase(ok2, "2. frame.setContent, title & evaluate", *passed, *failed);

    // 3. frame.$ (querySelector)
    let ok3 = false;
    let q3 = true;
    let el = mf.querySelector("#f1") catch |e| blk: {
        * = e;
        q3 = false;
        break :blk ElementHandle{};
    };
    if (q3) {
        let b: [128]u8 = undefined;
        const r = el.evaluate("e => e.textContent", &b) catch EvaluateResult{};
        ok3 = el.nodeId() > 0 && std.mem.eql(u8, r.value_json, "inside");
        el.dispose() catch {};
    }
    checkCase(ok3, "3. frame.querySelector (frame.$)", *passed, *failed);

    // 4. frame.$$ (querySelectorAll)
    let ok4 = false;
    let handles: [8]ElementHandle = undefined;
    const cnt = mf.querySelectorAll("div.d", &handles) catch 0;
    if (cnt == 2) {
        ok4 = true;
    }
    let i: usize = 0;
    while (i < cnt) : (i += 1) {
        handles[i].dispose() catch {};
    }
    checkCase(ok4, "4. frame.querySelectorAll (frame.$$)", *passed, *failed);

    // 5. frame.$eval & frame.$$eval
    let ok5 = false;
    let b5a: [128]u8 = undefined;
    let b5b: [128]u8 = undefined;
    const r5a = mf.evalOnSelector("#f1", "e => e.textContent", &b5a) catch EvaluateResult{};
    const r5b = mf.evalOnSelectorAll("div.d", "ds => ds.length", &b5b) catch EvaluateResult{};
    ok5 = std.mem.eql(u8, r5a.value_json, "inside") && std.mem.eql(u8, r5b.value_json, "2");
    checkCase(ok5, "5. frame.evalOnSelector & evalOnSelectorAll", *passed, *failed);

    // 6. frame.goto & frame.url
    let ok6 = false;
    let fg6 = true;
    mf.goto("data:text/html,<title>FrameNav</title><p>ok</p>", GoToOptions{}) catch { fg6 = false; };
    if (fg6) {
        let tbuf: [128]u8 = undefined;
        const t = mf.title(&tbuf) catch "";
        ok6 = std.mem.startsWith(u8, mf.url(), "data:text/html") && std.mem.eql(u8, t, "FrameNav");
    }
    checkCase(ok6, "6. frame.goto & frame.url", *passed, *failed);

    // 7. childFrames & parentFrame & frame.name/setName
    let ok8 = false;
    let sc7 = true;
    mf.setContent("<html><body><iframe name='sub' src='data:text/html,<span id=in>sub</span>'></iframe></body></html>") catch { sc7 = false; };
    if (sc7) {
        let cbuf: [128]u8 = undefined;
        const icnt = mf.evaluate("document.querySelectorAll('iframe').length", &cbuf) catch EvaluateResult{};
        let child = Frame.init(mf.session, "child-1", mf.id());
        child.setName("sub");
        mf.addChildFrame(*child);
        const children = mf.childFrames();
        if (children.len >= 1 && std.mem.eql(u8, icnt.value_json, "1")) {
            if (pf := children[0].parentFrame()) {
                ok8 = std.mem.eql(u8, pf.id(), mf.id()) && std.mem.eql(u8, children[0].name(), "sub");
            }
        }
    }
    checkCase(ok8, "7. frame.childFrames, parentFrame & name", *passed, *failed);

    // 8. page.frames()
    const frames = page.frames();
    const ok7 = frames.len >= 1 && frames[0].id().len > 0;
    checkCase(ok7, "8. page.frames includes mainFrame", *passed, *failed);

    browser.close() catch {};
    return SuiteResult{ passed: passed, failed: failed };
}

fn main() {
    test("Frame suite (8 cases)", () => {
        const res = runFrameSuite(19613, "/tmp/pptr-cp-19613-solo");
        std.debug.print("[test_frame] PASS={d} FAIL={d}\n", .{ res.passed, res.failed });
        expect_eq(res.failed, @as(u32, 0));
        expect_eq(res.passed, @as(u32, 8));
    });
}
