import {
    Puppeteer,
    Browser,
    Page,
    FileChooser,
    PuppeteerError,
    LaunchOptions,
    GoToOptions,
    EvaluateResult,
} from "puppeteer";
import { MiniHttpServer } from "./mini_http.cp";

@c {
    fn open(path: [*:0]const u8, flags: i32, mode: u32): i32;
    fn write(fd: i32, buf: *const u8!, count: usize): isize;
    fn close(fd: i32): i32;
    fn unlink(path: [*:0]const u8): i32;
}

const EXEC_PATH: []const u8 = "/data/dev/capsurf/bin_dev/main";
const UPLOAD_FILE_PATH: cstring = "/tmp/pptr-cp-19722-upload.txt";
const UPLOAD_FILE_SLICE: []const u8 = "/tmp/pptr-cp-19722-upload.txt";

pub struct SuiteResult {
    passed: u32 = 0,
    failed: u32 = 0,
}

fn matchCase(filter: []const u8, name: []const u8): bool {
    if (filter.len == 0) return true;
    return std.mem.indexOf(u8, name, filter) != null;
}

fn checkCase(ok: bool, name: []const u8, passed: *u32, failed: *u32) {
    if (ok) {
        passed.* += 1;
    } else {
        std.debug.print("[input] FAIL: {s}\n", .{name});
        failed.* += 1;
    }
}

fn createTempUploadFile(): bool {
    const fd = open(UPLOAD_FILE_PATH, 577, 0o644); // O_WRONLY | O_CREAT | O_TRUNC
    if (fd < 0) return false;
    const data = "contents of the file";
    const n = unsafe { write(fd, &data[0], data.len) };
    * = close(fd);
    return n == @as(isize, @intCast(data.len));
}

pub fn runInputSuite(port: u16, http_port: u16, user_data_dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    * = createTempUploadFile();
    defer * = unlink(UPLOAD_FILE_PATH);

    let http_srv = MiniHttpServer.start(http_port) catch {
        return SuiteResult{ passed: 0, failed: 8 };
    };
    defer http_srv.stop();

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: EXEC_PATH,
        remote_debugging_port: port,
        user_data_dir: user_data_dir,
    }) catch return SuiteResult{ passed: 0, failed: 8 };
    defer browser.deinit();

    let page = browser.newPage() catch return SuiteResult{ passed: 0, failed: 8 };

    // 1. Page.waitForFileChooser: should work when file input is attached to DOM
    if (matchCase(case_filter, "attached to DOM")) {
        let ok = false;
        if ((page.setContent("<input type='file' />") catch null) != null) {
            const fc_opt = page.waitForFileChooser(1000) catch null;
            if (fc := fc_opt) {
                if (!fc.isHandled()) ok = true;
            }
        }
        checkCase(ok, "1. waitForFileChooser when file input attached to DOM", *passed, *failed);
    }

    // 2. FileChooser.accept: should accept single file
    if (matchCase(case_filter, "accept single file")) {
        let ok = false;
        let ubuf: [128]u8 = undefined;
        const url = std.fmt.bufPrint(&ubuf, "http://127.0.0.1:{d}/input/fileupload.html", .{http_port}) catch "";
        if (url.len > 0 && (page.goto(url, GoToOptions{}) catch null) != null) {
            let fc_opt = page.waitForFileChooser(1000) catch null;
            if (*fc := fc_opt) {
                const paths: [1][]const u8 = [UPLOAD_FILE_SLICE];
                if ((fc.accept(&paths) catch null) != null) {
                    let ebuf: [256]u8 = undefined;
                    const ev = page.evaluate("document.querySelector('input').files.length + ':' + document.querySelector('input').files[0].name", &ebuf) catch EvaluateResult{};
                    if (!ev.has_exception && std.mem.indexOf(u8, ev.value_json, "1:pptr-cp-19722-upload.txt") != null) {
                        ok = true;
                    }
                }
            }
        }
        checkCase(ok, "2. FileChooser.accept single file", *passed, *failed);
    }

    // 3. FileChooser.accept: should reset selected files with empty file list
    if (matchCase(case_filter, "reset selected files")) {
        let ok = false;
        if ((page.setContent("<input type='file' />") catch null) != null) {
            let fc1_opt = page.waitForFileChooser(1000) catch null;
            if (*fc1 := fc1_opt) {
                const paths: [1][]const u8 = [UPLOAD_FILE_SLICE];
                * = fc1.accept(&paths) catch {};
                let fc2_opt = page.waitForFileChooser(1000) catch null;
                if (*fc2 := fc2_opt) {
                    const empty_paths: [0][]const u8 = [];
                    if ((fc2.accept(empty_paths[0..0]) catch null) != null) {
                        let ebuf: [64]u8 = undefined;
                        const ev = page.evaluate("document.querySelector('input').files.length", &ebuf) catch EvaluateResult{};
                        if (!ev.has_exception && std.mem.eql(u8, ev.value_json, "0")) {
                            ok = true;
                        }
                    }
                }
            }
        }
        checkCase(ok, "3. FileChooser.accept reset with empty file list", *passed, *failed);
    }

    // 4. FileChooser.accept: should succeed even for non-existent files
    if (matchCase(case_filter, "non-existent files")) {
        let ok = false;
        if ((page.setContent("<input type='file' />") catch null) != null) {
            let fc_opt = page.waitForFileChooser(1000) catch null;
            if (*fc := fc_opt) {
                const paths: [1][]const u8 = ["file-does-not-exist.txt"];
                if ((fc.accept(&paths) catch null) != null) {
                    ok = fc.isHandled();
                }
            }
        }
        checkCase(ok, "4. FileChooser.accept non-existent files", *passed, *failed);
    }

    // 5. FileChooser.accept: should fail when accepting file chooser twice
    if (matchCase(case_filter, "accepting file chooser twice")) {
        let ok = false;
        if ((page.setContent("<input type='file' />") catch null) != null) {
            let fc_opt = page.waitForFileChooser(1000) catch null;
            if (*fc := fc_opt) {
                const empty_paths: [0][]const u8 = [];
                * = fc.accept(empty_paths[0..0]) catch {};
                let second_failed = false;
                fc.accept(empty_paths[0..0]) catch |e| {
                    if (e == PuppeteerError.InvalidArgument) second_failed = true;
                };
                ok = second_failed;
            }
        }
        checkCase(ok, "5. FileChooser.accept fails when called twice", *passed, *failed);
    }

    // 6. FileChooser.cancel: should cancel dialog and fail when canceling twice
    if (matchCase(case_filter, "cancel")) {
        let ok = false;
        if ((page.setContent("<input type='file' />") catch null) != null) {
            let fc_opt = page.waitForFileChooser(1000) catch null;
            if (*fc := fc_opt) {
                if ((fc.cancel() catch null) != null) {
                    let second_failed = false;
                    fc.cancel() catch |e| {
                        if (e == PuppeteerError.InvalidArgument) second_failed = true;
                    };
                    if (second_failed && fc.isHandled()) ok = true;
                }
            }
        }
        checkCase(ok, "6. FileChooser.cancel & fail on second cancel", *passed, *failed);
    }

    // 7. FileChooser.isMultiple: should work for single file pick
    if (matchCase(case_filter, "single file pick")) {
        let ok = false;
        if ((page.setContent("<input type='file' />") catch null) != null) {
            const fc_opt = page.waitForFileChooser(1000) catch null;
            if (fc := fc_opt) {
                if (!fc.isMultiple()) ok = true;
            }
        }
        checkCase(ok, "7. FileChooser.isMultiple false for single file", *passed, *failed);
    }

    // 8. FileChooser.isMultiple: should work for multiple
    if (matchCase(case_filter, "multiple")) {
        let ok = false;
        if ((page.setContent("<input multiple type='file' />") catch null) != null) {
            const fc_opt = page.waitForFileChooser(1000) catch null;
            if (fc := fc_opt) {
                if (fc.isMultiple()) ok = true;
            }
        }
        checkCase(ok, "8. FileChooser.isMultiple true for multiple", *passed, *failed);
    }

    return SuiteResult{ passed: passed, failed: failed };
}
