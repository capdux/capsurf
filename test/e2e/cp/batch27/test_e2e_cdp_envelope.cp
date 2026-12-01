import { CdpClient, checkCase, shouldRunCase } from "./batch27_helpers";

fn sendAndRecvRaw(client: *CdpClient, payload: []const u8): ([]u8)? {
    if (!client.sendRawJson(payload)) return null;
    return client.recvFrame();
}

fn checkInvalidEnvelope(alloc: std.mem.Allocator, frame: []const u8, expected_id_str: []const u8, is_str_id: bool): bool {
    const parsed = std.json.parseFromSlice(std.json.Value, alloc, frame, .{}) catch return false;
    defer parsed.deinit();
    if (parsed.value != .object) return false;
    const obj = parsed.value.object;
    const id_val = obj.get("id") orelse return false;
    if (is_str_id) {
        if (id_val != .string) return false;
        if (!std.mem.eql(u8, id_val.string, expected_id_str)) return false;
    } else {
        const expected_id = std.fmt.parseInt(i64, expected_id_str, 10) catch return false;
        if (id_val != .integer) return false;
        if (id_val.integer != expected_id) return false;
    }
    const err_val = obj.get("error") orelse return false;
    if (err_val != .object) return false;
    const code_val = err_val.object.get("code") orelse return false;
    if (code_val != .integer || code_val.integer != -32600) return false;
    const msg_val = err_val.object.get("message") orelse return false;
    if (msg_val != .string || !std.mem.eql(u8, msg_val.string, "Invalid Request")) return false;
    return true;
}

fn checkParseError(alloc: std.mem.Allocator, frame: []const u8): bool {
    const parsed = std.json.parseFromSlice(std.json.Value, alloc, frame, .{}) catch return false;
    defer parsed.deinit();
    if (parsed.value != .object) return false;
    const obj = parsed.value.object;
    const id_val = obj.get("id") orelse return false;
    if (id_val != .integer || id_val.integer != 0) return false;
    const err_val = obj.get("error") orelse return false;
    if (err_val != .object) return false;
    const code_val = err_val.object.get("code") orelse return false;
    return code_val == .integer && code_val.integer == -32700;
}

fn checkVersionOk(alloc: std.mem.Allocator, frame: []const u8): bool {
    const parsed = std.json.parseFromSlice(std.json.Value, alloc, frame, .{}) catch return false;
    defer parsed.deinit();
    if (parsed.value != .object) return false;
    const obj = parsed.value.object;
    const id_val = obj.get("id") orelse return false;
    if (id_val != .integer || id_val.integer != 3) return false;
    const res_val = obj.get("result") orelse return false;
    if (res_val != .object) return false;
    const prod_val = res_val.object.get("product") orelse return false;
    return prod_val == .string && prod_val.string.len > 0;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    if (shouldRunCase(case_filter, "a malformed envelope gets -32600 and echoes the id")) {
        let ok = false;
        let client = CdpClient.launchRoot(alloc, port, dir) catch |e| {
            std.debug.print("[e2e_cdp_envelope] launch error: {any}\n", .{e});
            checkCase("e2e_cdp_envelope", *passed, *failed, "a malformed envelope gets -32600 and echoes the id", false);
            return false;
        };
        defer client.deinit();
        defer client.close();

        ok = true;
        if (f1 := sendAndRecvRaw(*client, "{\"id\":\"abc\",\"method\":\"Browser.getVersion\"}")) {
            defer alloc.free(f1);
            if (!checkInvalidEnvelope(alloc, f1, "abc", true)) ok = false;
        } else {
            ok = false;
        }

        if (ok) {
            if (f2 := sendAndRecvRaw(*client, "{\"id\":1,\"method\":\"Browser.getVersion\",\"sessionId\":7}")) {
                defer alloc.free(f2);
                if (!checkInvalidEnvelope(alloc, f2, "1", false)) ok = false;
            } else {
                ok = false;
            }
        }

        if (ok) {
            if (f3 := sendAndRecvRaw(*client, "{\"id\":2,\"method\":\"Browser.getVersion\",\"params\":\"x\"}")) {
                defer alloc.free(f3);
                if (!checkInvalidEnvelope(alloc, f3, "2", false)) ok = false;
            } else {
                ok = false;
            }
        }

        if (ok) {
            if (f4 := sendAndRecvRaw(*client, "[1,2]")) {
                defer alloc.free(f4);
                if (!checkInvalidEnvelope(alloc, f4, "0", false)) ok = false;
            } else {
                ok = false;
            }
        }

        if (ok) {
            if (f5 := sendAndRecvRaw(*client, "{")) {
                defer alloc.free(f5);
                if (!checkParseError(alloc, f5)) ok = false;
            } else {
                ok = false;
            }
        }

        if (ok) {
            if (f6 := sendAndRecvRaw(*client, "{\"id\":3,\"method\":\"Browser.getVersion\",\"params\":null,\"sessionId\":null}")) {
                defer alloc.free(f6);
                if (!checkVersionOk(alloc, f6)) ok = false;
            } else {
                ok = false;
            }
        }

        checkCase("e2e_cdp_envelope", *passed, *failed, "a malformed envelope gets -32600 and echoes the id", ok);
    }

    if (shouldRunCase(case_filter, "Kitesurf.setOutboundFilters rejects a non-string filter entry")) {
        let ok = false;
        let dir2_buf: [128]u8 = undefined;
        const dir2 = std.fmt.bufPrint(&dir2_buf, "{s}-2", .{dir}) catch dir;
        let client = CdpClient.launchRoot(alloc, port, dir2) catch |e| {
            std.debug.print("[e2e_cdp_envelope] launch2 error: {any}\n", .{e});
            checkCase("e2e_cdp_envelope", *passed, *failed, "Kitesurf.setOutboundFilters rejects a non-string filter entry", false);
            return false;
        };
        defer client.deinit();
        defer client.close();

        ok = true;
        if (f1 := sendAndRecvRaw(*client, "{\"id\":1,\"method\":\"Kitesurf.setOutboundFilters\",\"params\":{\"allowRequestPattern\":[\"^https://a/\",null]}}")) {
            defer alloc.free(f1);
            const p1 = std.json.parseFromSlice(std.json.Value, alloc, f1, .{}) catch null;
            if (p1_val := p1) {
                defer p1_val.deinit();
                if (p1_val.value == .object) {
                    const obj = p1_val.value.object;
                    const res_v = obj.get("result") orelse null;
                    if (rv := res_v) {
                        if (rv == .object) {
                            const ok_v = rv.object.get("ok");
                            const err_v = rv.object.get("error");
                            let is_ok_false = false;
                            if (ov := ok_v) {
                                is_ok_false = (ov == .bool && !ov.bool);
                            }
                            let is_err_str = false;
                            if (ev := err_v) {
                                is_err_str = (ev == .string && std.mem.eql(u8, ev.string, "allowRequestPattern must be an array of strings"));
                            }
                            if (!is_ok_false || !is_err_str) ok = false;
                        } else {
                            ok = false;
                        }
                    } else {
                        ok = false;
                    }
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
            if (f2 := sendAndRecvRaw(*client, "{\"id\":2,\"method\":\"Kitesurf.setOutboundFilters\",\"params\":{\"allowRequestPattern\":[\"^https://a/\"]}}")) {
                defer alloc.free(f2);
                const p2 = std.json.parseFromSlice(std.json.Value, alloc, f2, .{}) catch null;
                if (p2_val := p2) {
                    defer p2_val.deinit();
                    if (p2_val.value == .object) {
                        const obj = p2_val.value.object;
                        const res_v = obj.get("result") orelse null;
                        if (rv := res_v) {
                            if (rv == .object) {
                                const ok_v = rv.object.get("ok");
                                let is_ok_true = false;
                                if (ov := ok_v) {
                                    is_ok_true = (ov == .bool && ov.bool);
                                }
                                if (!is_ok_true) ok = false;
                            } else {
                                ok = false;
                            }
                        } else {
                            ok = false;
                        }
                    } else {
                        ok = false;
                    }
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }

        checkCase("e2e_cdp_envelope", *passed, *failed, "Kitesurf.setOutboundFilters rejects a non-string filter entry", ok);
    }

    std.debug.print("[e2e_cdp_envelope] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
