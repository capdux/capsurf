import { test, expect_eq } from "cap:test";
import { CdpFrameScanner } from "cap:cdp";
import {
    Puppeteer,
    Browser,
    Page,
    CDPSession,
    JSHandle,
    ElementHandle,
    LaunchOptions,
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
        std.debug.print("[jshandle] FAIL: {s}\n", .{name});
        failed.* += 1;
    }
}

fn evalHandleObject(session: *CDPSession, expr: []const u8): JSHandle {
    let pbuf: [1024]u8 = undefined;
    let fbuf: [1536]u8 = undefined;
    const params = std.fmt.bufPrint(
        &pbuf,
        "{{\"expression\":\"{s}\",\"returnByValue\":false}}",
        .{expr},
    ) catch return JSHandle{};
    const req_id = session.send("Runtime.evaluate", params, &fbuf) catch return JSHandle{};
    if (resp := session.endpoint.takeResponse(req_id)) {
        if (resp.is_error) return JSHandle{};
        if (res_obj := CdpFrameScanner.extractTopLevelField(resp.result_json, "result", false)) {
            const rtype = CdpFrameScanner.extractTopLevelField(res_obj, "type", true) ?? "object";
            const oid = CdpFrameScanner.extractTopLevelField(res_obj, "objectId", true) ?? "";
            const val = CdpFrameScanner.extractTopLevelField(res_obj, "value", false) ?? "null";
            return JSHandle.init(session, oid, rtype, val);
        }
    }
    return JSHandle{};
}

pub fn runJsHandleSuite(port: u16, user_data_dir: []const u8): SuiteResult {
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
    page.setContent("<html><body><div id='box' data-val='99'>hello</div></body></html>") catch {};

    let sess = page.createCDPSession("") catch return SuiteResult{ passed: 0, failed: 8 };

    // 1. evaluateHandle equivalent via Runtime.evaluate(returnByValue=false)
    let ok1 = false;
    {
        let mh = evalHandleObject(*sess, "({ a: 42, b: 'hello' })");
        if (mh.remoteType().len > 0) {
            ok1 = mh.id().len > 0 && std.mem.eql(u8, mh.remoteType(), "object") && !mh.isDisposed();
            mh.dispose() catch {};
        }
    }
    checkCase(ok1, "1. JSHandle creation & metadata (id, remoteType, isDisposed)", *passed, *failed);

    // 2. JSHandle.evaluate on object handle
    let ok2 = false;
    {
        let mh = evalHandleObject(*sess, "({ a: 42, b: 'hello' })");
        if (mh.remoteType().len > 0) {
            let b1: [128]u8 = undefined;
            let b2: [128]u8 = undefined;
            const r1 = mh.evaluate("o => o.a + 8", &b1) catch EvaluateResult{};
            const r2 = mh.evaluate("o => o.b", &b2) catch EvaluateResult{};
            ok2 = !r1.has_exception && std.mem.eql(u8, r1.value_json, "50")
                && !r2.has_exception && std.mem.eql(u8, r2.value_json, "hello");
            mh.dispose() catch {};
        }
    }
    checkCase(ok2, "2. JSHandle.evaluate on object", *passed, *failed);

    // 3. JSHandle.getProperty
    let ok3 = false;
    {
        let mh = evalHandleObject(*sess, "({ a: 100, b: 'world' })");
        if (mh.remoteType().len > 0) {
            let prop_ok = true;
            let prop = mh.getProperty("a") catch |e| blk: {
                * = e;
                prop_ok = false;
                break :blk JSHandle{};
            };
            if (prop_ok) {
                ok3 = !prop.isDisposed();
                prop.dispose() catch {};
            }
            mh.dispose() catch {};
        }
    }
    checkCase(ok3, "3. JSHandle.getProperty", *passed, *failed);

    // 4. JSHandle.jsonValue on primitives
    let ok4 = false;
    {
        let mh = evalHandleObject(*sess, "12345");
        if (mh.remoteType().len > 0) {
            ok4 = std.mem.eql(u8, mh.remoteType(), "number") && std.mem.eql(u8, mh.jsonValue(), "12345");
            mh.dispose() catch {};
        }
    }
    checkCase(ok4, "4. JSHandle.jsonValue for primitive", *passed, *failed);

    // 5. JSHandle for array
    let ok5 = false;
    {
        let mh = evalHandleObject(*sess, "([10, 20, 30])");
        if (mh.remoteType().len > 0) {
            let b1: [128]u8 = undefined;
            let b2: [128]u8 = undefined;
            const r_len = mh.evaluate("arr => arr.length", &b1) catch EvaluateResult{};
            const r_idx = mh.evaluate("arr => arr[1]", &b2) catch EvaluateResult{};
            ok5 = std.mem.eql(u8, r_len.value_json, "3") && std.mem.eql(u8, r_idx.value_json, "20");
            mh.dispose() catch {};
        }
    }
    checkCase(ok5, "5. JSHandle for array", *passed, *failed);

    // 6. JSHandle for nested object
    let ok6 = false;
    {
        let mh = evalHandleObject(*sess, "({ nested: { items: [7, 8] } })");
        if (mh.remoteType().len > 0) {
            let b: [128]u8 = undefined;
            const r = mh.evaluate("o => o.nested.items[0] + o.nested.items[1]", &b) catch EvaluateResult{};
            ok6 = std.mem.eql(u8, r.value_json, "15");
            mh.dispose() catch {};
        }
    }
    checkCase(ok6, "6. JSHandle for nested object", *passed, *failed);

    // 7. ElementHandle ensureObjectId & evaluate
    let ok7 = false;
    let el_ok = true;
    let el = page.querySelector("#box") catch |e| blk: {
        * = e;
        el_ok = false;
        break :blk ElementHandle{};
    };
    if (el_ok) {
        const oid = el.ensureObjectId();
        let b: [128]u8 = undefined;
        const r = el.evaluate("e => e.getAttribute('data-val')", &b) catch EvaluateResult{};
        ok7 = oid.len > 0 && std.mem.eql(u8, r.value_json, "99");
        el.dispose() catch {};
    }
    checkCase(ok7, "7. ElementHandle ensureObjectId & evaluate", *passed, *failed);

    // 8. JSHandle.dispose sets isDisposed and blocks further evaluate
    let ok8 = false;
    {
        let mh = evalHandleObject(*sess, "({ k: 1 })");
        if (mh.remoteType().len > 0) {
            mh.dispose() catch {};
            if (mh.isDisposed()) {
                let b: [64]u8 = undefined;
                * = mh.evaluate("o => o.k", &b) catch {
                    ok8 = true;
                };
            }
        }
    }
    checkCase(ok8, "8. JSHandle.dispose & post-dispose guard", *passed, *failed);

    browser.close() catch {};
    return SuiteResult{ passed: passed, failed: failed };
}

fn main() {
    test("JSHandle suite (8 cases)", () => {
        const res = runJsHandleSuite(19610, "/tmp/pptr-cp-19610-solo");
        std.debug.print("[test_jshandle] PASS={d} FAIL={d}\n", .{ res.passed, res.failed });
        expect_eq(res.failed, @as(u32, 0));
        expect_eq(res.passed, @as(u32, 8));
    });
}
