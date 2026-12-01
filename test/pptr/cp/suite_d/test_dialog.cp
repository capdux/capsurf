import { CdpEvent, CdpFrameScanner } from "cap:cdp";
import {
    Puppeteer,
    Browser,
    Page,
    CDPSession,
    Dialog,
    DialogType,
    LaunchOptions,
    GoToOptions,
    EvaluateResult,
} from "puppeteer";
import { MiniHttpServer } from "./mini_http.cp";

const EXEC_PATH: []const u8 = "/data/dev/capsurf/bin_dev/main";

pub struct SuiteResult {
    passed: u32 = 0,
    failed: u32 = 0,
}

pub struct DialogTestState {
    sess: *CDPSession! = undefined,
    call_count: u32 = 0,
    action_accept: bool = true,
    prompt_text: []const u8 = "",
    last_type: DialogType = DialogType.Alert,
    last_msg: [256]u8 = undefined,
    last_msg_len: usize = 0,
    last_def: [256]u8 = undefined,
    last_def_len: usize = 0,
    last_handled: bool = false,

    pub fn reset(*_, accept: bool, ptext: []const u8) {
        _.call_count = 0;
        _.action_accept = accept;
        _.prompt_text = ptext;
        _.last_type = DialogType.Alert;
        _.last_msg_len = 0;
        _.last_def_len = 0;
        _.last_handled = false;
    }

    pub fn msgSlice(): []const u8 {
        return _.last_msg[0.._.last_msg_len];
    }

    pub fn defSlice(): []const u8 {
        return _.last_def[0.._.last_def_len];
    }
}

fn copyTrunc(dst: []u8, src: []const u8): usize {
    const n = if (src.len <= dst.len) src.len else dst.len;
    if (n > 0) @memcpy(dst[0..n], src[0..n]);
    return n;
}

fn onDialogEvent(ctx: usize, ev: CdpEvent) {
    if (ctx == 0) return;
    let state: *DialogTestState! = unsafe { @ptrFromInt(ctx) };
    const t_str = CdpFrameScanner.extractTopLevelField(ev.params_json, "type", true) ?? "alert";
    const msg = CdpFrameScanner.extractTopLevelField(ev.params_json, "message", true) ?? "";
    const def_val = CdpFrameScanner.extractTopLevelField(ev.params_json, "defaultPrompt", true) ?? "";

    let dtype = DialogType.Alert;
    if (std.mem.eql(u8, t_str, "confirm")) {
        dtype = DialogType.Confirm;
    } else if (std.mem.eql(u8, t_str, "prompt")) {
        dtype = DialogType.Prompt;
    } else if (std.mem.eql(u8, t_str, "beforeunload")) {
        dtype = DialogType.BeforeUnload;
    }

    unsafe {
        state.call_count += 1;
        state.last_type = dtype;
        state.last_msg_len = copyTrunc(&state.last_msg, msg);
        state.last_def_len = copyTrunc(&state.last_def, def_val);
        let dlg = Dialog.init(state.sess, dtype, msg, def_val);
        if (state.action_accept) {
            dlg.accept(state.prompt_text) catch {};
        } else {
            dlg.dismiss() catch {};
        }
        state.last_handled = dlg.handled;
    }
}

fn matchCase(filter: []const u8, name: []const u8): bool {
    if (filter.len == 0) return true;
    return std.mem.indexOf(u8, name, filter) != null;
}

fn checkCase(ok: bool, name: []const u8, passed: *u32, failed: *u32) {
    if (ok) {
        passed.* += 1;
    } else {
        std.debug.print("[dialog] FAIL: {s}\n", .{name});
        failed.* += 1;
    }
}

pub fn runDialogSuite(port: u16, http_port: u16, user_data_dir: []const u8, case_filter: []const u8): SuiteResult {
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
    }) catch return SuiteResult{ passed: 0, failed: 5 };
    defer browser.deinit();

    let page = browser.newPage() catch return SuiteResult{ passed: 0, failed: 5 };
    let sess = page.createCDPSession("") catch return SuiteResult{ passed: 0, failed: 5 };
    let en_buf: [256]u8 = undefined;
    * = sess.send("Page.enable", "{}", &en_buf) catch {};

    let state = DialogTestState{};
    state.sess = unsafe { &sess };
    const ctx_ptr = unsafe { @intFromPtr(&state) };
    sess.on("Page.javascriptDialogOpening", onDialogEvent, ctx_ptr) catch {};

    // 1. should fire (alert)
    if (matchCase(case_filter, "should fire")) {
        state.reset(true, "");
        let ebuf: [256]u8 = undefined;
        let ok = false;
        const ev = page.evaluate("alert('yo')", &ebuf) catch EvaluateResult{};
        if (!ev.has_exception && state.call_count == 1 && state.last_type == DialogType.Alert &&
            state.defSlice().len == 0 && std.mem.eql(u8, state.msgSlice(), "yo") && state.last_handled)
        {
            ok = true;
        }
        checkCase(ok, "1. should fire (alert)", *passed, *failed);
    }

    // 2. should allow accepting prompts
    if (matchCase(case_filter, "should allow accepting prompts")) {
        state.reset(true, "answer!");
        let ebuf: [256]u8 = undefined;
        let ok = false;
        const ev = page.evaluate("prompt('question?', 'yes.')", &ebuf) catch EvaluateResult{};
        if (!ev.has_exception && state.call_count == 1 && state.last_type == DialogType.Prompt &&
            std.mem.eql(u8, state.defSlice(), "yes.") && std.mem.eql(u8, state.msgSlice(), "question?") &&
            std.mem.eql(u8, ev.value_json, "answer!") && state.last_handled)
        {
            ok = true;
        }
        checkCase(ok, "2. should allow accepting prompts", *passed, *failed);
    }

    // 3. should dismiss the prompt
    if (matchCase(case_filter, "should dismiss the prompt")) {
        state.reset(false, "");
        let ebuf: [256]u8 = undefined;
        let ok = false;
        const ev = page.evaluate("prompt('question?')", &ebuf) catch EvaluateResult{};
        if (!ev.has_exception && state.call_count == 1 && state.last_type == DialogType.Prompt &&
            std.mem.eql(u8, ev.value_json, "null") && state.last_handled)
        {
            ok = true;
        }
        checkCase(ok, "3. should dismiss the prompt", *passed, *failed);
    }

    // 4. should handle confirm dialog (accept & dismiss)
    if (matchCase(case_filter, "should handle confirm")) {
        let ok = false;
        let ebuf1: [256]u8 = undefined;
        let ebuf2: [256]u8 = undefined;
        state.reset(true, "");
        const r1 = page.evaluate("confirm('sure?')", &ebuf1) catch EvaluateResult{};
        const ok_acc = !r1.has_exception && state.last_type == DialogType.Confirm && std.mem.eql(u8, r1.value_json, "true");
        state.reset(false, "");
        const r2 = page.evaluate("confirm('sure?')", &ebuf2) catch EvaluateResult{};
        const ok_dis = !r2.has_exception && state.last_type == DialogType.Confirm && std.mem.eql(u8, r2.value_json, "false");
        if (ok_acc && ok_dis) ok = true;
        checkCase(ok, "4. should handle confirm dialog", *passed, *failed);
    }

    // 5. should see dialogs handled by other connections
    if (matchCase(case_filter, "other connections")) {
        let ok = false;
        const srv_opt = MiniHttpServer.start(http_port) catch null;
        if (srv_opt != null) {
            let http_srv = srv_opt.?;
            defer http_srv.stop();
            let ubuf: [128]u8 = undefined;
            const empty_url = std.fmt.bufPrint(&ubuf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch "";
            if (empty_url.len > 0 && (page.goto(empty_url, GoToOptions{}) catch null) != null) {
                const b2_opt = Puppeteer.connect(alloc, browser.wsEndpoint()) catch null;
                if (b2_opt != null) {
                    let browser2 = b2_opt.?;
                    defer browser2.deinit();
                    if (browser2.isConnected()) {
                        state.reset(true, "cross-conn");
                        let ebuf: [256]u8 = undefined;
                        const ev = page.evaluate("prompt('question?', 'yes.')", &ebuf) catch EvaluateResult{};
                        if (!ev.has_exception && std.mem.eql(u8, ev.value_json, "cross-conn") && state.last_handled) {
                            ok = true;
                        }
                    }
                    browser2.disconnect();
                }
            }
        }
        checkCase(ok, "5. should see dialogs handled by other connections", *passed, *failed);
    }

    browser.close() catch {};
    return SuiteResult{ passed: passed, failed: failed };
}

fn main() {
    const res = runDialogSuite(19700, 19705, "/tmp/pptr-cp-19700", "");
    std.debug.print("[test_dialog] PASS={d} FAIL={d}\n", .{ res.passed, res.failed });
    if (res.failed != 0) std.process.exit(1);
}
