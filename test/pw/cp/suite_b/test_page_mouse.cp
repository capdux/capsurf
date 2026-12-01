import { test, expect_eq } from "cap:test";
import { chromium, Browser, Page, LaunchOptions, GotoOptions } from "playwright";

fn cdpMouseEvent(
    page: *Page,
    ev_type: []const u8,
    x: f64,
    y: f64,
    button: []const u8,
    click_count: i32,
    modifiers: i32,
): bool {
    let params_buf: [512]u8 = undefined;
    let frame_buf: [2048]u8 = undefined;
    const params = std.fmt.bufPrint(
        &params_buf,
        "{{\"type\":\"{s}\",\"x\":{d:.2},\"y\":{d:.2},\"button\":\"{s}\",\"clickCount\":{d},\"modifiers\":{d}}}",
        .{ ev_type, x, y, button, click_count, modifiers },
    ) catch return false;
    const cmd_id = page.endpoint.sendCommand(page.session_id, "Input.dispatchMouseEvent", params, &frame_buf) catch return false;
    if (resp := page.endpoint.takeResponse(cmd_id)) {
        return !resp.is_error;
    }
    return true;
}

fn cdpMouseMove(page: *Page, x: f64, y: f64): bool {
    return cdpMouseEvent(page, "mouseMoved", x, y, "none", 0, 0);
}

fn cdpMouseDown(page: *Page, x: f64, y: f64, button: []const u8, click_count: i32, modifiers: i32): bool {
    return cdpMouseEvent(page, "mousePressed", x, y, button, click_count, modifiers);
}

fn cdpMouseUp(page: *Page, x: f64, y: f64, button: []const u8, click_count: i32, modifiers: i32): bool {
    return cdpMouseEvent(page, "mouseReleased", x, y, button, click_count, modifiers);
}

fn cdpMouseClick(page: *Page, x: f64, y: f64, button: []const u8, click_count: i32, modifiers: i32): bool {
    if (!cdpMouseMove(page, x, y)) return false;
    if (!cdpMouseDown(page, x, y, button, click_count, modifiers)) return false;
    return cdpMouseUp(page, x, y, button, click_count, modifiers);
}

fn cdpMouseMoveSteps(page: *Page, from_x: f64, from_y: f64, to_x: f64, to_y: f64, steps: i32): bool {
    let i: i32 = 1;
    while (i <= steps) : (i += 1) {
        const t = @as(f64, @floatFromInt(i)) / @as(f64, @floatFromInt(steps));
        const nx = from_x + (to_x - from_x) * t;
        const ny = from_y + (to_y - from_y) * t;
        if (!cdpMouseMove(page, nx, ny)) return false;
    }
    return true;
}

fn cdpKeyEvent(page: *Page, ev_type: []const u8, key: []const u8, text: []const u8, modifiers: i32): bool {
    let params_buf: [512]u8 = undefined;
    let frame_buf: [2048]u8 = undefined;
    const params = std.fmt.bufPrint(
        &params_buf,
        "{{\"type\":\"{s}\",\"key\":\"{s}\",\"code\":\"{s}\",\"text\":\"{s}\",\"modifiers\":{d}}}",
        .{ ev_type, key, key, text, modifiers },
    ) catch return false;
    const cmd_id = page.endpoint.sendCommand(page.session_id, "Input.dispatchKeyEvent", params, &frame_buf) catch return false;
    if (resp := page.endpoint.takeResponse(cmd_id)) {
        return !resp.is_error;
    }
    return true;
}

fn gotoOk(page: *Page, url: []const u8): bool {
    const r = page.goto(url, GotoOptions{}) catch return false;
    return r.ok;
}

fn evalOk(page: *Page, expr: []const u8): bool {
    const r = page.evaluate(expr) catch return false;
    return r.len > 0;
}

fn evalContains(page: *Page, expr: []const u8, needle: []const u8): bool {
    const res = page.evaluate(expr) catch return false;
    return std.mem.indexOf(u8, res, needle) != null;
}

fn resetBlank(page: *Page): bool {
    return gotoOk(page, "data:text/html,<!DOCTYPE html><html><body style='margin:0;padding:0;width:800px;height:600px;'></body></html>");
}

// 1. should click the document @smoke
fn t01_click_document(page: *Page): bool {
    if (!resetBlank(page)) return false;
    if (!evalOk(page, "window.__ev = null; document.addEventListener('click', e => { window.__ev = [e.type, e.detail, Math.round(e.clientX), Math.round(e.clientY), e.isTrusted, e.button].join(','); });")) return false;
    if (!cdpMouseClick(page, 50.0, 60.0, "left", 1, 0)) return false;
    return evalContains(page, "window.__ev", "click,1,50,60,true,0");
}

// 2. should dblclick the div
fn t02_dblclick_div(page: *Page): bool {
    if (!gotoOk(page, "data:text/html,<div style='width:100px;height:100px;'>Click me</div>")) return false;
    if (!evalOk(page, "window.__ev = null; document.querySelector('div').addEventListener('dblclick', e => { window.__ev = [e.type, e.detail, Math.round(e.clientX), Math.round(e.clientY), e.isTrusted, e.button].join(','); });")) return false;
    if (!cdpMouseClick(page, 50.0, 60.0, "left", 1, 0)) return false;
    if (!cdpMouseClick(page, 50.0, 60.0, "left", 2, 0)) return false;
    return evalContains(page, "window.__ev", "dblclick,2,50,60,true,0");
}

// 3. down and up should generate click
fn t03_down_up_click(page: *Page): bool {
    if (!resetBlank(page)) return false;
    if (!evalOk(page, "window.__ev = null; document.addEventListener('click', e => { window.__ev = [e.type, e.detail, Math.round(e.clientX), Math.round(e.clientY), e.isTrusted, e.button].join(','); });")) return false;
    if (!cdpMouseMove(page, 50.0, 60.0)) return false;
    if (!cdpMouseDown(page, 50.0, 60.0, "left", 1, 0)) return false;
    if (!cdpMouseUp(page, 50.0, 60.0, "left", 1, 0)) return false;
    return evalContains(page, "window.__ev", "click,1,50,60,true,0");
}

// 4. should pointerdown the div with a custom button
fn t04_pointerdown_custom_button(page: *Page): bool {
    if (!gotoOk(page, "data:text/html,<div style='width:100px;height:100px;'>Click me</div>")) return false;
    if (!evalOk(page, "window.__ev = null; document.querySelector('div').addEventListener('pointerdown', e => { window.__ev = [e.type, e.detail, Math.round(e.clientX), Math.round(e.clientY), e.isTrusted, e.button, e.buttons].join(','); });")) return false;
    if (!cdpMouseClick(page, 50.0, 60.0, "middle", 1, 0)) return false;
    return evalContains(page, "window.__ev", "pointerdown,0,50,60,true,1,4");
}

// 5. should report correct buttons property
fn t05_buttons_property(page: *Page): bool {
    if (!resetBlank(page)) return false;
    if (!evalOk(page, "window.__EVS = []; const h = e => window.__EVS.push(e.type + ':' + e.button + ':' + e.buttons); window.addEventListener('mousedown', h, false); window.addEventListener('mouseup', h, false);")) return false;
    if (!cdpMouseMove(page, 50.0, 60.0)) return false;
    if (!cdpMouseDown(page, 50.0, 60.0, "middle", 1, 0)) return false;
    if (!cdpMouseDown(page, 50.0, 60.0, "left", 1, 0)) return false;
    if (!cdpMouseUp(page, 50.0, 60.0, "middle", 1, 0)) return false;
    if (!cdpMouseUp(page, 50.0, 60.0, "left", 1, 0)) return false;
    return evalContains(page, "window.__EVS.join('|')", "mousedown:1:4|mousedown:0:5|mouseup:1:1|mouseup:0:0");
}

// 6. should report correct pointerType property
fn t06_pointer_type(page: *Page): bool {
    if (!resetBlank(page)) return false;
    if (!cdpMouseMove(page, 50.0, 60.0)) return false;
    if (!evalOk(page, "window.__EVS = []; const h = e => window.__EVS.push(e.type + ':' + e.pointerType); window.addEventListener('pointerdown', h, false); window.addEventListener('pointermove', h, false); window.addEventListener('pointerup', h, false);")) return false;
    if (!cdpMouseMove(page, 60.0, 50.0)) return false;
    if (!cdpMouseDown(page, 60.0, 50.0, "left", 1, 0)) return false;
    if (!cdpMouseUp(page, 60.0, 50.0, "left", 1, 0)) return false;
    return evalContains(page, "window.__EVS.join('|')", "pointermove:mouse|pointerdown:mouse|pointerup:mouse");
}

// 7. should select the text with mouse
fn t07_select_text_with_mouse(page: *Page): bool {
    if (!gotoOk(page, "data:text/html,<textarea style='position:absolute;left:10px;top:10px;width:400px;height:120px;'>This is the text that we are going to try to select.</textarea>")) return false;
    page.focus("textarea") catch return false;
    if (!cdpMouseMove(page, 12.0, 12.0)) return false;
    if (!cdpMouseDown(page, 12.0, 12.0, "left", 1, 0)) return false;
    if (!cdpMouseMove(page, 380.0, 100.0)) return false;
    if (!cdpMouseUp(page, 380.0, 100.0, "left", 1, 0)) return false;
    return evalContains(page, "(() => { const t = document.querySelector('textarea'); return t.value.substring(t.selectionStart, t.selectionEnd); })()", "This is the text");
}

fn cdpHoverSelector(page: *Page, selector: []const u8): bool {
    let js_buf: [512]u8 = undefined;
    const js = std.fmt.bufPrint(
        &js_buf,
        "(() => {{ const el = document.querySelector('{s}'); if (!el) return ''; const r = el.getBoundingClientRect(); return Math.round(r.left + r.width / 2) + ',' + Math.round(r.top + r.height / 2); }})()",
        .{selector},
    ) catch return false;
    const res = page.evaluate(js) catch return false;
    const marker = "\"value\":\"";
    const pos = std.mem.indexOf(u8, res, marker) orelse return false;
    const start = pos + marker.len;
    const end_rel = std.mem.indexOfScalar(u8, res[start..], '"') orelse return false;
    const coords = res[start .. start + end_rel];
    const comma = std.mem.indexOfScalar(u8, coords, ',') orelse return false;
    const x = std.fmt.parseFloat(f64, coords[0..comma]) catch return false;
    const y = std.fmt.parseFloat(f64, coords[comma + 1 ..]) catch return false;
    return cdpMouseMove(page, x, y);
}

// 8. should trigger hover state
fn t08_hover_state(page: *Page): bool {
    if (!gotoOk(page, "data:text/html,<button id='button-6' style='position:absolute;left:10px;top:10px;width:80px;height:40px;'>B6</button><button id='button-2' style='position:absolute;left:10px;top:60px;width:80px;height:40px;'>B2</button><button id='button-91' style='position:absolute;left:10px;top:110px;width:80px;height:40px;'>B91</button>")) return false;
    if (!cdpHoverSelector(page, "#button-6")) return false;
    if (!evalContains(page, "(() => { const h = document.querySelector('button:hover'); return h ? h.id : ''; })()", "button-6")) return false;
    if (!cdpHoverSelector(page, "#button-2")) return false;
    if (!evalContains(page, "(() => { const h = document.querySelector('button:hover'); return h ? h.id : ''; })()", "button-2")) return false;
    if (!cdpHoverSelector(page, "#button-91")) return false;
    return evalContains(page, "(() => { const h = document.querySelector('button:hover'); return h ? h.id : ''; })()", "button-91");
}

// 9. should trigger hover state on disabled button
fn t09_hover_disabled_button(page: *Page): bool {
    if (!gotoOk(page, "data:text/html,<button id='button-6' disabled style='position:absolute;left:10px;top:10px;width:80px;height:40px;'>B6</button>")) return false;
    if (!cdpHoverSelector(page, "#button-6")) return false;
    return evalContains(page, "(() => { const h = document.querySelector('button:hover'); return h ? h.id : ''; })()", "button-6");
}

// 10. should trigger hover state with removed window.Node
fn t10_hover_removed_node(page: *Page): bool {
    if (!gotoOk(page, "data:text/html,<button id='button-6' style='position:absolute;left:10px;top:10px;width:80px;height:40px;'>B6</button>")) return false;
    if (!evalOk(page, "delete window.Node")) return false;
    if (!cdpHoverSelector(page, "#button-6")) return false;
    return evalContains(page, "(() => { const h = document.querySelector('button:hover'); return h ? h.id : ''; })()", "button-6");
}

// 11. should set modifier keys on click
fn t11_modifier_keys_on_click(page: *Page): bool {
    if (!gotoOk(page, "data:text/html,<button id='button-3' style='position:absolute;left:10px;top:10px;width:80px;height:40px;'>B3</button>")) return false;
    if (!evalOk(page, "document.querySelector('#button-3').addEventListener('mousedown', e => { window.__last = [e.shiftKey, e.ctrlKey, e.altKey, e.metaKey].join(','); }, true);")) return false;

    if (!cdpKeyEvent(page, "keyDown", "Shift", "", 8)) return false;
    if (!cdpMouseClick(page, 30.0, 25.0, "left", 1, 8)) return false;
    if (!evalContains(page, "window.__last", "true,false,false,false")) return false;
    if (!cdpKeyEvent(page, "keyUp", "Shift", "", 0)) return false;

    if (!cdpKeyEvent(page, "keyDown", "Control", "", 2)) return false;
    if (!cdpMouseClick(page, 30.0, 25.0, "left", 1, 2)) return false;
    if (!evalContains(page, "window.__last", "false,true,false,false")) return false;
    if (!cdpKeyEvent(page, "keyUp", "Control", "", 0)) return false;

    if (!cdpKeyEvent(page, "keyDown", "Alt", "", 1)) return false;
    if (!cdpMouseClick(page, 30.0, 25.0, "left", 1, 1)) return false;
    if (!evalContains(page, "window.__last", "false,false,true,false")) return false;
    if (!cdpKeyEvent(page, "keyUp", "Alt", "", 0)) return false;

    if (!cdpKeyEvent(page, "keyDown", "Meta", "", 4)) return false;
    if (!cdpMouseClick(page, 30.0, 25.0, "left", 1, 4)) return false;
    if (!evalContains(page, "window.__last", "false,false,false,true")) return false;
    if (!cdpKeyEvent(page, "keyUp", "Meta", "", 0)) return false;

    if (!cdpMouseClick(page, 30.0, 25.0, "left", 1, 0)) return false;
    return evalContains(page, "window.__last", "false,false,false,false");
}

// 12. should tween mouse movement
fn t12_tween_mouse_movement(page: *Page): bool {
    if (!resetBlank(page)) return false;
    if (!cdpMouseMove(page, 100.0, 100.0)) return false;
    if (!evalOk(page, "window.__pts = []; document.addEventListener('mousemove', e => { window.__pts.push(Math.round(e.clientX) + ',' + Math.round(e.clientY)); });")) return false;
    if (!cdpMouseMoveSteps(page, 100.0, 100.0, 200.0, 300.0, 5)) return false;
    return evalContains(page, "window.__pts.join('|')", "120,140|140,180|160,220|180,260|200,300");
}

// 13. should always round down
fn t13_always_round_down(page: *Page): bool {
    if (!resetBlank(page)) return false;
    if (!evalOk(page, "window.__pt = ''; document.addEventListener('mousedown', e => { window.__pt = Math.floor(e.clientX) + ',' + Math.floor(e.clientY); });")) return false;
    if (!cdpMouseClick(page, 50.1, 50.9, "left", 1, 0)) return false;
    return evalContains(page, "window.__pt", "50,50");
}

// 14. should not crash on mouse drag with any button
fn t14_drag_any_button(page: *Page): bool {
    if (!resetBlank(page)) return false;
    if (!evalOk(page, "window.addEventListener('contextmenu', e => e.preventDefault(), false);")) return false;
    const buttons: [3][]const u8 = [ "left", "middle", "right" ];
    for (btn of buttons) {
        if (!cdpMouseMove(page, 50.0, 50.0)) return false;
        if (!cdpMouseDown(page, 50.0, 50.0, btn, 1, 0)) return false;
        if (!cdpMouseMove(page, 100.0, 100.0)) return false;
        if (!cdpMouseUp(page, 100.0, 100.0, btn, 1, 0)) return false;
    }
    return true;
}

// 15. should dispatch mouse move after context menu was opened
fn t15_move_after_contextmenu(page: *Page): bool {
    if (!resetBlank(page)) return false;
    if (!evalOk(page, "window.__ctx = false; window.__moves = 0; window.addEventListener('contextmenu', () => { window.__ctx = true; }, false); window.addEventListener('mousemove', () => { window.__moves++; }, false);")) return false;
    if (!cdpMouseMove(page, 100.0, 100.0)) return false;
    if (!cdpMouseDown(page, 100.0, 100.0, "right", 1, 0)) return false;
    if (!evalContains(page, "window.__ctx", "true")) return false;
    if (!cdpMouseMove(page, 110.0, 100.0)) return false;
    if (!cdpMouseMove(page, 100.0, 130.0)) return false;
    if (!cdpMouseMove(page, 40.0, 100.0)) return false;
    if (!cdpMouseMove(page, 100.0, 10.0)) return false;
    if (!cdpMouseUp(page, 100.0, 10.0, "right", 1, 0)) return false;
    return evalContains(page, "window.__moves >= 4", "true");
}

pub fn runSuite(port: u16, dir: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_9947/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_mouse] launch failed: {any}\n", .{e});
        return false;
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_mouse] newPage failed: {any}\n", .{e});
        return false;
    };

    let pass_count: u32 = 0;
    let fail_count: u32 = 0;

    if (t01_click_document(page)) pass_count += 1 else { fail_count += 1; std.debug.print("FAIL t01_click_document\n", .{}); }
    if (t02_dblclick_div(page)) pass_count += 1 else { fail_count += 1; std.debug.print("FAIL t02_dblclick_div\n", .{}); }
    if (t03_down_up_click(page)) pass_count += 1 else { fail_count += 1; std.debug.print("FAIL t03_down_up_click\n", .{}); }
    if (t04_pointerdown_custom_button(page)) pass_count += 1 else { fail_count += 1; std.debug.print("FAIL t04_pointerdown_custom_button\n", .{}); }
    if (t05_buttons_property(page)) pass_count += 1 else { fail_count += 1; std.debug.print("FAIL t05_buttons_property\n", .{}); }
    if (t06_pointer_type(page)) pass_count += 1 else { fail_count += 1; std.debug.print("FAIL t06_pointer_type\n", .{}); }
    if (t07_select_text_with_mouse(page)) pass_count += 1 else { fail_count += 1; std.debug.print("FAIL t07_select_text_with_mouse\n", .{}); }
    if (t08_hover_state(page)) pass_count += 1 else { fail_count += 1; std.debug.print("FAIL t08_hover_state\n", .{}); }
    if (t09_hover_disabled_button(page)) pass_count += 1 else { fail_count += 1; std.debug.print("FAIL t09_hover_disabled_button\n", .{}); }
    if (t10_hover_removed_node(page)) pass_count += 1 else { fail_count += 1; std.debug.print("FAIL t10_hover_removed_node\n", .{}); }
    if (t11_modifier_keys_on_click(page)) pass_count += 1 else { fail_count += 1; std.debug.print("FAIL t11_modifier_keys_on_click\n", .{}); }
    if (t12_tween_mouse_movement(page)) pass_count += 1 else { fail_count += 1; std.debug.print("FAIL t12_tween_mouse_movement\n", .{}); }
    if (t13_always_round_down(page)) pass_count += 1 else { fail_count += 1; std.debug.print("FAIL t13_always_round_down\n", .{}); }
    if (t14_drag_any_button(page)) pass_count += 1 else { fail_count += 1; std.debug.print("FAIL t14_drag_any_button\n", .{}); }
    if (t15_move_after_contextmenu(page)) pass_count += 1 else { fail_count += 1; std.debug.print("FAIL t15_move_after_contextmenu\n", .{}); }

    std.debug.print("[suite_b/test_page_mouse] PASS={d} FAIL={d}\n", .{ pass_count, fail_count });
    browser.close();
    return fail_count == 0;
}

pub fn main() {
    test("page-mouse.spec.ts 15 cases", () => {
        expect_eq(runSuite(19450, "/tmp/pw-cp-19450"), true);
    });
}
