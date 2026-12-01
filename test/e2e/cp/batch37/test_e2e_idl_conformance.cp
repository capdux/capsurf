import {
    CdpClient,
    checkCase,
    shouldRunCase,
    readFileAlloc,
    openLocalServerSocket,
    pollAccept,
    readFd,
    writeAllFd,
    closeFd,
} from "./batch37_helpers";

struct IdlServerCtx {
    listen_fd: i32,
    body: []const u8,
    stop: bool = false,
}

fn idlServerThread(ctx: *IdlServerCtx) {
    let req_buf: [4096]u8 = undefined;
    let count: u32 = 0;
    while (!ctx.stop && count < 16) {
        const cfd = pollAccept(ctx.listen_fd, 50);
        if (cfd < 0) continue;
        count += 1;
        * = readFd(cfd, &req_buf);
        let hdr_buf: [256]u8 = undefined;
        const hdr = std.fmt.bufPrint(
            &hdr_buf,
            "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\nContent-Length: {d}\r\n\r\n",
            .{ctx.body.len},
        ) catch "";
        writeAllFd(cfd, hdr);
        writeAllFd(cfd, ctx.body);
        closeFd(cfd);
    }
}

fn strLessThan(_ctx: void, a: []const u8, b: []const u8): bool {
    * = _ctx;
    return std.mem.lessThan(u8, a, b);
}

fn jsonBool(obj: std.json.ObjectMap, key: []const u8): bool {
    const v = obj.get(key) orelse return false;
    if (v == .bool) return v.bool;
    return false;
}

fn jsonStr(obj: std.json.ObjectMap, key: []const u8): ([]const u8)? {
    const v = obj.get(key) orelse return null;
    if (v == .string) return v.string;
    return null;
}

fn jsonInt(obj: std.json.ObjectMap, key: []const u8): i64? {
    const v = obj.get(key) orelse return null;
    if (v == .integer) return v.integer;
    return null;
}

fn hasSetter(attr_obj: std.json.ObjectMap): bool {
    if (!jsonBool(attr_obj, "readonly")) return true;
    if (attr_obj.get("putForwards") != null) return true;
    if (attr_obj.get("replaceable") != null) return true;
    if (jsonBool(attr_obj, "lenientSetter")) return true;
    return false;
}

fn pushGap(alloc: std.mem.Allocator, gaps: *std.ArrayList([]const u8), msg: []const u8)! {
    const dup = alloc.dupe(u8, msg)?;
    gaps.append(alloc, dup)?;
}

fn gradeConstant(
    alloc: std.mem.Allocator,
    gaps: *std.ArrayList([]const u8),
    where: []const u8,
    seen_val: (std.json.Value)?,
    expected: std.json.Value,
)! {
    const sv = seen_val orelse {
        const m = std.fmt.allocPrint(alloc, "{s}: missing constant", .{where})?;
        gaps.append(alloc, m)?;
        return;
    };
    if (sv != .object) {
        const m = std.fmt.allocPrint(alloc, "{s}: missing constant", .{where})?;
        gaps.append(alloc, m)?;
        return;
    }
    const k = jsonStr(sv.object, "k") orelse "-";
    if (std.mem.eql(u8, k, "-")) {
        const m = std.fmt.allocPrint(alloc, "{s}: missing constant", .{where})?;
        gaps.append(alloc, m)?;
    } else if (std.mem.eql(u8, k, "i")) {
        const m = std.fmt.allocPrint(alloc, "{s}: inherited, not own", .{where})?;
        gaps.append(alloc, m)?;
    } else if (std.mem.eql(u8, k, "a")) {
        const m = std.fmt.allocPrint(alloc, "{s}: accessor, expected a data property", .{where})?;
        gaps.append(alloc, m)?;
    } else {
        const v_opt = sv.object.get("v");
        let val_eq = false;
        if (vv := v_opt) {
            if (expected == .integer && vv == .integer) {
                val_eq = (vv.integer == expected.integer);
            } else if (expected == .bool && vv == .bool) {
                val_eq = (vv.bool == expected.bool);
            }
        }
        if (!val_eq) {
            const m = std.fmt.allocPrint(alloc, "{s}: value mismatch", .{where})?;
            gaps.append(alloc, m)?;
        }
        if (jsonBool(sv.object, "w") || jsonBool(sv.object, "c") || !jsonBool(sv.object, "e")) {
            const m = std.fmt.allocPrint(alloc, "{s}: expected non-writable, enumerable, non-configurable", .{where})?;
            gaps.append(alloc, m)?;
        }
    }
}

fn gradeAttribute(
    alloc: std.mem.Allocator,
    gaps: *std.ArrayList([]const u8),
    where: []const u8,
    seen_val: (std.json.Value)?,
    attr_obj: std.json.ObjectMap,
)! {
    const sv = seen_val orelse {
        const m = std.fmt.allocPrint(alloc, "{s}: missing attribute", .{where})?;
        gaps.append(alloc, m)?;
        return;
    };
    if (sv != .object) {
        const m = std.fmt.allocPrint(alloc, "{s}: missing attribute", .{where})?;
        gaps.append(alloc, m)?;
        return;
    }
    const k = jsonStr(sv.object, "k") orelse "-";
    if (std.mem.eql(u8, k, "-")) {
        const m = std.fmt.allocPrint(alloc, "{s}: missing attribute", .{where})?;
        gaps.append(alloc, m)?;
        return;
    }
    if (std.mem.eql(u8, k, "i")) {
        const m = std.fmt.allocPrint(alloc, "{s}: inherited, not own", .{where})?;
        gaps.append(alloc, m)?;
        return;
    }
    if (std.mem.eql(u8, k, "d")) {
        const m = std.fmt.allocPrint(alloc, "{s}: data property, expected an accessor", .{where})?;
        gaps.append(alloc, m)?;
        return;
    }
    if (!jsonBool(sv.object, "g")) {
        const m = std.fmt.allocPrint(alloc, "{s}: no getter", .{where})?;
        gaps.append(alloc, m)?;
    }
    const want_setter = hasSetter(attr_obj);
    const got_setter = jsonBool(sv.object, "s");
    if (want_setter && !got_setter) {
        const m = std.fmt.allocPrint(alloc, "{s}: no setter", .{where})?;
        gaps.append(alloc, m)?;
    }
    if (!want_setter && got_setter) {
        const m = std.fmt.allocPrint(alloc, "{s}: has a setter, expected readonly", .{where})?;
        gaps.append(alloc, m)?;
    }
    if (!jsonBool(sv.object, "e")) {
        const m = std.fmt.allocPrint(alloc, "{s}: not enumerable", .{where})?;
        gaps.append(alloc, m)?;
    }
}

fn gradeOperation(
    alloc: std.mem.Allocator,
    gaps: *std.ArrayList([]const u8),
    where: []const u8,
    seen_val: (std.json.Value)?,
    op_obj: std.json.ObjectMap,
)! {
    const sv = seen_val orelse {
        const m = std.fmt.allocPrint(alloc, "{s}: missing operation", .{where})?;
        gaps.append(alloc, m)?;
        return;
    };
    if (sv != .object) {
        const m = std.fmt.allocPrint(alloc, "{s}: missing operation", .{where})?;
        gaps.append(alloc, m)?;
        return;
    }
    const k = jsonStr(sv.object, "k") orelse "-";
    if (std.mem.eql(u8, k, "-")) {
        const m = std.fmt.allocPrint(alloc, "{s}: missing operation", .{where})?;
        gaps.append(alloc, m)?;
        return;
    }
    if (std.mem.eql(u8, k, "i")) {
        const m = std.fmt.allocPrint(alloc, "{s}: inherited, not own", .{where})?;
        gaps.append(alloc, m)?;
        return;
    }
    const t = jsonStr(sv.object, "t") orelse "";
    if (std.mem.eql(u8, k, "a") || !std.mem.eql(u8, t, "function")) {
        const m = std.fmt.allocPrint(alloc, "{s}: not a function", .{where})?;
        gaps.append(alloc, m)?;
        return;
    }
    const want_len = jsonInt(op_obj, "length") orelse 0;
    const got_len = jsonInt(sv.object, "l");
    if (got_len == null || got_len.? != want_len) {
        if (gl := got_len) {
            const m = std.fmt.allocPrint(alloc, "{s}: length is {d}, expected {d}", .{ where, gl, want_len })?;
            gaps.append(alloc, m)?;
        } else {
            const m = std.fmt.allocPrint(alloc, "{s}: length is undefined, expected {d}", .{ where, want_len })?;
            gaps.append(alloc, m)?;
        }
    }
    if (!jsonBool(sv.object, "e")) {
        const m = std.fmt.allocPrint(alloc, "{s}: not enumerable", .{where})?;
        gaps.append(alloc, m)?;
    }
}

fn gradeModel(
    alloc: std.mem.Allocator,
    model_arr: std.json.Array,
    report_obj: std.json.ObjectMap,
): std.ArrayList([]const u8)! {
    let gaps: std.ArrayList([]const u8) = .empty;
    errdefer {
        for (g of gaps.items) alloc.free(g);
        gaps.deinit(alloc);
    }

    const ifaces_val = report_obj.get("interfaces") orelse return error.InvalidReport;
    const globals_val = report_obj.get("globals") orelse return error.InvalidReport;
    if (ifaces_val != .object || globals_val != .object) return error.InvalidReport;
    const report_ifaces = ifaces_val.object;
    const report_globals = globals_val.object;

    for (item of model_arr.items) {
        if (item != .object) continue;
        const iface = item.object;
        if (jsonBool(iface, "global") || jsonBool(iface, "noInterfaceObject")) continue;

        const name = jsonStr(iface, "name") orelse continue;
        const is_callback = jsonBool(iface, "callback");

        const seen_opt = report_ifaces.get(name);
        if (seen_opt == null || seen_opt.? != .object) {
            const m = std.fmt.allocPrint(alloc, "{s}: missing interface", .{name})?;
            gaps.append(alloc, m)?;
            continue;
        }
        const seen = seen_opt.?.object;
        const seen_type = jsonStr(seen, "type") orelse "";
        const callback_obj = is_callback && std.mem.eql(u8, seen_type, "object");
        if (!std.mem.eql(u8, seen_type, "function") && !callback_obj) {
            const m = std.fmt.allocPrint(alloc, "{s}: missing interface", .{name})?;
            gaps.append(alloc, m)?;
            continue;
        }

        if (aliases := iface.get("windowAliases")) {
            if (aliases == .array) {
                for (a of aliases.array.items) {
                    if (a == .string) {
                        const gv = report_globals.get(a.string);
                        if (gv == null || gv.? != .string || !std.mem.eql(u8, gv.?.string, "function")) {
                            const m = std.fmt.allocPrint(alloc, "{s}: missing window alias of {s}", .{ a.string, name })?;
                            gaps.append(alloc, m)?;
                        }
                    }
                }
            }
        }
        if (factories := iface.get("factoryFunctions")) {
            if (factories == .array) {
                for (f of factories.array.items) {
                    if (f == .string) {
                        const gv = report_globals.get(f.string);
                        if (gv == null || gv.? != .string || !std.mem.eql(u8, gv.?.string, "function")) {
                            const m = std.fmt.allocPrint(alloc, "{s}: missing factory function for {s}", .{ f.string, name })?;
                            gaps.append(alloc, m)?;
                        }
                    }
                }
            }
        }

        const seen_consts = seen.get("constants");
        if (consts := iface.get("constants")) {
            if (consts == .object) {
                let it = consts.object.iterator();
                while (kv := it.next()) {
                    const where = std.fmt.allocPrint(alloc, "{s}.{s}", .{ name, kv.key_ptr.* })?;
                    defer alloc.free(where);
                    const sv = if (seen_consts != null && seen_consts.? == .object) seen_consts.?.object.get(kv.key_ptr.*) else null;
                    gradeConstant(alloc, *gaps, where, sv, kv.value_ptr.*)?;
                }
            }
        }

        if (is_callback) continue;

        const seen_name = jsonStr(seen, "name");
        if (seen_name == null || !std.mem.eql(u8, seen_name.?, name)) {
            if (sn := seen_name) {
                const m = std.fmt.allocPrint(alloc, "{s}: name is \"{s}\"", .{ name, sn })?;
                gaps.append(alloc, m)?;
            } else {
                const m = std.fmt.allocPrint(alloc, "{s}: name is null", .{name})?;
                gaps.append(alloc, m)?;
            }
        }

        const want_len = jsonInt(iface, "length") orelse 0;
        const got_len = jsonInt(seen, "length");
        if (got_len == null || got_len.? != want_len) {
            if (gl := got_len) {
                const m = std.fmt.allocPrint(alloc, "{s}: length is {d}, expected {d}", .{ name, gl, want_len })?;
                gaps.append(alloc, m)?;
            } else {
                const m = std.fmt.allocPrint(alloc, "{s}: length is null, expected {d}", .{ name, want_len })?;
                gaps.append(alloc, m)?;
            }
        }

        const parent_name = jsonStr(iface, "parent");
        if (!jsonBool(seen, "objectParent")) {
            const p = parent_name orelse "Function.prototype";
            const m = std.fmt.allocPrint(alloc, "{s}: interface object does not inherit from {s}", .{ name, p })?;
            gaps.append(alloc, m)?;
        }

        const seen_static_attrs = seen.get("staticAttributes");
        if (sattrs := iface.get("staticAttributes")) {
            if (sattrs == .object) {
                let it = sattrs.object.iterator();
                while (kv := it.next()) {
                    if (kv.value_ptr.* == .object && !jsonBool(kv.value_ptr.object, "unforgeable")) {
                        const where = std.fmt.allocPrint(alloc, "{s}.{s}", .{ name, kv.key_ptr.* })?;
                        defer alloc.free(where);
                        const sv = if (seen_static_attrs != null && seen_static_attrs.? == .object) seen_static_attrs.?.object.get(kv.key_ptr.*) else null;
                        gradeAttribute(alloc, *gaps, where, sv, kv.value_ptr.object)?;
                    }
                }
            }
        }

        const seen_static_ops = seen.get("staticOperations");
        if (sops := iface.get("staticOperations")) {
            if (sops == .object) {
                let it = sops.object.iterator();
                while (kv := it.next()) {
                    if (kv.value_ptr.* == .object && !jsonBool(kv.value_ptr.object, "unforgeable")) {
                        const where = std.fmt.allocPrint(alloc, "{s}.{s}()", .{ name, kv.key_ptr.* })?;
                        defer alloc.free(where);
                        const sv = if (seen_static_ops != null && seen_static_ops.? == .object) seen_static_ops.?.object.get(kv.key_ptr.*) else null;
                        gradeOperation(alloc, *gaps, where, sv, kv.value_ptr.object)?;
                    }
                }
            }
        }

        if (!jsonBool(seen, "hasPrototype")) {
            const m = std.fmt.allocPrint(alloc, "{s}.prototype: missing", .{name})?;
            gaps.append(alloc, m)?;
            continue;
        }

        if (!jsonBool(seen, "prototypeParent")) {
            if (pn := parent_name) {
                const m = std.fmt.allocPrint(alloc, "{s}.prototype: does not inherit from {s}.prototype", .{ name, pn })?;
                gaps.append(alloc, m)?;
            } else {
                const m = std.fmt.allocPrint(alloc, "{s}.prototype: does not inherit from Object.prototype", .{name})?;
                gaps.append(alloc, m)?;
            }
        }

        const expected_cs = std.fmt.allocPrint(alloc, "[object {s}]", .{name})?;
        defer alloc.free(expected_cs);
        const got_cs = jsonStr(seen, "classString") orelse "";
        if (!std.mem.eql(u8, got_cs, expected_cs)) {
            const m = std.fmt.allocPrint(alloc, "{s}.prototype: class string is \"{s}\"", .{ name, got_cs })?;
            gaps.append(alloc, m)?;
        }

        const seen_pconsts = seen.get("prototypeConstants");
        if (consts := iface.get("constants")) {
            if (consts == .object) {
                let it = consts.object.iterator();
                while (kv := it.next()) {
                    const where = std.fmt.allocPrint(alloc, "{s}.prototype.{s}", .{ name, kv.key_ptr.* })?;
                    defer alloc.free(where);
                    const sv = if (seen_pconsts != null && seen_pconsts.? == .object) seen_pconsts.?.object.get(kv.key_ptr.*) else null;
                    gradeConstant(alloc, *gaps, where, sv, kv.value_ptr.*)?;
                }
            }
        }

        const seen_attrs = seen.get("attributes");
        if (attrs := iface.get("attributes")) {
            if (attrs == .object) {
                let it = attrs.object.iterator();
                while (kv := it.next()) {
                    if (kv.value_ptr.* == .object && !jsonBool(kv.value_ptr.object, "unforgeable")) {
                        const where = std.fmt.allocPrint(alloc, "{s}.prototype.{s}", .{ name, kv.key_ptr.* })?;
                        defer alloc.free(where);
                        const sv = if (seen_attrs != null && seen_attrs.? == .object) seen_attrs.?.object.get(kv.key_ptr.*) else null;
                        gradeAttribute(alloc, *gaps, where, sv, kv.value_ptr.object)?;
                    }
                }
            }
        }

        const seen_ops = seen.get("operations");
        if (ops := iface.get("operations")) {
            if (ops == .object) {
                let it = ops.object.iterator();
                while (kv := it.next()) {
                    if (kv.value_ptr.* == .object && !jsonBool(kv.value_ptr.object, "unforgeable")) {
                        const where = std.fmt.allocPrint(alloc, "{s}.prototype.{s}()", .{ name, kv.key_ptr.* })?;
                        defer alloc.free(where);
                        const sv = if (seen_ops != null && seen_ops.? == .object) seen_ops.?.object.get(kv.key_ptr.*) else null;
                        gradeOperation(alloc, *gaps, where, sv, kv.value_ptr.object)?;
                    }
                }
            }
        }

        const needs_iter = jsonBool(iface, "iterable") || jsonBool(iface, "setlike") || jsonBool(iface, "maplike");
        if (needs_iter && !jsonBool(seen, "iterator")) {
            const m = std.fmt.allocPrint(alloc, "{s}.prototype[Symbol.iterator]: missing", .{name})?;
            gaps.append(alloc, m)?;
        }
    }

    std.mem.sort([]const u8, gaps.items, {}, strLessThan);
    return gaps;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_idl_conformance] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const case_name = "page globals match the pinned WebIDL, up to the gap ledger";
    if (shouldRunCase(case_filter, case_name)) {
        let ok = false;
        const html_res = readFileAlloc(alloc, "/data/dev/capsurf/test/e2e/html/idl-conformance.html") catch null;
        const req_res = readFileAlloc(alloc, "/data/dev/capsurf/test/e2e/cp/batch37/idl_request.json") catch null;
        const model_res = readFileAlloc(alloc, "/data/dev/capsurf/test/e2e/cp/batch37/idl_model.json") catch null;
        const gaps_res = readFileAlloc(alloc, "/data/dev/capsurf/test/e2e/idl-gaps.json") catch null;

        defer if (h := html_res) alloc.free(h);
        defer if (r := req_res) alloc.free(r);
        defer if (m := model_res) alloc.free(m);
        defer if (g := gaps_res) alloc.free(g);

        if (html_res != null && req_res != null && model_res != null && gaps_res != null) {
            const html = html_res.?;
            const req = req_res.?;
            const marker = "/*__IDL_REQUEST__*/ null";
            if (pos := std.mem.indexOf(u8, html, marker)) {
                let page_html: std.ArrayList(u8) = .empty;
                defer page_html.deinit(alloc);
                let built = true;
                page_html.appendSlice(alloc, html[0..pos]) catch { built = false; };
                page_html.appendSlice(alloc, req) catch { built = false; };
                page_html.appendSlice(alloc, html[pos + marker.len..]) catch { built = false; };

                let nav_ok = false;
                if (built) {
                    const sfd = openLocalServerSocket(20562);
                    if (sfd >= 0) {
                        let srv_ctx = IdlServerCtx{ listen_fd: sfd, body: page_html.items, stop: false };
                        const srv_cfg = std.Thread.SpawnConfig{ stack_size: 4 * 1024 * 1024 };
                        const srv_th = std.Thread.spawn(srv_cfg, idlServerThread, .{ &srv_ctx }) catch null;
                        nav_ok = client.navigate("http://127.0.0.1:20562/idl-conformance.html");
                        srv_ctx.stop = true;
                        if (th := srv_th) th.join();
                        closeFd(sfd);
                    }
                }
                if (nav_ok) {
                    if (ev := (client.evaluate("globalThis.__idlConformance") catch null)) {
                        defer alloc.free(ev);
                        if (ev_parsed := (std.json.parseFromSlice(std.json.Value, alloc, ev, .{}) catch null)) {
                            defer ev_parsed.deinit();
                            if (ev_parsed.value == .object) {
                                if (res_obj := ev_parsed.value.object.get("result")) {
                                    if (res_obj == .object) {
                                        if (inner_obj := res_obj.object.get("result")) {
                                            if (inner_obj == .object) {
                                                if (val_str := jsonStr(inner_obj.object, "value")) {
                                                    let rep_parsed = std.json.parseFromSlice(std.json.Value, alloc, val_str, .{}) catch null;
                                                    let mod_parsed = std.json.parseFromSlice(std.json.Value, alloc, model_res.?, .{}) catch null;
                                                    let exp_parsed = std.json.parseFromSlice(std.json.Value, alloc, gaps_res.?, .{}) catch null;
                                                    defer if (*p := rep_parsed) p.deinit();
                                                    defer if (*p := mod_parsed) p.deinit();
                                                    defer if (*p := exp_parsed) p.deinit();

                                                    if (rep_parsed != null && mod_parsed != null && exp_parsed != null) {
                                                        if (rep_parsed.?.value == .object && mod_parsed.?.value == .array && exp_parsed.?.value == .array) {
                                                            const got_gaps_opt = gradeModel(alloc, mod_parsed.?.value.array, rep_parsed.?.value.object) catch null;
                                                            if (got_gaps_opt != null) {
                                                                let got_gaps = got_gaps_opt.?;
                                                                defer {
                                                                    for (g of got_gaps.items) alloc.free(g);
                                                                    got_gaps.deinit(alloc);
                                                                }
                                                                const exp_items = exp_parsed.?.value.array.items;
                                                                if (got_gaps.items.len == exp_items.len) {
                                                                    let all_match = true;
                                                                    let idx: usize = 0;
                                                                    while (idx < exp_items.len) : (idx += 1) {
                                                                        if (exp_items[idx] != .string || !std.mem.eql(u8, got_gaps.items[idx], exp_items[idx].string)) {
                                                                            std.debug.print("[e2e_idl_conformance] mismatch at {d}: got='{s}'\n", .{ idx, got_gaps.items[idx] });
                                                                            all_match = false;
                                                                            break;
                                                                        }
                                                                    }
                                                                    ok = all_match;
                                                                } else {
                                                                    std.debug.print("[e2e_idl_conformance] gaps len={d}, expected={d}\n", .{ got_gaps.items.len, exp_items.len });
                                                                    let k: usize = 0;
                                                                    while (k < @min(got_gaps.items.len, 15)) : (k += 1) {
                                                                        std.debug.print("  gap[{d}]: {s}\n", .{ k, got_gaps.items[k] });
                                                                    }
                                                                }
                                                            } else {
                                                                std.debug.print("[e2e_idl_conformance] gradeModel returned null\n", .{});
                                                            }
                                                        } else {
                                                            std.debug.print("[e2e_idl_conformance] unexpected json types\n", .{});
                                                        }
                                                    } else {
                                                        std.debug.print("[e2e_idl_conformance] parse failed rep={} mod={} exp={}\n", .{ rep_parsed != null, mod_parsed != null, exp_parsed != null });
                                                    }
                                                } else {
                                                    std.debug.print("[e2e_idl_conformance] no value string in inner_obj: {s}\n", .{ev[0..@min(ev.len, 300)]});
                                                }
                                            } else {
                                                std.debug.print("[e2e_idl_conformance] inner_obj not object\n", .{});
                                            }
                                        } else {
                                            std.debug.print("[e2e_idl_conformance] no inner result: {s}\n", .{ev[0..@min(ev.len, 300)]});
                                        }
                                    }
                                }
                            }
                        } else {
                            std.debug.print("[e2e_idl_conformance] ev_parsed failed: {s}\n", .{ev[0..@min(ev.len, 300)]});
                        }
                    } else {
                        std.debug.print("[e2e_idl_conformance] evaluate failed\n", .{});
                    }
                } else {
                    std.debug.print("[e2e_idl_conformance] setContent failed\n", .{});
                }
            }
        }
        checkCase("e2e_idl_conformance", *passed, *failed, case_name, ok);
    }

    std.debug.print("[e2e_idl_conformance] passed={d} failed={d}\n", .{ passed, failed });
    return failed == 0;
}
