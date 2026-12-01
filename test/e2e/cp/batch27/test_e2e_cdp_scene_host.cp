const JNULL: std.json.Value = .null;
import { CdpClient, checkCase, shouldRunCase, httpGet } from "./batch27_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launchRoot(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_cdp_scene_host] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "CDP supplies its deployed manifest and Wasm before page attachment")) {
        let ok = true;
        let sha_buf: [128]u8 = undefined;
        let sha: []const u8 = "";
        let total_bytes: usize = 0;

        if (mres := (client.sendRoot("Kitesurf.getSceneHostManifest", "{}")) catch null) {
            defer alloc.free(mres);
            const pm = std.json.parseFromSlice(std.json.Value, alloc, mres, .{}) catch null;
            if (pm_val := pm) {
                defer pm_val.deinit();
                const rv = if (pm_val.value == .object) pm_val.value.object.get("result") else null;
                if (r := rv) {
                    if (r == .object) {
                        const sv = r.object.get("sha256") orelse JNULL;
                        const bv = r.object.get("bytes") orelse JNULL;
                        if (sv == .string && bv == .integer && bv.integer > 0) {
                            const n = @min(sv.string.len, sha_buf.len);
                            @memcpy(sha_buf[0..n], sv.string[0..n]);
                            sha = sha_buf[0..n];
                            total_bytes = @as(usize, @intCast(bv.integer));
                        } else ok = false;
                    } else ok = false;
                } else ok = false;
            } else ok = false;
        } else {
            ok = false;
        }

        if (ok) {
            let hr_opt = httpGet(alloc, port, "/rbi/scene_host.json", "") catch null;
            if (*hr := hr_opt) {
                defer hr.deinit();
                if (hr.status != 200) ok = false;
                if (std.mem.indexOf(u8, hr.body(), sha) == null) ok = false;
            } else {
                ok = false;
            }
        }

        if (ok) {
            const received = alloc.alloc(u8, total_bytes) catch {
                ok = false;
                return false;
            };
            defer alloc.free(received);

            const chunk_bytes: usize = 4 * 1024 * 1024;
            let offset: usize = 0;
            while (offset < total_bytes && ok) : (offset += chunk_bytes) {
                let p_buf: [256]u8 = undefined;
                const p = std.fmt.bufPrint(
                    &p_buf,
                    "{{\"sha256\":\"{s}\",\"offset\":{d},\"length\":{d}}}",
                    .{ sha, offset, chunk_bytes },
                ) catch {
                    ok = false;
                    break;
                };
                if (cres := (client.sendRoot("Kitesurf.readSceneHost", p)) catch null) {
                    defer alloc.free(cres);
                    const pc = std.json.parseFromSlice(std.json.Value, alloc, cres, .{}) catch null;
                    if (pc_val := pc) {
                        defer pc_val.deinit();
                        const rv = if (pc_val.value == .object) pc_val.value.object.get("result") else null;
                        if (r := rv) {
                            if (r == .object) {
                                const b64v = r.object.get("dataB64") orelse JNULL;
                                if (b64v == .string) {
                                    const dec_len = std.base64.standard.Decoder.calcSizeForSlice(b64v.string) catch 0;
                                    const expected_len = @min(chunk_bytes, total_bytes - offset);
                                    if (dec_len != expected_len) {
                                        ok = false;
                                    } else {
                                        std.base64.standard.Decoder.decode(received[offset..(offset + dec_len)], b64v.string) catch {
                                            ok = false;
                                        };
                                    }
                                } else ok = false;
                            } else ok = false;
                        } else ok = false;
                    } else ok = false;
                } else {
                    ok = false;
                }
            }

            if (ok) {
                let wr_opt = httpGet(alloc, port, "/rbi/scene_host.wasm", "") catch null;
                if (*wr := wr_opt) {
                    defer wr.deinit();
                    if (wr.status != 200 || !std.mem.eql(u8, wr.body(), received)) ok = false;
                } else {
                    ok = false;
                }
            }

            if (ok) {
                let sp_buf: [256]u8 = undefined;
                const sp = std.fmt.bufPrint(
                    &sp_buf,
                    "{{\"sha256\":\"{s}\",\"offset\":2,\"length\":4}}",
                    .{sha},
                ) catch "";
                if (sres := (client.sendRoot("Kitesurf.readSceneHost", sp)) catch null) {
                    defer alloc.free(sres);
                    if (std.mem.indexOf(u8, sres, "scene-host asset ignored the range request") == null) ok = false;
                } else {
                    ok = false;
                }
            }

            if (ok) {
                let digest: [32]u8 = undefined;
                std.crypto.hash.sha2.Sha256.hash(received, &digest, .{});
                const hex_chars = "0123456789abcdef";
                let hex_buf: [64]u8 = undefined;
                let hi: usize = 0;
                while (hi < 32) : (hi += 1) {
                    hex_buf[hi * 2] = hex_chars[(digest[hi] >> 4) & 0x0f];
                    hex_buf[hi * 2 + 1] = hex_chars[digest[hi] & 0x0f];
                }
                if (!std.mem.eql(u8, hex_buf[0..64], sha)) ok = false;
            }
        }

        checkCase("e2e_cdp_scene_host", *passed, *failed, "CDP supplies its deployed manifest and Wasm before page attachment", ok);
    }

    if (shouldRunCase(case_filter, "CDP scene-host reads reject invalid ranges, hashes, and asset paths")) {
        let ok = true;
        let sha_buf: [128]u8 = undefined;
        let sha: []const u8 = "";
        let total_bytes: i64 = 0;

        if (mres := (client.sendRoot("Kitesurf.getSceneHostManifest", "{}")) catch null) {
            defer alloc.free(mres);
            const pm = std.json.parseFromSlice(std.json.Value, alloc, mres, .{}) catch null;
            if (pm_val := pm) {
                defer pm_val.deinit();
                const rv = if (pm_val.value == .object) pm_val.value.object.get("result") else null;
                if (r := rv) {
                    if (r == .object) {
                        const sv = r.object.get("sha256") orelse JNULL;
                        const bv = r.object.get("bytes") orelse JNULL;
                        if (sv == .string && bv == .integer) {
                            const n = @min(sv.string.len, sha_buf.len);
                            @memcpy(sha_buf[0..n], sv.string[0..n]);
                            sha = sha_buf[0..n];
                            total_bytes = bv.integer;
                        } else ok = false;
                    } else ok = false;
                } else ok = false;
            } else ok = false;
        } else {
            ok = false;
        }

        if (ok) {
            let p_bytes: [256]u8 = undefined;
            const p_eof = std.fmt.bufPrint(&p_bytes, "{{\"sha256\":\"{s}\",\"offset\":{d},\"length\":16}}", .{ sha, total_bytes }) catch "";
            let p0: [256]u8 = undefined;
            let p1: [256]u8 = undefined;
            let p2: [256]u8 = undefined;
            let p4: [256]u8 = undefined;
            let p5: [256]u8 = undefined;
            let p6: [256]u8 = undefined;
            let p9: [256]u8 = undefined;
            const bad_cases: [10][]const u8 = [
                std.fmt.bufPrint(&p0, "{{\"sha256\":\"{s}\",\"offset\":-1,\"length\":16}}", .{sha}) catch "",
                std.fmt.bufPrint(&p1, "{{\"sha256\":\"{s}\",\"offset\":0.5,\"length\":16}}", .{sha}) catch "",
                std.fmt.bufPrint(&p2, "{{\"sha256\":\"{s}\",\"offset\":\"0\",\"length\":16}}", .{sha}) catch "",
                p_eof,
                std.fmt.bufPrint(&p4, "{{\"sha256\":\"{s}\",\"offset\":0,\"length\":0}}", .{sha}) catch "",
                std.fmt.bufPrint(&p5, "{{\"sha256\":\"{s}\",\"offset\":0,\"length\":4194305}}", .{sha}) catch "",
                std.fmt.bufPrint(&p6, "{{\"sha256\":\"{s}\",\"offset\":0,\"length\":1.5}}", .{sha}) catch "",
                "{\"sha256\":\"0000000000000000000000000000000000000000000000000000000000000000\",\"offset\":0,\"length\":16}",
                "{\"sha256\":\"../../other\",\"offset\":0,\"length\":16}",
                std.fmt.bufPrint(&p9, "{{\"sha256\":\"{s}\",\"offset\":0,\"length\":16,\"path\":\"/fonts/NotoSans.ttf\"}}", .{sha}) catch "",
            ];
            for (bp of bad_cases) {
                if (r := (client.sendRoot("Kitesurf.readSceneHost", bp)) catch null) {
                    defer alloc.free(r);
                    if (std.mem.indexOf(u8, r, "\"error\"") == null) ok = false;
                } else {
                    ok = false;
                }
            }
        }

        if (ok) {
            let fr_opt = httpGet(alloc, port, "/rbi/fonts/NotoSans.ttf", "") catch null;
            if (*fr := fr_opt) {
                defer fr.deinit();
                if (fr.status != 200) ok = false;
            } else {
                ok = false;
            }
        }

        checkCase("e2e_cdp_scene_host", *passed, *failed, "CDP scene-host reads reject invalid ranges, hashes, and asset paths", ok);
    }

    if (shouldRunCase(case_filter, "RBI font assets revalidate matching ETags")) {
        let ok = true;
        let etag_buf: [128]u8 = undefined;
        let etag: []const u8 = "";

        let fr_opt = httpGet(alloc, port, "/rbi/fonts/NotoSans.ttf", "") catch null;
        if (*fr := fr_opt) {
            defer fr.deinit();
            if (fr.status != 200) ok = false;
            if (et := fr.getHeader("etag")) {
                const n = @min(et.len, etag_buf.len);
                @memcpy(etag_buf[0..n], et[0..n]);
                etag = etag_buf[0..n];
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }

        if (ok) {
            let hdr_buf: [256]u8 = undefined;
            const hdr = std.fmt.bufPrint(&hdr_buf, "If-None-Match: {s}\r\n", .{etag}) catch "";
            let rr_opt = httpGet(alloc, port, "/rbi/fonts/NotoSans.ttf", hdr) catch null;
            if (*rr := rr_opt) {
                defer rr.deinit();
                if (rr.status != 304) ok = false;
                if (et2 := rr.getHeader("etag")) {
                    if (!std.mem.eql(u8, et2, etag)) ok = false;
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }

        checkCase("e2e_cdp_scene_host", *passed, *failed, "RBI font assets revalidate matching ETags", ok);
    }

    std.debug.print("[e2e_cdp_scene_host] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
