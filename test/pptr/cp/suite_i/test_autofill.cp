import {
    Puppeteer,
    LaunchOptions,
    GoToOptions,
    EvaluateResult,
    AutofillAddress,
} from "puppeteer";
import { MiniHttpServer } from "./mini_http.cp";

const EXEC_PATH: []const u8 = "/data/dev/capsurf/bin_dev/main";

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
        std.debug.print("[autofill] FAIL: {s}\n", .{name});
        failed.* += 1;
    }
}

pub fn runAutofillSuite(port: u16, http_port: u16, user_data_dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let http_srv = MiniHttpServer.start(http_port) catch {
        return SuiteResult{ passed: 0, failed: 2 };
    };
    defer http_srv.stop();

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: EXEC_PATH,
        remote_debugging_port: port,
        user_data_dir: user_data_dir,
    }) catch return SuiteResult{ passed: 0, failed: 2 };
    defer browser.deinit();

    let page = browser.newPage() catch return SuiteResult{ passed: 0, failed: 2 };

    let url_buf1: [128]u8 = undefined;
    let url_buf2: [128]u8 = undefined;
    const cc_url = std.fmt.bufPrint(&url_buf1, "http://127.0.0.1:{d}/credit-card.html", .{http_port}) catch "";
    const addr_url = std.fmt.bufPrint(&url_buf2, "http://127.0.0.1:{d}/address.html", .{http_port}) catch "";
    let ebuf: [512]u8 = undefined;

    // 1. ElementHandle.autofill should fill out a credit card
    if (matchCase(case_filter, "credit card")) {
        page.goto(cc_url, GoToOptions{}) catch {};
        let found = false;
        if (el := page.waitForSelector("#name", .{}) catch null) {
            let mut_el = el;
            let filled = true;
            mut_el.autofillCard(AutofillAddress{
                credit_card_number: "4444444444444444",
                credit_card_name: "John Smith",
                credit_card_expiry_month: "01",
                credit_card_expiry_year: "2030",
                credit_card_cvc: "123",
            }) catch {
                filled = false;
            };
            found = filled;
        }
        const r = page.evaluate("Array.from(document.querySelectorAll('input')).map(e => e.value).join(',')", &ebuf) catch EvaluateResult{};
        const ok = found && std.mem.eql(u8, r.value_json, "\"John Smith,4444444444444444,01,2030,Submit\"");
        checkCase(ok, "1. ElementHandle.autofill should fill out a credit card", *passed, *failed);
    }

    // 2. ElementHandle.autofill should fill out an address
    if (matchCase(case_filter, "address")) {
        page.goto(addr_url, GoToOptions{}) catch {};
        let found = false;
        if (el := page.waitForSelector("#name", .{}) catch null) {
            let mut_el = el;
            let filled = true;
            mut_el.autofill("{\"address\":{\"fields\":[{\"name\":\"NAME_FULL\",\"value\":\"Jane Doe\"},{\"name\":\"ADDRESS_HOME_STREET_ADDRESS\",\"value\":\"123 Main St\"},{\"name\":\"ADDRESS_HOME_CITY\",\"value\":\"Anytown\"},{\"name\":\"ADDRESS_HOME_ZIP\",\"value\":\"12345\"}]}}") catch {
                filled = false;
            };
            found = filled;
        }
        const r = page.evaluate("Array.from(document.querySelectorAll('input')).map(e => e.value).join(',')", &ebuf) catch EvaluateResult{};
        const ok = found && std.mem.eql(u8, r.value_json, "\"Jane Doe,123 Main St,Anytown,12345,Submit\"");
        checkCase(ok, "2. ElementHandle.autofill should fill out an address", *passed, *failed);
    }

    return SuiteResult{ passed: passed, failed: failed };
}
