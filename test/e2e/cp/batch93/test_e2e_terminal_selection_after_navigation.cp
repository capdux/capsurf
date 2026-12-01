import {
    CdpClient,
    checkCase,
    shouldRunCase,
    appendUrlEncoded,
    extractJsonString,
    extractJsonNumber,
} from "./batch93_helpers";

struct RectInfo {
    cell_w: f64,
    left: f64,
    y: f64,
}

fn unescapeJsonString(src: []const u8, dst: []u8): []const u8 {
    let ui: usize = 0;
    let i: usize = 0;
    while (i < src.len && ui < dst.len) : (i += 1) {
        if (src[i] == '\\' && i + 1 < src.len && src[i + 1] == '"') {
            dst[ui] = '"';
            ui += 1;
            i += 1;
        } else {
            dst[ui] = src[i];
            ui += 1;
        }
    }
    return dst[0..ui];
}

fn parseRectInfo(res: []const u8): RectInfo? {
    const val = extractJsonString(res, "value") orelse return null;
    let unesc: [512]u8 = undefined;
    const json = unescapeJsonString(val, &unesc);
    const cell_w = extractJsonNumber(json, "cellW") orelse return null;
    const left = extractJsonNumber(json, "left") orelse return null;
    const y = extractJsonNumber(json, "y") orelse return null;
    return RectInfo{ cell_w: cell_w, left: left, y: y };
}

struct Center {
    x: f64,
    y: f64,
}

fn parseCenter(res: []const u8): Center? {
    const val = extractJsonString(res, "value") orelse return null;
    let unesc: [256]u8 = undefined;
    const json = unescapeJsonString(val, &unesc);
    const x = extractJsonNumber(json, "x") orelse return null;
    const y = extractJsonNumber(json, "y") orelse return null;
    return Center{ x: x, y: y };
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_terminal_selection_after_navigation] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a drag selection is readable after link navigation")) {
        let ok = client.ensureLifecycleEnabled();

        let dest_buf: std.ArrayList(u8) = .empty;
        defer dest_buf.deinit(alloc);
        let src_buf: std.ArrayList(u8) = .empty;
        defer src_buf.deinit(alloc);
        let url_buf: std.ArrayList(u8) = .empty;
        defer url_buf.deinit(alloc);

        if (ok) {
            dest_buf.appendSlice(alloc, "data:text/html,") catch { ok = false; };
            if (ok) {
                appendUrlEncoded(alloc, *dest_buf, "<!doctype html><p id=target>zero one two three four</p>") catch { ok = false; };
            }
        }
        if (ok) {
            src_buf.appendSlice(alloc, "<!doctype html><a id=next href=\"") catch { ok = false; };
            if (ok) src_buf.appendSlice(alloc, dest_buf.items) catch { ok = false; };
            if (ok) src_buf.appendSlice(alloc, "\">next</a>") catch { ok = false; };
        }
        if (ok) {
            url_buf.appendSlice(alloc, "data:text/html,") catch { ok = false; };
            if (ok) appendUrlEncoded(alloc, *url_buf, src_buf.items) catch { ok = false; };
            if (ok) url_buf.appendSlice(alloc, "?ks_tty_css=1&ks_tty_cell=8x17") catch { ok = false; };
        }

        if (ok) {
            ok = client.gotoLoad(url_buf.items, 15000);
        }

        let start_idx: usize = 0;
        if (ok) {
            start_idx = client.events.items.len;
            const c_res = client.evaluate(
                "(() => { const el = document.querySelector('#next'); if (!el) return null; const r = el.getBoundingClientRect(); return JSON.stringify({ x: r.left + r.width / 2, y: r.top + r.height / 2 }); })()",
            ) catch "";
            defer if (c_res.len > 0) alloc.free(c_res);
            if (pt := parseCenter(c_res)) {
                const cx = pt.x;
                const cy = pt.y;
                ok = client.dispatchMouse("mouseMoved", cx, cy, "", 0, 0) &&
                    client.dispatchMouse("mousePressed", cx, cy, "left", 1, 1) &&
                    client.dispatchMouse("mouseReleased", cx, cy, "left", 0, 1);
            } else {
                ok = false;
            }
        }

        if (ok) {
            ok = client.waitForLifecycleFrom(start_idx, "load", 15000);
        }

        if (ok) {
            const rect_res = client.evaluate(
                "(() => {" ++
                "  const r = document.querySelector('#target').getBoundingClientRect();" ++
                "  const internals = Reflect.get(globalThis, Symbol.for('kitesurf.internals'));" ++
                "  return JSON.stringify({" ++
                "    cellW: (typeof internals === 'object' && internals !== null) ? Reflect.get(internals, 'ttyCellWidth') : undefined," ++
                "    left: r.left," ++
                "    y: r.top + r.height / 2" ++
                "  });" ++
                "})()",
            ) catch "";
            defer if (rect_res.len > 0) alloc.free(rect_res);

            if (ri := parseRectInfo(rect_res)) {
                if (ri.cell_w == 8.0) {
                    const cw = ri.cell_w;
                    const sx = ri.left + 5.0 * cw + cw / 2.0;
                    const ex = ri.left + 11.0 * cw + cw / 2.0;
                    const sy = ri.y;
                    ok = client.dispatchMouse("mouseMoved", sx, sy, "", 0, 0) &&
                        client.dispatchMouse("mousePressed", sx, sy, "left", 1, 1) &&
                        client.dispatchMouse("mouseMoved", ex, sy, "left", 1, 0);
                    if (ok) {
                        const sel_ok = client.evalTrue("String(getSelection()) === 'one two'");
                        * = client.dispatchMouse("mouseReleased", ex, sy, "left", 0, 1);
                        ok = sel_ok;
                    }
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }

        checkCase(
            "e2e_terminal_selection_after_navigation",
            *passed,
            *failed,
            "a drag selection is readable after link navigation",
            ok,
        );
    }

    std.debug.print("[e2e_terminal_selection_after_navigation] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
