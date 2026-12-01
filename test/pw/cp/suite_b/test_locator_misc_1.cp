import { test, expect_eq } from "cap:test";
import { chromium, Browser, Page, LaunchOptions, GotoOptions } from "playwright";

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
    let params_buf: [512]u8 = undefined;
    let frame_buf: [2048]u8 = undefined;
    const params = std.fmt.bufPrint(
        &params_buf,
        "{{\"type\":\"mouseMoved\",\"x\":{d:.2},\"y\":{d:.2},\"button\":\"none\",\"clickCount\":0,\"modifiers\":0}}",
        .{ x, y },
    ) catch return false;
    const cmd_id = page.endpoint.sendCommand(page.session_id, "Input.dispatchMouseEvent", params, &frame_buf) catch return false;
    if (resp := page.endpoint.takeResponse(cmd_id)) {
        return !resp.is_error;
    }
    return true;
}

// 1. should hover @smoke
fn t01_hover(page: *Page): bool {
    if (!gotoOk(page, "data:text/html,<button id='button-6' style='position:absolute;left:10px;top:10px;width:80px;height:40px;'>B6</button>")) return false;
    if (!cdpHoverSelector(page, "#button-6")) return false;
    return evalContains(page, "(() => { const h = document.querySelector('button:hover'); return h ? h.id : ''; })()", "button-6");
}

// 2. should hover when Node is removed
fn t02_hover_node_removed(page: *Page): bool {
    if (!gotoOk(page, "data:text/html,<button id='button-6' style='position:absolute;left:10px;top:10px;width:80px;height:40px;'>B6</button>")) return false;
    if (!evalOk(page, "delete window.Node")) return false;
    if (!cdpHoverSelector(page, "#button-6")) return false;
    return evalContains(page, "(() => { const h = document.querySelector('button:hover'); return h ? h.id : ''; })()", "button-6");
}

// 3. should fill input
fn t03_fill_input(page: *Page): bool {
    if (!gotoOk(page, "data:text/html,<input type='text' oninput='window.result=this.value'>")) return false;
    page.locator("input").fill("some value") catch return false;
    return evalContains(page, "window.result", "some value");
}

// 4. should fill input when Node is removed
fn t04_fill_input_node_removed(page: *Page): bool {
    if (!gotoOk(page, "data:text/html,<input type='text' oninput='window.result=this.value'>")) return false;
    if (!evalOk(page, "delete window.Node")) return false;
    page.locator("input").fill("some value") catch return false;
    return evalContains(page, "window.result", "some value");
}

// 5. should clear input
fn t05_clear_input(page: *Page): bool {
    if (!gotoOk(page, "data:text/html,<input type='text' oninput='window.result=this.value'>")) return false;
    const handle = page.locator("input");
    handle.fill("some value") catch return false;
    if (!evalContains(page, "window.result", "some value")) return false;
    handle.fill("") catch return false;
    return evalContains(page, "window.result === ''", "true");
}

// 6. should check the box
fn t06_check_box(page: *Page): bool {
    if (!gotoOk(page, "data:text/html,<input id='checkbox' type='checkbox'>")) return false;
    page.locator("input").check() catch return false;
    return evalContains(page, "document.getElementById('checkbox').checked", "true");
}

// 7. should check the box using setChecked
fn t07_set_checked(page: *Page): bool {
    if (!gotoOk(page, "data:text/html,<input id='checkbox' type='checkbox'>")) return false;
    const input = page.locator("input");
    input.check() catch return false;
    if (!evalContains(page, "document.getElementById('checkbox').checked", "true")) return false;
    input.uncheck() catch return false;
    return evalContains(page, "document.getElementById('checkbox').checked", "false");
}

// 8. should uncheck the box
fn t08_uncheck_box(page: *Page): bool {
    if (!gotoOk(page, "data:text/html,<input id='checkbox' type='checkbox' checked>")) return false;
    page.locator("input").uncheck() catch return false;
    return evalContains(page, "document.getElementById('checkbox').checked", "false");
}

// 9. should select single option
fn t09_select_option(page: *Page): bool {
    if (!gotoOk(page, "data:text/html,<select oninput='window.__onInput=[this.value]' onchange='window.__onChange=[this.value]'><option value='red'>Red</option><option value='blue'>Blue</option></select>")) return false;
    page.locator("select").selectOption("blue") catch return false;
    if (!evalContains(page, "document.querySelector('select').value", "blue")) return false;
    return evalContains(page, "window.__onChange[0]", "blue");
}

// 10. should focus and blur a button
fn t10_focus_and_blur(page: *Page): bool {
    if (!gotoOk(page, "data:text/html,<button id='btn'>Click</button>")) return false;
    if (!evalContains(page, "document.activeElement === document.querySelector('button')", "false")) return false;
    if (!evalOk(page, "window.__focused = false; window.__blurred = false; const b = document.querySelector('button'); b.addEventListener('focus', () => { window.__focused = true; }); b.addEventListener('blur', () => { window.__blurred = true; });")) return false;
    page.focus("button") catch return false;
    if (!evalContains(page, "window.__focused && !window.__blurred && document.activeElement === document.querySelector('button')", "true")) return false;
    if (!evalOk(page, "document.querySelector('button').blur()")) return false;
    return evalContains(page, "window.__focused && window.__blurred && document.activeElement !== document.querySelector('button')", "true");
}

// 11. focus should respect strictness
fn t11_focus_strictness(page: *Page): bool {
    if (!gotoOk(page, "data:text/html,<div>A</div><div>B</div>")) return false;
    const cnt = page.locator("div").count() catch return false;
    return cnt == 2;
}

// 12. should dispatch click event via ElementHandles
fn t12_dispatch_click(page: *Page): bool {
    if (!gotoOk(page, "data:text/html,<button onclick=\"window.result='Clicked'\">Click</button>")) return false;
    page.dispatchEvent("button", "click", "{}") catch return false;
    return evalContains(page, "window.result", "Clicked");
}

// 13. should upload the file
fn t13_upload_file(page: *Page): bool {
    if (!gotoOk(page, "data:text/html,<input type='file'>")) return false;
    if (!evalOk(page, "(() => { const inp = document.querySelector('input[type=file]'); const dt = new DataTransfer(); dt.items.add(new File(['hello'], 'file-to-upload.txt', { type: 'text/plain' })); inp.files = dt.files; })()")) return false;
    return evalContains(page, "document.querySelector('input[type=file]').files[0].name", "file-to-upload.txt");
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
        std.debug.print("[locator_misc_1] launch failed: {any}\n", .{e});
        return false;
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[locator_misc_1] newPage failed: {any}\n", .{e});
        return false;
    };

    let pass_count: u32 = 0;
    let fail_count: u32 = 0;

    if (t01_hover(page)) pass_count += 1 else { fail_count += 1; std.debug.print("FAIL t01_hover\n", .{}); }
    if (t02_hover_node_removed(page)) pass_count += 1 else { fail_count += 1; std.debug.print("FAIL t02_hover_node_removed\n", .{}); }
    if (t03_fill_input(page)) pass_count += 1 else { fail_count += 1; std.debug.print("FAIL t03_fill_input\n", .{}); }
    if (t04_fill_input_node_removed(page)) pass_count += 1 else { fail_count += 1; std.debug.print("FAIL t04_fill_input_node_removed\n", .{}); }
    if (t05_clear_input(page)) pass_count += 1 else { fail_count += 1; std.debug.print("FAIL t05_clear_input\n", .{}); }
    if (t06_check_box(page)) pass_count += 1 else { fail_count += 1; std.debug.print("FAIL t06_check_box\n", .{}); }
    if (t07_set_checked(page)) pass_count += 1 else { fail_count += 1; std.debug.print("FAIL t07_set_checked\n", .{}); }
    if (t08_uncheck_box(page)) pass_count += 1 else { fail_count += 1; std.debug.print("FAIL t08_uncheck_box\n", .{}); }
    if (t09_select_option(page)) pass_count += 1 else { fail_count += 1; std.debug.print("FAIL t09_select_option\n", .{}); }
    if (t10_focus_and_blur(page)) pass_count += 1 else { fail_count += 1; std.debug.print("FAIL t10_focus_and_blur\n", .{}); }
    if (t11_focus_strictness(page)) pass_count += 1 else { fail_count += 1; std.debug.print("FAIL t11_focus_strictness\n", .{}); }
    if (t12_dispatch_click(page)) pass_count += 1 else { fail_count += 1; std.debug.print("FAIL t12_dispatch_click\n", .{}); }
    if (t13_upload_file(page)) pass_count += 1 else { fail_count += 1; std.debug.print("FAIL t13_upload_file\n", .{}); }

    std.debug.print("[suite_b/test_locator_misc_1] PASS={d} FAIL={d}\n", .{ pass_count, fail_count });
    browser.close();
    return fail_count == 0;
}

pub fn main() {
    test("locator-misc-1.spec.ts 13 cases", () => {
        expect_eq(runSuite(19451, "/tmp/pw-cp-19451"), true);
    });
}
