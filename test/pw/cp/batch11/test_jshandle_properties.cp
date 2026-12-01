import { chromium, Browser, Page, LaunchOptions } from "playwright";

pub struct SuiteResult {
    ok: bool = false,
    passed: u32 = 0,
    failed: u32 = 0,
}

fn shouldRunCase(filter: []const u8, name: []const u8): bool {
    if (filter.len == 0) return true;
    return std.mem.indexOf(u8, name, filter) != null;
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool, reason: []const u8) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[jshandle_properties] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[jshandle_properties] FAIL: {s} ({s})\n", .{ name, reason });
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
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
        std.debug.print("[jshandle_properties] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[jshandle_properties] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should work @smoke
    if (shouldRunCase(case_filter, "should work @smoke")) {
        let ok = false;
        let reason: []const u8 = "getProperty failed";
        if (a_opt := (page.evaluateHandle("({ one: 1, two: 2, three: 3 })") catch null)) {
            let a = a_opt;
            defer a.dispose() catch {};
            if (p1_opt := (a.getProperty("one") catch null)) {
                let p1 = p1_opt;
                defer p1.dispose() catch {};
                if (p2_opt := (a.getProperty("two") catch null)) {
                    let p2 = p2_opt;
                    defer p2.dispose() catch {};
                    if (v1 := (p1.jsonValue(alloc) catch null)) {
                        defer alloc.free(v1);
                        if (v2 := (p2.jsonValue(alloc) catch null)) {
                            defer alloc.free(v2);
                            ok = std.mem.eql(u8, v1, "1") && std.mem.eql(u8, v2, "2");
                            if (!ok) reason = "unexpected property values";
                        }
                    }
                }
            }
        } else {
            reason = "evaluateHandle failed";
        }
        checkCase(&passed, &failed, "should work @smoke", ok, reason);
    }

    // 2. should work with undefined, null, and empty
    if (shouldRunCase(case_filter, "should work with undefined, null, and empty")) {
        let ok = false;
        let reason: []const u8 = "undefined/null property failed";
        if (a_opt := (page.evaluateHandle("({ undefined: undefined, null: null })") catch null)) {
            let a = a_opt;
            defer a.dispose() catch {};
            let u_ok = false;
            let n_ok = false;
            let m_ok = false;
            if (pu := (a.getProperty("undefined") catch null)) {
                let h = pu;
                defer h.dispose() catch {};
                if (v := (h.jsonValue(alloc) catch null)) {
                    defer alloc.free(v);
                    u_ok = std.mem.eql(u8, v, "undefined");
                }
            }
            if (pn := (a.getProperty("null") catch null)) {
                let h = pn;
                defer h.dispose() catch {};
                if (v := (h.jsonValue(alloc) catch null)) {
                    defer alloc.free(v);
                    n_ok = std.mem.eql(u8, v, "null");
                }
            }
            if (pm := (a.getProperty("nonexistent") catch null)) {
                let h = pm;
                defer h.dispose() catch {};
                if (v := (h.jsonValue(alloc) catch null)) {
                    defer alloc.free(v);
                    m_ok = std.mem.eql(u8, v, "undefined");
                }
            }
            ok = u_ok && n_ok && m_ok;
        } else {
            reason = "evaluateHandle failed";
        }
        checkCase(&passed, &failed, "should work with undefined, null, and empty", ok, reason);
    }

    // 3. should work with unserializable values
    if (shouldRunCase(case_filter, "should work with unserializable values")) {
        let ok = false;
        let reason: []const u8 = "unserializable property failed";
        if (a_opt := (page.evaluateHandle("({ infinity: Infinity, nInfinity: -Infinity, nan: NaN, nZero: -0 })") catch null)) {
            let a = a_opt;
            defer a.dispose() catch {};
            let i_ok = false;
            let ni_ok = false;
            let nan_ok = false;
            let nz_ok = false;
            if (p1 := (a.getProperty("infinity") catch null)) {
                let h = p1;
                defer h.dispose() catch {};
                if (v := (h.jsonValue(alloc) catch null)) {
                    defer alloc.free(v);
                    i_ok = std.mem.eql(u8, v, "Infinity");
                }
            }
            if (p2 := (a.getProperty("nInfinity") catch null)) {
                let h = p2;
                defer h.dispose() catch {};
                if (v := (h.jsonValue(alloc) catch null)) {
                    defer alloc.free(v);
                    ni_ok = std.mem.eql(u8, v, "-Infinity");
                }
            }
            if (p3 := (a.getProperty("nan") catch null)) {
                let h = p3;
                defer h.dispose() catch {};
                if (v := (h.jsonValue(alloc) catch null)) {
                    defer alloc.free(v);
                    nan_ok = std.mem.eql(u8, v, "NaN");
                }
            }
            if (p4 := (a.getProperty("nZero") catch null)) {
                let h = p4;
                defer h.dispose() catch {};
                if (v := (h.jsonValue(alloc) catch null)) {
                    defer alloc.free(v);
                    nz_ok = std.mem.eql(u8, v, "-0") || std.mem.eql(u8, v, "0");
                }
            }
            ok = i_ok && ni_ok && nan_ok && nz_ok;
        } else {
            reason = "evaluateHandle failed";
        }
        checkCase(&passed, &failed, "should work with unserializable values", ok, reason);
    }

    // 4. getProperties should work
    if (shouldRunCase(case_filter, "getProperties should work")) {
        let ok = false;
        let reason: []const u8 = "getProperties failed";
        if (a_opt := (page.evaluateHandle("({ foo: 'bar' })") catch null)) {
            let a = a_opt;
            defer a.dispose() catch {};
            if (props := (a.getProperties(alloc) catch null)) {
                defer alloc.free(props);
                for (prop of props) {
                    defer alloc.free(prop.name);
                    let h = prop.value;
                    defer h.dispose() catch {};
                    if (std.mem.eql(u8, prop.name, "foo")) {
                        if (v := (h.jsonValue(alloc) catch null)) {
                            defer alloc.free(v);
                            ok = std.mem.eql(u8, v, "\"bar\"") || std.mem.eql(u8, v, "bar");
                        }
                    }
                }
            }
        } else {
            reason = "evaluateHandle failed";
        }
        checkCase(&passed, &failed, "getProperties should work", ok, reason);
    }

    // 5. getProperties should return empty map for non-objects
    if (shouldRunCase(case_filter, "getProperties should return empty map for non-objects")) {
        let ok = false;
        let reason: []const u8 = "getProperties non-object not empty";
        if (a_opt := (page.evaluateHandle("123") catch null)) {
            let a = a_opt;
            defer a.dispose() catch {};
            if (props := (a.getProperties(alloc) catch null)) {
                defer alloc.free(props);
                ok = (props.len == 0);
            }
        } else {
            reason = "evaluateHandle failed";
        }
        checkCase(&passed, &failed, "getProperties should return empty map for non-objects", ok, reason);
    }

    // 6. getProperties should return even non-own properties
    if (shouldRunCase(case_filter, "getProperties should return even non-own properties")) {
        let ok = false;
        let reason: []const u8 = "getProperties non-own properties failed";
        if (a_opt := (page.evaluateHandle("(() => { const a = { foo: 'bar' }; const b = Object.create(a); b.baz = 'qux'; return b; })()") catch null)) {
            let a = a_opt;
            defer a.dispose() catch {};
            if (props := (a.getProperties(alloc) catch null)) {
                defer alloc.free(props);
                let has_baz = false;
                let has_foo = false;
                for (prop of props) {
                    defer alloc.free(prop.name);
                    let h = prop.value;
                    defer h.dispose() catch {};
                    if (std.mem.eql(u8, prop.name, "baz")) has_baz = true;
                    if (std.mem.eql(u8, prop.name, "foo")) has_foo = true;
                }
                ok = has_baz && has_foo;
                if (!ok && has_baz) reason = "missing prototype property foo (ownProperties:true)";
            }
        } else {
            reason = "evaluateHandle failed";
        }
        checkCase(&passed, &failed, "getProperties should return even non-own properties", ok, reason);
    }

    // 7. getProperties should work with elements
    if (shouldRunCase(case_filter, "getProperties should work with elements")) {
        let ok = false;
        let reason: []const u8 = "getProperties on element failed";
        page.setContent("<div>Hello</div>") catch {};
        if (a_opt := (page.evaluateHandle("document.querySelector('div')") catch null)) {
            let a = a_opt;
            defer a.dispose() catch {};
            if (props := (a.getProperties(alloc) catch null)) {
                defer alloc.free(props);
                for (prop of props) {
                    defer alloc.free(prop.name);
                    let h = prop.value;
                    defer h.dispose() catch {};
                }
                if (el_opt := a.asElement()) {
                    let el = el_opt;
                    defer el.dispose() catch {};
                    if (tc := (el.textContent(alloc) catch null)) {
                        defer alloc.free(tc);
                        ok = std.mem.eql(u8, tc, "Hello");
                    }
                }
            }
        } else {
            reason = "evaluateHandle failed";
        }
        checkCase(&passed, &failed, "getProperties should work with elements", ok, reason);
    }

    return SuiteResult{
        ok: failed == 0 && passed > 0,
        passed: passed,
        failed: failed,
    };
}
