import { test, expect_eq } from "cap:test";
import { chromium, Browser, Page, Response, LaunchOptions, GotoOptions } from "playwright";
import { MiniHttpServer } from "./mini_http";

@c {
    fn fopen(path: [*:0]const u8, mode: [*:0]const u8): *!?;
    fn fwrite(ptr: [*]const u8!, size: usize, nmemb: usize, stream: *!): usize;
    fn fclose(stream: *!): i32;
}

fn writeTempFile(path: [*:0]const u8, content: []const u8): bool {
    const fp = fopen(path, "w") orelse return false;
    defer * = fclose(fp);
    const written = unsafe { fwrite(content.ptr, 1, content.len, fp) };
    return written == content.len;
}

fn extractIntAfter(haystack: []const u8, key: []const u8): i64? {
    const pos = std.mem.indexOf(u8, haystack, key) ?? return null;
    let i = pos + key.len;
    while (i < haystack.len && (haystack[i] == ':' || haystack[i] == ' ')) : (i += 1) {}
    const start = i;
    while (i < haystack.len && haystack[i] >= '0' && haystack[i] <= '9') : (i += 1) {}
    if (i == start) return null;
    return std.fmt.parseInt(i64, haystack[start..i], 10) catch null;
}

fn extractStringAfter(haystack: []const u8, key: []const u8): ([]const u8)? {
    const pos = std.mem.indexOf(u8, haystack, key) ?? return null;
    let i = pos + key.len;
    while (i < haystack.len && haystack[i] != '"') : (i += 1) {}
    if (i >= haystack.len) return null;
    const start = i + 1;
    let j = start;
    while (j < haystack.len && haystack[j] != '"') : (j += 1) {}
    if (j >= haystack.len) return null;
    return haystack[start..j];
}

fn queryInputNodeId(page: *Page, selector: []const u8): i64? {
    let frame_buf: [4096]u8 = undefined;
    const doc_id = page.endpoint.sendCommand(page.session_id, "DOM.getDocument", "{\"depth\":-1}", &frame_buf) catch return null;
    const doc_resp = page.endpoint.takeResponse(doc_id) ?? return null;
    if (doc_resp.is_error) return null;
    const root_id = extractIntAfter(doc_resp.result_json, "\"nodeId\"") ?? return null;

    let q_buf: [256]u8 = undefined;
    const q_params = std.fmt.bufPrint(&q_buf, "{{\"nodeId\":{d},\"selector\":\"{s}\"}}", .{ root_id, selector }) catch return null;
    const q_id = page.endpoint.sendCommand(page.session_id, "DOM.querySelector", q_params, &frame_buf) catch return null;
    const q_resp = page.endpoint.takeResponse(q_id) ?? return null;
    if (q_resp.is_error) return null;
    return extractIntAfter(q_resp.result_json, "\"nodeId\"");
}

fn setInputFilesByNodeId(page: *Page, node_id: i64, file_path: []const u8): bool {
    let p_buf: [512]u8 = undefined;
    let frame_buf: [1024]u8 = undefined;
    const params = if (file_path.len > 0)
        std.fmt.bufPrint(&p_buf, "{{\"nodeId\":{d},\"files\":[\"{s}\"]}}", .{ node_id, file_path }) catch return false
    else
        std.fmt.bufPrint(&p_buf, "{{\"nodeId\":{d},\"files\":[]}}", .{node_id}) catch return false;
    const cmd_id = page.endpoint.sendCommand(page.session_id, "DOM.setFileInputFiles", params, &frame_buf) catch return false;
    if (resp := page.endpoint.takeResponse(cmd_id)) {
        return !resp.is_error;
    }
    return false;
}

fn setInputFilesByObjectId(page: *Page, object_id: []const u8, file_path: []const u8): bool {
    let p_buf: [512]u8 = undefined;
    let frame_buf: [1024]u8 = undefined;
    const params = std.fmt.bufPrint(&p_buf, "{{\"objectId\":\"{s}\",\"files\":[\"{s}\"]}}", .{ object_id, file_path }) catch return false;
    const cmd_id = page.endpoint.sendCommand(page.session_id, "DOM.setFileInputFiles", params, &frame_buf) catch return false;
    if (resp := page.endpoint.takeResponse(cmd_id)) {
        return !resp.is_error;
    }
    return false;
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[input_files_pending] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[input_files_pending] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 1000;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[input_files_pending] MiniHttpServer failed on port {d}\n", .{http_port});
        return false;
    }
    defer srv.stop();

    let path_z_buf: [128]u8 = undefined;
    const path_slice = std.fmt.bufPrint(&path_z_buf, "/tmp/pw-cp-upload-{d}.txt", .{port}) catch return false;
    path_z_buf[path_slice.len] = 0;
    const path_c: [*:0]const u8 = unsafe { @ptrCast(&path_z_buf) };
    if (!writeTempFile(path_c, "contents of the file")) {
        std.debug.print("[input_files_pending] failed to write temp file\n", .{});
        return false;
    }

    let upload_buf: [128]u8 = undefined;
    const upload_url = std.fmt.bufPrint(&upload_buf, "http://127.0.0.1:{d}/input/fileupload.html", .{http_port}) catch return false;
    let empty_buf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&empty_buf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch return false;

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[input_files_pending] launch error: {any}\n", .{e});
        return false;
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[input_files_pending] newPage error: {any}\n", .{e});
        return false;
    };

    // 1. should upload the file and read via FileReader
    {
        let ok = true;
        * = page.goto(upload_url, GotoOptions{}) catch { ok = false; };
        if (nid := queryInputNodeId(page, "input")) {
            if (!setInputFilesByNodeId(page, nid, path_slice)) ok = false;
            const fname = page.evaluate("document.querySelector('input').files[0].name") catch "";
            if (std.mem.indexOf(u8, fname, "pw-cp-upload-") == null) ok = false;
            const fsize = page.evaluate("document.querySelector('input').files[0].size") catch "";
            if (std.mem.indexOf(u8, fsize, "20") == null) ok = false;
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "1. should upload the file", ok);
    }

    // 2. should fire input and change events
    {
        let ok = true;
        page.setContent("<input id='inp' type='file'><script>const el = document.getElementById('inp'); window.__ev=[]; el.addEventListener('input', e => window.__ev.push(e.type)); el.addEventListener('change', e => window.__ev.push(e.type));</script>") catch { ok = false; };
        if (nid := queryInputNodeId(page, "input")) {
            if (!setInputFilesByNodeId(page, nid, path_slice)) ok = false;
            const evs = page.evaluate("JSON.stringify(window.__ev)") catch "";
            if (std.mem.indexOf(u8, evs, "input") == null || std.mem.indexOf(u8, evs, "change") == null) {
                std.debug.print("[input_files_pending] case2 evs={s}\n", .{evs});
                ok = false;
            }
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "2. should fire input and change events", ok);
    }

    // 3. should clear files when empty array is passed
    {
        let ok = true;
        if (nid := queryInputNodeId(page, "input")) {
            if (!setInputFilesByNodeId(page, nid, "")) ok = false;
            const len_res = page.evaluate("document.querySelector('input').files.length") catch "";
            if (std.mem.indexOf(u8, len_res, ":0") == null) {
                std.debug.print("[input_files_pending] case3 len_res={s}\n", .{len_res});
                ok = false;
            }
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "3. should clear files with empty array", ok);
    }

    // 4. input event.composed should be true and cross shadow dom boundary
    {
        let ok = true;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        page.setContent("<body><script>const div = document.createElement('div'); const sr = div.attachShadow({mode: 'open'}); sr.innerHTML = '<input type=file>'; document.body.appendChild(div); window.firedBodyEvents = []; window.firedEvents = []; for (const ev of ['input', 'change']) { document.body.addEventListener(ev, e => window.firedBodyEvents.push(e.type + ':' + e.composed), false); sr.querySelector('input').addEventListener(ev, e => window.firedEvents.push(e.type + ':' + e.composed), false); }</script></body>") catch { ok = false; };
        let frame_buf: [4096]u8 = undefined;
        const eval_id = page.endpoint.sendCommand(
            page.session_id,
            "Runtime.evaluate",
            "{\"expression\":\"document.querySelector('div').shadowRoot.querySelector('input')\",\"returnByValue\":false}",
            &frame_buf,
        ) catch 0;
        if (eval_id > 0) {
            if (resp := page.endpoint.takeResponse(eval_id)) {
                if (obj_id := extractStringAfter(resp.result_json, "\"objectId\"")) {
                    if (!setInputFilesByObjectId(page, obj_id, path_slice)) ok = false;
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
        if (ok) {
            const evs = page.evaluate("JSON.stringify(window.firedEvents)") catch "";
            const body_evs = page.evaluate("JSON.stringify(window.firedBodyEvents)") catch "";
            if (std.mem.indexOf(u8, evs, "input:true") == null || std.mem.indexOf(u8, evs, "change:false") == null) {
                std.debug.print("[input_files_pending] firedEvents={s}\n", .{evs});
                ok = false;
            }
            if (std.mem.indexOf(u8, body_evs, "input:true") == null) {
                std.debug.print("[input_files_pending] firedBodyEvents={s}\n", .{body_evs});
                ok = false;
            }
        }
        checkCase(&passed, &failed, "4. input event.composed true & crosses shadow DOM", ok);
    }

    browser.close();
    std.debug.print("[test_input_files_pending] PASS={d} FAIL={d}\n", .{ passed, failed });
    return failed == 0;
}

pub fn main() {
    test("page-set-input-files pending (4 cases)", () => {
        const ok = runSuite(19492, "/tmp/pw-cp-19492");
        expect_eq(ok, true);
    });
}
