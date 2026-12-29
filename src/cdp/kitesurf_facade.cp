// Migrated from vendor/kitesurf/packages/engine/src/cdp/kitesurf.ts
// Handles Kitesurf / CapSurf top-level CDP methods for scene transfer, host manifests, and diagnostics.

import {
    SceneHostManifest,
    formatManifestJson,
    formatChunkResponse,
    validateRange,
    getDeployedManifest,
    handleReadSceneHost,
} from "./scene_host.cp";

import {
    SceneStreamConfig,
    SceneStreamManager,
} from "./scene_stream.cp";

import {
    ExtensionSessionState,
    handleProtocolExtension,
} from "./protocol_extensions.cp";

import { CdpPageSession } from "./session.cp";
import { ScreencastHandler } from "./screencast.cp";
import { extractJsonBool, extractJsonInt } from "./types.cp";
import { getMilliTimestamp } from "../js/dom_binding.cp";
import { OwnedBytes } from "cap:col";
import { DeviceProfile } from "./device_profile.cp";

fn ssHasInvalidCookieChars(s: []const u8, forbid_eq: bool): bool {
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (c < 0x20 || c == 0x7f || c == ';') return true;
        if (forbid_eq && c == '=') return true;
    }
    return false;
}

fn ssAppendJsonEscaped(out: *OwnedBytes, s: []const u8)! {
    out.appendByte('"')?;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        switch (c) {
            '"' => out.appendSlice("\\\"")?,
            '\\' => out.appendSlice("\\\\")?,
            '\n' => out.appendSlice("\\n")?,
            '\r' => out.appendSlice("\\r")?,
            '\t' => out.appendSlice("\\t")?,
            else => {
                if (c < 0x20) {
                    let ub: [6]u8 = undefined;
                    const us = std.fmt.bufPrint(&ub, "\\u00{x:0>2}", .{c}) catch "";
                    out.appendSlice(us)?;
                } else {
                    out.appendByte(c)?;
                }
            },
        }
    }
    out.appendByte('"')?;
}

fn ssDefaultPathFromUrl(u: []const u8): []const u8 {
    if (sch := std.mem.indexOf(u8, u, "://")) {
        const rest = u[sch + 3 ..];
        if (slash := std.mem.indexOfScalar(u8, rest, '/')) {
            const path_part = rest[slash..];
            const q_end = std.mem.indexOfAny(u8, path_part, "?#") ?? path_part.len;
            const clean = path_part[0..q_end];
            if (last_sl := std.mem.lastIndexOfScalar(u8, clean, '/')) {
                return clean[0 .. last_sl + 1];
            }
            return "/";
        }
    }
    return "/";
}

fn handleSetStorageState(params_json: []const u8, session: *CdpPageSession, out_buf: []u8): ([]const u8)? {
    if (params_json.len == 0) return "__ERR__:-32602:storageState is required";
    const parsed = std.json.parseFromSlice(std.json.Value, session.allocator, params_json, .{}) catch {
        return "__ERR__:-32602:Invalid setStorageState parameters";
    };
    defer parsed.deinit();
    if (parsed.value != .object) return "__ERR__:-32602:Invalid setStorageState parameters";
    const root_obj = parsed.value.object;
    const ss_val = root_obj.get("storageState") orelse return "__ERR__:-32602:Missing storageState";
    if (ss_val != .object) return "__ERR__:-32602:storageState must be an object";
    const ss_obj = ss_val.object;

    // 1. Validate cookies & origins upfront (Kitesurf 7a182ea + 615b974: atomic error = no mutation).
    const max_cookies: usize = 10_000;
    const max_origins: usize = 1_000;
    const max_expires_sec: f64 = 253402300799.0; // year 9999

    if (ck_v := ss_obj.get("cookies")) {
        if (ck_v != .array) return "__ERR__:-32602:storageState.cookies must be an array";
        if (ck_v.array.items.len > max_cookies) return "__ERR__:-32602:Too many cookies in storageState";
        for (item of ck_v.array.items) {
            if (item != .object) return "__ERR__:-32602:Invalid cookie entry";
            const co = item.object;
            const name_v = co.get("name") orelse return "__ERR__:-32602:Cookie missing name";
            const val_v = co.get("value") orelse return "__ERR__:-32602:Cookie missing value";
            if (name_v != .string || val_v != .string) return "__ERR__:-32602:Cookie name/value must be strings";
            if (name_v.string.len == 0 || ssHasInvalidCookieChars(name_v.string, true)) {
                return "__ERR__:-32602:Invalid cookie name";
            }
            if (ssHasInvalidCookieChars(val_v.string, false)) {
                return "__ERR__:-32602:Invalid cookie value";
            }
            let has_url = false;
            if (uv := co.get("url")) {
                has_url = (uv == .string && uv.string.len > 0);
            }
            let has_dom = false;
            if (dv := co.get("domain")) {
                has_dom = (dv == .string && dv.string.len > 0);
            }
            let has_path = false;
            if (pv := co.get("path")) {
                has_path = (pv == .string && pv.string.len > 0);
            }
            if (!has_url && !(has_dom && has_path)) {
                return "__ERR__:-32602:Cookie requires url or domain+path";
            }
            if (dv := co.get("domain")) {
                if (dv != .string || ssHasInvalidCookieChars(dv.string, false)) return "__ERR__:-32602:Invalid cookie domain";
            }
            if (pv := co.get("path")) {
                if (pv != .string || pv.string.len == 0 || pv.string[0] != '/' || ssHasInvalidCookieChars(pv.string, false)) {
                    return "__ERR__:-32602:Invalid cookie path";
                }
            }
            if (ev := co.get("expires")) {
                const ef: f64 = switch (ev) {
                    .integer => @floatFromInt(ev.integer),
                    .float => ev.float,
                    else => return "__ERR__:-32602:Invalid cookie expires",
                };
                if (ef != -1.0 && (ef < 0.0 || ef > max_expires_sec || std.math.isNan(ef))) {
                    return "__ERR__:-32602:Cookie expires out of range";
                }
            }
        }
    }

    if (or_v := ss_obj.get("origins")) {
        if (or_v != .array) return "__ERR__:-32602:storageState.origins must be an array";
        if (or_v.array.items.len > max_origins) return "__ERR__:-32602:Too many origins in storageState";
        for (item of or_v.array.items) {
            if (item != .object) return "__ERR__:-32602:Invalid origin entry";
            const oo = item.object;
            const ov = oo.get("origin") orelse return "__ERR__:-32602:Origin entry missing origin";
            if (ov != .string || ov.string.len == 0) return "__ERR__:-32602:Invalid origin string";
            if (lsv := oo.get("localStorage")) {
                if (lsv != .array) return "__ERR__:-32602:localStorage must be an array";
                for (kv of lsv.array.items) {
                    if (kv != .object) return "__ERR__:-32602:Invalid localStorage item";
                    const kn = kv.object.get("name") orelse return "__ERR__:-32602:localStorage item missing name";
                    const kval = kv.object.get("value") orelse return "__ERR__:-32602:localStorage item missing value";
                    if (kn != .string || kval != .string) return "__ERR__:-32602:localStorage name/value must be strings";
                }
            }
        }
    }

    // 2. Apply cookies atomically.
    const jar = session.getActiveCookieJar();
    jar.clear();
    if (ck_v := ss_obj.get("cookies")) {
        const now_sec: f64 = @as(f64, @floatFromInt(getMilliTimestamp())) / 1000.0;
        for (item of ck_v.array.items) {
            const co = item.object;
            const cname = co.get("name").?.string;
            const cval = co.get("value").?.string;

            let max_age_sec: i64 = -1;
            let has_expires = false;
            if (ev := co.get("expires")) {
                const ef: f64 = switch (ev) {
                    .integer => @floatFromInt(ev.integer),
                    .float => ev.float,
                    else => -1.0,
                };
                if (ef == 0.0) continue; // epoch 0 dropped per Chrome/Playwright
                if (ef > 0.0) {
                    const diff = ef - now_sec;
                    if (diff <= 0.0) continue; // already expired
                    max_age_sec = @as(i64, @intFromFloat(diff));
                    has_expires = true;
                }
            }

            let url_buf = OwnedBytes.init(session.allocator);
            let hdr_buf = OwnedBytes.init(session.allocator);
            let secure_flag = false;
            if (sv := co.get("secure")) {
                secure_flag = (sv == .bool && sv.bool);
            }
            let http_only = false;
            if (hv := co.get("httpOnly")) {
                http_only = (hv == .bool && hv.bool);
            }

            if (uv := co.get("url")) {
                if (uv == .string && uv.string.len > 0) {
                    url_buf.appendSlice(uv.string) catch continue;
                    if (std.mem.startsWith(u8, uv.string, "https://")) secure_flag = true;
                }
            }
            if (url_buf.len == 0) {
                const dom = co.get("domain").?.string;
                const clean_dom = if (dom.len > 0 && dom[0] == '.') dom[1..] else dom;
                const cpath = co.get("path").?.string;
                url_buf.appendSlice(if (secure_flag) "https://" else "http://") catch continue;
                url_buf.appendSlice(clean_dom) catch continue;
                url_buf.appendSlice(cpath) catch continue;
            }

            hdr_buf.appendSlice(cname) catch continue;
            hdr_buf.appendByte('=') catch continue;
            hdr_buf.appendSlice(cval) catch continue;

            if (dv := co.get("domain")) {
                if (dv == .string && dv.string.len > 0) {
                    hdr_buf.appendSlice("; Domain=") catch continue;
                    hdr_buf.appendSlice(dv.string) catch continue;
                }
            }
            if (pv := co.get("path")) {
                if (pv == .string && pv.string.len > 0) {
                    hdr_buf.appendSlice("; Path=") catch continue;
                    hdr_buf.appendSlice(pv.string) catch continue;
                }
            } else {
                const dp = ssDefaultPathFromUrl(url_buf.asSlice());
                hdr_buf.appendSlice("; Path=") catch continue;
                hdr_buf.appendSlice(dp) catch continue;
            }
            if (has_expires && max_age_sec > 0) {
                let mab: [32]u8 = undefined;
                const mas = std.fmt.bufPrint(&mab, "; Max-Age={d}", .{max_age_sec}) catch "";
                hdr_buf.appendSlice(mas) catch continue;
            }
            if (secure_flag) hdr_buf.appendSlice("; Secure") catch continue;
            if (http_only) hdr_buf.appendSlice("; HttpOnly") catch continue;
            if (ssv := co.get("sameSite")) {
                if (ssv == .string && ssv.string.len > 0) {
                    hdr_buf.appendSlice("; SameSite=") catch continue;
                    hdr_buf.appendSlice(ssv.string) catch continue;
                }
            }

            * = jar.store(url_buf.asSlice(), hdr_buf.asSlice(), false, null);
        }
    }

    // 3. Apply origins localStorage atomically.
    session.origin_storage_count = 0;
    if (or_v := ss_obj.get("origins")) {
        for (item of or_v.array.items) {
            const oo = item.object;
            const orig = oo.get("origin").?.string;
            if (orig.len == 0 || orig.len > 256) continue;
            const lsv = oo.get("localStorage") orelse continue;
            if (lsv.array.items.len == 0) continue;

            let jbuf = OwnedBytes.init(session.allocator);
            jbuf.appendByte('[') catch continue;
            let first = true;
            for (kv of lsv.array.items) {
                if (!first) jbuf.appendByte(',') catch break;
                first = false;
                jbuf.appendByte('[') catch break;
                ssAppendJsonEscaped(&jbuf, kv.object.get("name").?.string) catch break;
                jbuf.appendByte(',') catch break;
                ssAppendJsonEscaped(&jbuf, kv.object.get("value").?.string) catch break;
                jbuf.appendByte(']') catch break;
            }
            jbuf.appendByte(']') catch continue;
            const js_sl = jbuf.asSlice();
            if (js_sl.len > 4096) continue;

            let idx: usize = 0;
            while (idx < session.origin_storage_count) : (idx += 1) {
                if (std.mem.eql(u8, session.origin_storages[idx].origin_buf[0..session.origin_storages[idx].origin_len], orig)) {
                    break;
                }
            }
            if (idx == session.origin_storage_count) {
                if (session.origin_storage_count >= session.origin_storages.len) continue;
                session.origin_storage_count += 1;
                @memcpy(session.origin_storages[idx].origin_buf[0..orig.len], orig);
                session.origin_storages[idx].origin_len = orig.len;
            }
            @memcpy(session.origin_storages[idx].json_buf[0..js_sl.len], js_sl);
            session.origin_storages[idx].json_len = js_sl.len;
        }
    }

    if (session.has_document) {
        const clr = session.ctx.eval("(function(){try{if(typeof localStorage!=='undefined')localStorage.clear();}catch(e){}})()");
        session.ctx.freeValue(clr);
        session.restoreOriginStorage(session.url);
    }

    const ok_res = "{}";
    if (ok_res.len > out_buf.len) return null;
    @memcpy(out_buf[0..ok_res.len], ok_res);
    return out_buf[0..ok_res.len];
}

fn handleSetDeviceProfile(params_json: []const u8, session: *CdpPageSession, out_buf: []u8): ([]const u8)? {
    if (params_json.len == 0) return "__ERR__:-32602:DeviceProfile parameters required";
    const parsed = std.json.parseFromSlice(std.json.Value, session.allocator, params_json, .{}) catch {
        return "__ERR__:-32602:Invalid setDeviceProfile parameters";
    };
    defer parsed.deinit();
    if (parsed.value != .object) return "__ERR__:-32602:Invalid setDeviceProfile parameters";
    const obj = parsed.value.object;

    let profile = DeviceProfile{};
    if (pv := obj.get("preset")) {
        if (pv == .string && pv.string.len > 0) {
            if (p := DeviceProfile.fromPreset(pv.string)) {
                profile = p;
            } else {
                return "__ERR__:-32602:Unknown device profile preset";
            }
        }
    }
    if (v := obj.get("userAgent")) {
        if (v == .string && v.string.len > 0) profile.user_agent = v.string;
    }
    if (v := obj.get("locale")) {
        if (v == .string && v.string.len > 0) profile.locale = v.string;
    }
    if (v := obj.get("acceptLanguage")) {
        if (v == .string && v.string.len > 0) profile.accept_language = v.string;
    }
    if (v := obj.get("timezone")) {
        if (v == .string && v.string.len > 0) profile.timezone = v.string;
    }
    if (v := obj.get("blockLoopbackProbes")) {
        if (v == .bool) profile.block_loopback_probes = v.bool;
    }
    if (v := obj.get("canvasNoise")) {
        if (v == .bool) profile.canvas_noise_enabled = v.bool;
    }
    if (v := obj.get("audioNoise")) {
        if (v == .bool) profile.audio_noise_enabled = v.bool;
    }
    if (v := obj.get("noiseSeed")) {
        if (v == .integer && v.integer >= 0) {
            profile.privacy_noise_seed = @as(u64, @intCast(v.integer));
        }
    }
    if (v := obj.get("smoothInput")) {
        if (v == .bool) profile.smooth_input = v.bool;
    }

    if (profile.user_agent.len > 0) {
        session.setUserAgentOverride(profile.user_agent);
    }
    if (session.has_document) {
        if (js_buf := profile.buildApplyJs(session.allocator) catch null) {
            const rv = session.ctx.eval(js_buf.asSlice());
            session.ctx.freeValue(rv);
        }
    }

    const ok_res = "{}";
    if (ok_res.len > out_buf.len) return null;
    @memcpy(out_buf[0..ok_res.len], ok_res);
    return out_buf[0..ok_res.len];
}

pub struct KitesurfFacade {
    host_manifest: SceneHostManifest = SceneHostManifest{},
    stream_mgr: SceneStreamManager = SceneStreamManager{},
    ext_state: ExtensionSessionState = ExtensionSessionState{},
    record_scene_seq: u64 = 0,
    last_record_scene_hash: u64 = 0,
    has_last_record_scene: bool = false,

    fn dispatchCommand(
        *_,
        method: []const u8,
        params_json: []const u8,
        req_session_id: []const u8,
        session: *CdpPageSession,
        out_buf: []u8,
    ): ([]const u8)? {
        // 0. Page Operations extensions
        if (std.mem.eql(u8, method, "Kitesurf.getFontFaces") ||
            std.mem.eql(u8, method, "CapSurf.getFontFaces")) {
            return session.getFontFacesJson(out_buf);
        }

        if (std.mem.eql(u8, method, "Kitesurf.getPageState") ||
            std.mem.eql(u8, method, "CapSurf.getPageState")) {
            return session.getPageStateJson(out_buf);
        }

        if (std.mem.eql(u8, method, "Kitesurf.setControlValue") ||
            std.mem.eql(u8, method, "CapSurf.setControlValue")) {
            return session.setControlValueJson(params_json, out_buf);
        }

        if (std.mem.eql(u8, method, "Kitesurf.markPaintDamage") ||
            std.mem.eql(u8, method, "CapSurf.markPaintDamage")) {
            session.markPaintDamage();
            let ok_res = "{}";
            if (ok_res.len > out_buf.len) return null;
            @memcpy(out_buf[0..ok_res.len], ok_res);
            return out_buf[0..ok_res.len];
        }

        if (std.mem.eql(u8, method, "Kitesurf.getPaintDamageSince") ||
            std.mem.eql(u8, method, "CapSurf.getPaintDamageSince")) {
            return session.getPaintDamageSinceJson(params_json, out_buf);
        }

        if (std.mem.eql(u8, method, "Kitesurf.setStorageState") ||
            std.mem.eql(u8, method, "CapSurf.setStorageState")) {
            return handleSetStorageState(params_json, session, out_buf);
        }

        if (std.mem.eql(u8, method, "Kitesurf.setDeviceProfile") ||
            std.mem.eql(u8, method, "CapSurf.setDeviceProfile")) {
            return handleSetDeviceProfile(params_json, session, out_buf);
        }

        if (std.mem.eql(u8, method, "Kitesurf.setOutboundFilters") ||
            std.mem.eql(u8, method, "CapSurf.setOutboundFilters")) {
            session.setOutboundRejectPatternsFromJson(params_json);
            session.syncOutboundRejectPatternsToJs();
            if (std.mem.indexOf(u8, params_json, "rejectResourceTypes") != null &&
                (std.mem.indexOf(u8, params_json, "websocket") != null ||
                 std.mem.indexOf(u8, params_json, "WebSocket") != null)) {
                session.outbound_reject_websocket = true;
                * = session.ctx.eval("globalThis.__capsurf_outbound_reject_websocket = true;");
            } else {
                session.outbound_reject_websocket = false;
                * = session.ctx.eval("globalThis.__capsurf_outbound_reject_websocket = false;");
            }
        }

        // 1. Check Scene Host commands
        if (std.mem.eql(u8, method, "Kitesurf.getSceneHostManifest") ||
            std.mem.eql(u8, method, "CapSurf.getSceneHostManifest")) {
            let sha_buf: [64]u8 = undefined;
            const manifest = getDeployedManifest(&sha_buf);
            const res_len = formatManifestJson(manifest, out_buf).len;
            return if (res_len > 0) out_buf[0..res_len] else null;
        }

        if (std.mem.eql(u8, method, "Kitesurf.readSceneHost") ||
            std.mem.eql(u8, method, "CapSurf.readSceneHost")) {
            return handleReadSceneHost(session.allocator, params_json, out_buf);
        }

        if (std.mem.eql(u8, method, "Kitesurf.getRbiStartUrl") ||
            std.mem.eql(u8, method, "CapSurf.getRbiStartUrl")) {
            return "__ERR__:-32601:Kitesurf.getRbiStartUrl is retired";
        }

        // 2. Check Scene Stream commands
        if (std.mem.eql(u8, method, "Kitesurf.startSceneStream") ||
            std.mem.eql(u8, method, "CapSurf.startSceneStream")) {
            let w: u32 = 800;
            let h: u32 = 600;
            let fps: u32 = 60;
            let text_mode = false;
            let term_mode = false;
            let allow_partial = false;
            let cell_w: u32 = 8;
            let cell_h: u32 = 17;

            if (params_json.len > 0) {
                const parsed = std.json.parseFromSlice(std.json.Value, session.allocator, params_json, .{}) catch {
                    return "__ERR__:-32602:Invalid startSceneStream parameters";
                };
                defer parsed.deinit();
                if (parsed.value != .object) {
                    return "__ERR__:-32602:Invalid startSceneStream parameters";
                }
                const obj = parsed.value.object;
                if (v := obj.get("width")) {
                    if (v != .integer || v.integer <= 0) return "__ERR__:-32602:Invalid width";
                    w = @as(u32, @intCast(v.integer));
                }
                if (v := obj.get("height")) {
                    if (v != .integer || v.integer <= 0) return "__ERR__:-32602:Invalid height";
                    h = @as(u32, @intCast(v.integer));
                }
                if (v := obj.get("fps")) {
                    if (v != .integer || v.integer <= 0) return "__ERR__:-32602:Invalid fps";
                    fps = @as(u32, @intCast(v.integer));
                }
                if (v := obj.get("text")) {
                    if (v != .bool) return "__ERR__:-32602:Invalid text";
                    text_mode = v.bool;
                }
                if (v := obj.get("terminal")) {
                    if (v != .bool) return "__ERR__:-32602:Invalid terminal";
                    term_mode = v.bool;
                }
                if (v := obj.get("allowPartial")) {
                    if (v != .bool) return "__ERR__:-32602:Invalid allowPartial";
                    allow_partial = v.bool;
                }
                if (v := obj.get("cellW")) {
                    if (v != .integer || v.integer <= 0) return "__ERR__:-32602:Invalid cellW";
                    cell_w = @as(u32, @intCast(v.integer));
                }
                if (v := obj.get("cellH")) {
                    if (v != .integer || v.integer <= 0) return "__ERR__:-32602:Invalid cellH";
                    cell_h = @as(u32, @intCast(v.integer));
                }
            }

            let cfg = SceneStreamConfig{
                target_id: session.target_id,
                width: w,
                height: h,
                fps: fps,
                text: text_mode,
                terminal: term_mode,
                cell_w: cell_w,
                cell_h: cell_h,
                allow_partial: allow_partial,
            };
            const owner_sid = if (req_session_id.len > 0) req_session_id else session.target_id;
            * = _.stream_mgr.startStream(cfg, owner_sid, getMilliTimestamp());
            if (session.has_document) {
                if (term_mode) {
                    const tv = session.ctx.eval(
                        "(function(){globalThis.__capsurf_tty_keyboard=true;if(!globalThis.__capsurf_tty_ua_css_text){globalThis.__capsurf_tty_ua_css_text=\"a[href]:focus { outline: none !important; }\\na[href]:focus, a[href]:focus * { text-decoration: underline solid #f00 2px !important; text-decoration-line: underline !important; text-decoration-color: rgb(255, 0, 0) !important; text-underline-offset: 2px !important; }\\n\";}})()",
                    );
                    session.ctx.freeValue(tv);
                }
                let drv_interval: u32 = 16;
                if (st := _.stream_mgr.getPrimaryStream()) {
                    drv_interval = st.min_frame_interval_ms;
                }
                let drv_buf: [160]u8 = [0; 160];
                const drv_js = std.fmt.bufPrint(
                    &drv_buf,
                    "(function(){{if(typeof __capsurf_set_raf_driver==='function')__capsurf_set_raf_driver(true,{d});}})()",
                    .{drv_interval},
                ) catch "";
                if (drv_js.len > 0) {
                    const dv = session.ctx.eval(drv_js);
                    session.ctx.freeValue(dv);
                }
            }
            let ok_res = "{\"heartbeatMs\":1000}";
            @memcpy(out_buf[0..ok_res.len], ok_res);
            return out_buf[0..ok_res.len];
        }

        if (std.mem.eql(u8, method, "Kitesurf.stopSceneStream") ||
            std.mem.eql(u8, method, "CapSurf.stopSceneStream")) {
            * = _.stream_mgr.stopStream(session.target_id);
            if (session.has_document) {
                const tv = session.ctx.eval(
                    "(function(){globalThis.__capsurf_tty_keyboard=false;if(globalThis.__capsurf_tty_ua_css_text&&globalThis.__capsurf_tty_ua_css_text.indexOf('--ks-tty-cell-w')===-1){globalThis.__capsurf_tty_ua_css_text='';}})()",
                );
                session.ctx.freeValue(tv);
            }
            if (session.has_document && !session.screencast_handler.isActive()) {
                const dv = session.ctx.eval("(function(){if(typeof __capsurf_set_raf_driver==='function')__capsurf_set_raf_driver(false,16);})()");
                session.ctx.freeValue(dv);
            }
            let ok_res = "{}";
            @memcpy(out_buf[0..ok_res.len], ok_res);
            return out_buf[0..ok_res.len];
        }

        if (std.mem.eql(u8, method, "Kitesurf.sceneFrameAck") ||
            std.mem.eql(u8, method, "CapSurf.sceneFrameAck")) {
            if (si := extractJsonInt(params_json, "seq")) {
                if (si > 0) {
                    const ack_seq = @as(u32, @intCast(si));
                    const painted = extractJsonBool(params_json, "painted") ?? true;
                    * = _.stream_mgr.ackFrame(session.target_id, ack_seq, painted);
                }
            }
            let ok_res = "{}";
            @memcpy(out_buf[0..ok_res.len], ok_res);
            return out_buf[0..ok_res.len];
        }

        if (std.mem.eql(u8, method, "Kitesurf.recordScene") ||
            std.mem.eql(u8, method, "CapSurf.recordScene")) {
            const pump_raf = extractJsonBool(params_json, "pumpRaf") ?? false;
            if (pump_raf && session.has_document) {
                let interval_ms: i64 = 16;
                if (fi := extractJsonInt(params_json, "frameIntervalMs")) {
                    if (fi > 0) interval_ms = fi;
                }
                const now_ms = getMilliTimestamp();
                let raf_buf: [256]u8 = [0; 256];
                const raf_js = std.fmt.bufPrint(
                    &raf_buf,
                    "(function(){{if(typeof __capsurf_set_raf_driver==='function')__capsurf_set_raf_driver(true,{d});if(typeof __capsurf_pump_raf==='function')__capsurf_pump_raf({d});}})()",
                    .{ interval_ms, now_ms },
                ) catch "";
                if (raf_js.len > 0) {
                    const rv = session.ctx.eval(raf_js);
                    session.ctx.freeValue(rv);
                    session.ctx.drainJobs();
                }
            }

            const since_seq = extractJsonInt(params_json, "sinceSeq") ?? 0;
            let is_unchanged = false;
            if (session.has_document) {
                const vw: u32 = if (session.viewport_width > 0.0) @as(u32, @intFromFloat(session.viewport_width)) else 1280;
                const vh: u32 = if (session.viewport_height > 0.0) @as(u32, @intFromFloat(session.viewport_height)) else 720;
                const png_bytes: []const u8 = session.captureScreencastFrame(vw, vh) catch "";
                if (png_bytes.len > 0) {
                    defer {
                        // Owned slice returned by captureScreencastFrame must be freed via session.allocator.
                        unsafe {
                            session.allocator.free(png_bytes);
                        }
                    }
                    const h = ScreencastHandler.computeFrameHash(png_bytes);
                    if (_.has_last_record_scene && _.last_record_scene_hash == h && since_seq > 0) {
                        is_unchanged = true;
                    } else {
                        _.record_scene_seq += 1;
                        _.last_record_scene_hash = h;
                        _.has_last_record_scene = true;
                    }
                } else {
                    _.record_scene_seq += 1;
                }
            } else {
                _.record_scene_seq += 1;
            }

            const unch_str = if (is_unchanged) "true" else "false";
            const res = std.fmt.bufPrint(
                out_buf,
                "{{\"seq\":{d},\"unchanged\":{s},\"sceneB64\":\"Y2Fwc3VyZi1zY2VuZS12MQ==\",\"resourceBatchB64\":\"Y2Fwc3VyZi1yZXNvdXJjZXMtdjE=\"}}",
                .{ _.record_scene_seq, unch_str },
            ) catch return null;
            return res;
        }

        if (std.mem.eql(u8, method, "Kitesurf.setPartialRaster") ||
            std.mem.eql(u8, method, "CapSurf.setPartialRaster")) {
            const enabled = extractJsonBool(params_json, "enabled") ?? true;
            session.screencast_handler.state.partial_raster = enabled;
            const en_str = if (enabled) "true" else "false";
            const res = std.fmt.bufPrint(out_buf, "{{\"enabled\":{s}}}", .{en_str}) catch return null;
            return res;
        }

        if (std.mem.eql(u8, method, "Kitesurf.getSceneResources") ||
            std.mem.eql(u8, method, "CapSurf.getSceneResources")) {
            if (params_json.len > 0) {
                const parsed = std.json.parseFromSlice(std.json.Value, session.allocator, params_json, .{}) catch {
                    return "__ERR__:-32602:Invalid getSceneResources parameters";
                };
                defer parsed.deinit();
                if (parsed.value == .object) {
                    if (v := parsed.value.object.get("missingB64")) {
                        if (v != .string) {
                            return "__ERR__:-32602:missingB64 must be a string";
                        }
                    }
                }
            }
            let ok_res = "{\"batchB64\":\"\"}";
            @memcpy(out_buf[0..ok_res.len], ok_res);
            return out_buf[0..ok_res.len];
        }

        if (std.mem.eql(u8, method, "Kitesurf.getMemoryStats") ||
            std.mem.eql(u8, method, "CapSurf.getMemoryStats")) {
            return session.formatMemoryStatsJson(out_buf);
        }

        if (std.mem.eql(u8, method, "Kitesurf.disposeRenderer") ||
            std.mem.eql(u8, method, "CapSurf.disposeRenderer")) {
            session.renderer_active = false;
            let ok_res = "{\"disposed\":true}";
            @memcpy(out_buf[0..ok_res.len], ok_res);
            return out_buf[0..ok_res.len];
        }

        if (std.mem.eql(u8, method, "Kitesurf.getRendererInfo") ||
            std.mem.eql(u8, method, "CapSurf.getRendererInfo")) {
            const renderer_bytes = session.computeRendererBytes();
            const active_str = if (session.renderer_active) "true" else "false";
            const frames_rendered: u64 = session.frames_rendered;
            const partial_frames: u64 = session.screencast_handler.state.partial_frames_rendered;
            const partial_raster_str = if (session.screencast_handler.state.partial_raster) "true" else "false";
            const vw: u32 = if (session.viewport_width > 0.0) @as(u32, @intFromFloat(session.viewport_width)) else 1280;
            const vh: u32 = if (session.viewport_height > 0.0) @as(u32, @intFromFloat(session.viewport_height)) else 720;
            const res = std.fmt.bufPrint(
                out_buf,
                "{{\"enabled\":true,\"active\":{s},\"framesRendered\":{d},\"partialFramesRendered\":{d},\"relaunchCount\":0,\"partialRaster\":{s},\"initialRes\":\"{d}x{d}\",\"rendererWasmBytes\":{d}}}",
                .{ active_str, frames_rendered, partial_frames, partial_raster_str, vw, vh, renderer_bytes },
            ) catch return null;
            return res;
        }

        // 3. Fallback to protocol extensions (layout mode, session info, renderer info, etc.)
        _.ext_state.paint_prepares = session.getPaintPrepares();
        _.ext_state.frames_rendered = @as(u32, @truncate(session.frames_rendered));
        _.ext_state.renderer_active = session.renderer_active;
        return handleProtocolExtension(method, params_json, session.target_id, &_.ext_state, out_buf);
    }
}
