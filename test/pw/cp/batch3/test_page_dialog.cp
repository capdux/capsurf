import { chromium, Browser, Page, Dialog, LaunchOptions } from "playwright";

struct DialogState {
    count: u32 = 0,
    last_type: [32]u8 = undefined,
    last_type_len: usize = 0,
    last_msg: [128]u8 = undefined,
    last_msg_len: usize = 0,
    last_def: [128]u8 = undefined,
    last_def_len: usize = 0,
    accept_mode: bool = true,
    prompt_val: []const u8 = "",
}

fn onDialogCb(ctx: usize, dialog: *Dialog) {
    const st: *DialogState = unsafe { @ptrFromInt(ctx) };
    st.count += 1;
    const tp = dialog.type_();
    const tn = if (tp.len <= 32) tp.len else 32;
    if (tn > 0) @memcpy(st.last_type[0..tn], tp[0..tn]);
    st.last_type_len = tn;

    const mn = if (dialog.message.len <= 128) dialog.message.len else 128;
    if (mn > 0) @memcpy(st.last_msg[0..mn], dialog.message[0..mn]);
    st.last_msg_len = mn;

    const dn = if (dialog.default_value.len <= 128) dialog.default_value.len else 128;
    if (dn > 0) @memcpy(st.last_def[0..dn], dialog.default_value[0..dn]);
    st.last_def_len = dn;

    if (st.accept_mode) {
        dialog.accept(st.prompt_val) catch {};
    } else {
        dialog.dismiss() catch {};
    }
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_dialog] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_dialog] FAIL: {s}\n", .{name});
    }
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
        std.debug.print("[page_dialog] launch error: {any}\n", .{e});
        return false;
    };
    defer browser.deinit();

    // 1~3. Auto-dismiss without listeners on fresh page
    const p1: *Page = browser.newPage() catch return false;
    * = p1.setContent("<p>auto</p>") catch {};
    const r_prompt = p1.evaluate("prompt('auto?')") catch "";
    checkCase(&passed, &failed, "1. auto-dismiss prompt without listeners", std.mem.indexOf(u8, r_prompt, "\"value\":null") != null);

    const r_alert = p1.evaluate("(() => { alert('hi'); return 'ok'; })()") catch "";
    checkCase(&passed, &failed, "2. auto-dismiss alert without listeners", std.mem.indexOf(u8, r_alert, "\"ok\"") != null);

    const r_conf = p1.evaluate("confirm('sure?')") catch "";
    checkCase(&passed, &failed, "3. auto-dismiss confirm without listeners", std.mem.indexOf(u8, r_conf, "\"value\":false") != null);

    // 4~6. Explicit onDialog handler on second page
    const p2: *Page = browser.newPage() catch return false;
    * = p2.setContent("<p>listener</p>") catch {};
    let st = DialogState{};
    p2.onDialog(onDialogCb, unsafe { @intFromPtr(&st) });

    * = p2.evaluate("alert('yo')") catch {};
    checkCase(
        &passed,
        &failed,
        "4. alert dialog callback",
        st.count == 1 && std.mem.eql(u8, st.last_type[0..st.last_type_len], "alert") && std.mem.eql(u8, st.last_msg[0..st.last_msg_len], "yo"),
    );

    st.accept_mode = true;
    st.prompt_val = "yes!";
    const p_acc = p2.evaluate("prompt('question?', 'default')") catch "";
    st.accept_mode = false;
    const p_dis = p2.evaluate("prompt('question2?')") catch "";
    checkCase(
        &passed,
        &failed,
        "5. prompt accept/dismiss callback",
        std.mem.indexOf(u8, p_acc, "\"yes!\"") != null && std.mem.indexOf(u8, p_dis, "\"value\":null") != null,
    );

    st.accept_mode = true;
    const c_acc = p2.evaluate("confirm('ok?')") catch "";
    st.accept_mode = false;
    const c_dis = p2.evaluate("confirm('no?')") catch "";
    checkCase(
        &passed,
        &failed,
        "6. confirm accept/dismiss callback",
        std.mem.indexOf(u8, c_acc, "\"value\":true") != null && std.mem.indexOf(u8, c_dis, "\"value\":false") != null,
    );

    std.debug.print("[page_dialog] summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
