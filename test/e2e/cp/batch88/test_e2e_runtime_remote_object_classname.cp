import { CdpClient, checkCase, shouldRunCase, extractJsonString, appendJsonEscaped } from "./batch88_helpers";

fn checkClassResult(res: []const u8, expected_class: []const u8): bool {
    if (std.mem.indexOf(u8, res, "\"exceptionDetails\"") != null) return false;
    const cname = extractJsonString(res, "className") orelse return false;
    if (!std.mem.eql(u8, cname, expected_class)) return false;
    const oid = extractJsonString(res, "objectId") orelse return false;
    return oid.len > 0;
}

fn callFunctionOn(client: *CdpClient, alloc: std.mem.Allocator, oid: []const u8, decl: []const u8): ([]u8)! {
    let buf: std.ArrayList(u8) = .empty;
    defer buf.deinit(alloc);
    buf.appendSlice(alloc, "{\"objectId\":\"")?;
    appendJsonEscaped(alloc, *buf, oid)?;
    buf.appendSlice(alloc, "\",\"functionDeclaration\":\"")?;
    appendJsonEscaped(alloc, *buf, decl)?;
    buf.appendSlice(alloc, "\",\"returnByValue\":false,\"awaitPromise\":true}")?;
    return client.send("Runtime.callFunctionOn", buf.items);
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_runtime_remote_object_classname] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "Runtime.callFunctionOn reports Chrome-compatible class names")) {
        let ok = false;
        if (client.setContent("<!doctype html><main>class names</main>")) {
            const g_id = client.evaluateAsync("globalThis", false, false) catch 0;
            if (g_id > 0) {
                if (g_res := client.recvResponse(g_id) catch null) {
                    defer alloc.free(g_res);
                    if (global_oid := extractJsonString(g_res, "objectId")) {
                        let step_ok = global_oid.len > 0;

                        const eval_exprs: [2][]const u8 = [
                            "({ answer: 42 })",
                            "[1, 2, 3]",
                        ];
                        const eval_classes: [2][]const u8 = [
                            "Object",
                            "Array",
                        ];
                        let i: usize = 0;
                        while (i < 2 && step_ok) : (i += 1) {
                            const eid = client.evaluateAsync(eval_exprs[i], false, false) catch 0;
                            if (eid == 0) {
                                step_ok = false;
                                break;
                            }
                            if (eres := client.recvResponse(eid) catch null) {
                                defer alloc.free(eres);
                                if (!checkClassResult(eres, eval_classes[i])) step_ok = false;
                            } else {
                                step_ok = false;
                            }
                        }

                        const fn_decls: [3][]const u8 = [
                            "function () { return { answer: 42 }; }",
                            "function () { return [1, 2, 3]; }",
                            "function () { return function named() {}; }",
                        ];
                        const fn_classes: [3][]const u8 = [
                            "Object",
                            "Array",
                            "Function",
                        ];
                        i = 0;
                        while (i < 3 && step_ok) : (i += 1) {
                            if (cres := callFunctionOn(*client, alloc, global_oid, fn_decls[i]) catch null) {
                                defer alloc.free(cres);
                                if (!checkClassResult(cres, fn_classes[i])) step_ok = false;
                            } else {
                                step_ok = false;
                            }
                        }

                        if (step_ok) {
                            if (en_res := client.send("Runtime.enable", "{}") catch null) {
                                alloc.free(en_res);
                                client.clearConsoleEvent();
                                if (log_res := client.evaluate("console.log({ answer: 42 }, [1, 2, 3], function named() {})") catch null) {
                                    alloc.free(log_res);
                                    if (ev := client.waitForConsoleEvent(5000)) {
                                        defer alloc.free(ev);
                                        const p1 = std.mem.indexOf(u8, ev, "\"className\":\"Object\"");
                                        if (pos1 := p1) {
                                            const p2 = std.mem.indexOfPos(u8, ev, pos1 + 1, "\"className\":\"Array\"");
                                            if (pos2 := p2) {
                                                const p3 = std.mem.indexOfPos(u8, ev, pos2 + 1, "\"className\":\"Function\"");
                                                ok = p3 != null;
                                            }
                                        }
                                    }
                                } else {
                                }
                            } else {
                            }
                        }
                    }
                } else {
                }
            }
        }
        checkCase(
            "e2e_runtime_remote_object_classname",
            *passed,
            *failed,
            "Runtime.callFunctionOn reports Chrome-compatible class names",
            ok,
        );
    }

    std.debug.print("[e2e_runtime_remote_object_classname] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
