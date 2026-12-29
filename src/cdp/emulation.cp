// src/cdp/emulation.cp
// CDP Emulation Domain & Viewport Clamping for CapSurf
// Migrated from vendor/kitesurf/packages/engine/src/cdp/viewport.ts

import { CdpRequest, CdpResponse, extractJsonString, extractJsonInt, extractJsonFloat, extractJsonBool, extractJsonArray } from "./types.cp";
import { CdpPageSession } from "./session.cp";

@c {
    fn setenv(name: [*:0]const u8, value: [*:0]const u8, overwrite: i32): i32;
    fn unsetenv(name: [*:0]const u8): i32;
    fn tzset();
}

pub const DEFAULT_VIEWPORT_WIDTH: f32 = 1280.0;
pub const DEFAULT_VIEWPORT_HEIGHT: f32 = 720.0;
pub const MAX_SIDE: f32 = 2560.0;
pub const MIN_DIM: f32 = 16.0;
pub const MAX_PIXELS: f32 = 2560.0 * 1440.0;

pub struct ViewportSize {
    width: f32 = DEFAULT_VIEWPORT_WIDTH;
    height: f32 = DEFAULT_VIEWPORT_HEIGHT;
}

pub class Viewport {
    static fn clampSide(n: f32): f32 {
        if (std.math.isNan(n) || std.math.isInf(n)) return MIN_DIM;
        return @max(MIN_DIM, @min(MAX_SIDE, @floor(n)));
    }

    pub static fn clampViewport(w: f32, h: f32): ViewportSize {
        let width = clampSide(w);
        let height = clampSide(h);
        const px = width * height;
        if (px > MAX_PIXELS) {
            const scale = @sqrt(MAX_PIXELS / px);
            width = @max(MIN_DIM, @floor(width * scale));
            height = @max(MIN_DIM, @floor(height * scale));
        }
        return ViewportSize{ width: width, height: height };
    }
}

pub struct EmulationHandler {
    pub static fn handle(session: *CdpPageSession, req: CdpRequest, out_buf: []u8): CdpResponse {
        * = out_buf;

        // 1. Device metrics & screen viewport override
        if (std.mem.eql(u8, req.method, "Emulation.setDeviceMetricsOverride")) {
            const req_w = extractJsonInt(req.params_raw, "width") ?? 0;
            const req_h = extractJsonInt(req.params_raw, "height") ?? 0;
            const dsf = extractJsonInt(req.params_raw, "deviceScaleFactor") ?? 0;

            const w_f32: f32 = if (req_w > 0) @floatFromInt(req_w) else DEFAULT_VIEWPORT_WIDTH;
            const h_f32: f32 = if (req_h > 0) @floatFromInt(req_h) else DEFAULT_VIEWPORT_HEIGHT;
            const clamped = Viewport.clampViewport(w_f32, h_f32);

            session.viewport_width = clamped.width;
            session.viewport_height = clamped.height;
            session.layout.viewport_width = clamped.width;
            session.layout.viewport_height = clamped.height;
            if (dsf > 0) {
                session.device_scale_factor = @floatFromInt(dsf);
            }
            if (dctx := session.dom_ctx) {
                dctx.emulated_media_print = session.emulated_media_print;
                dctx.device_scale_factor = session.device_scale_factor;
                dctx.layout_dirty = true;
            }

            // Check if "mobile" flag is set
            if (std.mem.indexOf(u8, req.params_raw, "\"mobile\":true") != null) {
                session.is_mobile = true;
            } else if (std.mem.indexOf(u8, req.params_raw, "\"mobile\":false") != null) {
                session.is_mobile = false;
            }

            if (session.has_document) {
                let js_buf: [1024]u8 = [0; 1024];
                const js_expr = std.fmt.bufPrint(
                    &js_buf,
                    "(() => {{ const w = {d}; const h = {d}; const dpr = {d}; if (typeof window !== 'undefined') {{ window.innerWidth = w; window.innerHeight = h; if (dpr > 0) window.devicePixelRatio = dpr; }} if (typeof global !== 'undefined') {{ global.innerWidth = w; global.innerHeight = h; if (dpr > 0) global.devicePixelRatio = dpr; }} if (typeof globalThis !== 'undefined') {{ globalThis.innerWidth = w; globalThis.innerHeight = h; if (dpr > 0) globalThis.devicePixelRatio = dpr; }} }})()",
                    .{ @as(i64, @intFromFloat(clamped.width)), @as(i64, @intFromFloat(clamped.height)), @as(i64, @intFromFloat(session.device_scale_factor)) },
                ) catch null;
                if (e := js_expr) {
                    const val = session.ctx.eval(e);
                    session.ctx.freeValue(val);
                }
                session.ensureLayout();
            }

            return CdpResponse.ok(req.id, "{}");
        }

        // 2. Clear device metrics override to defaults
        if (std.mem.eql(u8, req.method, "Emulation.clearDeviceMetricsOverride")) {
            session.viewport_width = DEFAULT_VIEWPORT_WIDTH;
            session.viewport_height = DEFAULT_VIEWPORT_HEIGHT;
            session.layout.viewport_width = DEFAULT_VIEWPORT_WIDTH;
            session.layout.viewport_height = DEFAULT_VIEWPORT_HEIGHT;
            session.device_scale_factor = 1.0;
            session.is_mobile = false;
            if (dctx := session.dom_ctx) {
                dctx.emulated_media_print = session.emulated_media_print;
                dctx.device_scale_factor = 1.0;
                dctx.layout_dirty = true;
            }
            if (session.has_document) {
                const rst = session.ctx.eval("(() => { if (typeof window !== 'undefined') window.devicePixelRatio = 1; if (typeof global !== 'undefined') global.devicePixelRatio = 1; if (typeof globalThis !== 'undefined') globalThis.devicePixelRatio = 1; })()");
                session.ctx.freeValue(rst);
                session.ensureLayout();
            }
            return CdpResponse.ok(req.id, "{}");
        }

        // 3. UserAgent override
        if (std.mem.eql(u8, req.method, "Emulation.setUserAgentOverride")) {
            const ua = extractJsonString(req.params_raw, "userAgent") ?? "";
            session.setUserAgentOverride(ua);
            return CdpResponse.ok(req.id, "{}");
        }

        // 3.5. Emulated media override (e.g., "print", "", and features array)
        // Kitesurf f3bd97f: omitting `media` resets emulated media to default (matching Chrome).
        if (std.mem.eql(u8, req.method, "Emulation.setEmulatedMedia")) {
            if (raw_media := extractJsonString(req.params_raw, "media")) {
                const mlen = @min(raw_media.len, session.emulated_media_buf.len);
                if (mlen > 0) @memcpy(session.emulated_media_buf[0..mlen], raw_media[0..mlen]);
                session.emulated_media_len = mlen;
                session.emulated_media_print = std.ascii.eqlIgnoreCase(raw_media, "print");
            } else {
                session.emulated_media_len = 0;
                session.emulated_media_print = false;
            }
            if (raw_features := extractJsonArray(req.params_raw, "features")) {
                const flen = @min(raw_features.len, session.emulated_features_buf.len);
                if (flen > 0) @memcpy(session.emulated_features_buf[0..flen], raw_features[0..flen]);
                session.emulated_features_len = flen;
                session.dark_color_scheme = std.mem.indexOf(u8, raw_features, "\"prefers-color-scheme\"") != null &&
                    std.mem.indexOf(u8, raw_features, "\"dark\"") != null;
            }
            if (dctx := session.dom_ctx) {
                dctx.emulated_media_print = session.emulated_media_print;
                dctx.layout_dirty = true;
            }
            session.applyEmulatedMediaToJs();
            return CdpResponse.ok(req.id, "{}");
        }

        if (std.mem.eql(u8, req.method, "Emulation.setDefaultBackgroundColorOverride")) {
            if (std.mem.indexOf(u8, req.params_raw, "\"color\"") == null ||
                std.mem.indexOf(u8, req.params_raw, "\"color\":null") != null ||
                std.mem.indexOf(u8, req.params_raw, "\"color\": null") != null) {
                session.has_bg_color_override = false;
                return CdpResponse.ok(req.id, "{}");
            }
            const r_i = extractJsonInt(req.params_raw, "r") ?? 255;
            const g_i = extractJsonInt(req.params_raw, "g") ?? 255;
            const b_i = extractJsonInt(req.params_raw, "b") ?? 255;
            const a_f = extractJsonFloat(req.params_raw, "a") ?? 1.0;
            const r_c: u8 = @as(u8, @intCast(if (r_i < 0) 0 else if (r_i > 255) 255 else r_i));
            const g_c: u8 = @as(u8, @intCast(if (g_i < 0) 0 else if (g_i > 255) 255 else g_i));
            const b_c: u8 = @as(u8, @intCast(if (b_i < 0) 0 else if (b_i > 255) 255 else b_i));
            const a_clamped: f32 = if (a_f < 0.0) 0.0 else if (a_f > 1.0) 1.0 else a_f;
            const a_c: u8 = @as(u8, @intFromFloat(@round(a_clamped * 255.0)));
            session.bg_color_override.r = r_c;
            session.bg_color_override.g = g_c;
            session.bg_color_override.b = b_c;
            session.bg_color_override.a = a_c;
            session.has_bg_color_override = true;
            return CdpResponse.ok(req.id, "{}");
        }

        // 4. Touch emulation
        if (std.mem.eql(u8, req.method, "Emulation.setTouchEmulationEnabled")) {
            const enabled = extractJsonBool(req.params_raw, "enabled") ?? false;
            const mtp_opt = extractJsonInt(req.params_raw, "maxTouchPoints");
            session.touch_emulation_enabled = enabled;
            if (enabled) {
                session.max_touch_points = if (mtp_opt != null && mtp_opt.? > 0) @as(i32, @intCast(mtp_opt.?)) else 1;
            } else {
                session.max_touch_points = 0;
            }
            session.applyTouchEmulationToJs();
            return CdpResponse.ok(req.id, "{}");
        }

        // 5. Script execution disabled
        if (std.mem.eql(u8, req.method, "Emulation.setScriptExecutionDisabled")) {
            const disabled = extractJsonBool(req.params_raw, "value") ?? false;
            session.script_execution_disabled = disabled;
            session.applyScriptExecutionDisabledToJs();
            return CdpResponse.ok(req.id, "{}");
        }

        // 6. Geolocation override
        if (std.mem.eql(u8, req.method, "Emulation.setGeolocationOverride")) {
            const lat_opt = extractJsonFloat(req.params_raw, "latitude");
            const lon_opt = extractJsonFloat(req.params_raw, "longitude");
            if (lat_opt != null && lon_opt != null) {
                session.has_geolocation_override = true;
                session.geo_latitude = lat_opt.?;
                session.geo_longitude = lon_opt.?;
                session.geo_accuracy = extractJsonFloat(req.params_raw, "accuracy") ?? 1.0;
            } else {
                session.has_geolocation_override = false;
            }
            session.applyGeolocationOverrideToJs();
            return CdpResponse.ok(req.id, "{}");
        }

        if (std.mem.eql(u8, req.method, "Emulation.clearGeolocationOverride")) {
            session.has_geolocation_override = false;
            session.applyGeolocationOverrideToJs();
            return CdpResponse.ok(req.id, "{}");
        }

        // 7. Timezone Override
        if (std.mem.eql(u8, req.method, "Emulation.setTimezoneOverride")) {
            const tz_id = extractJsonString(req.params_raw, "timezoneId") ?? "";
            if (tz_id.len == 0) {
                * = unsetenv("TZ");
                tzset();
            } else if (tz_id.len < 127) {
                let tz_buf: [128]u8 = [0; 128];
                @memcpy(tz_buf[0..tz_id.len], tz_id);
                tz_buf[tz_id.len] = 0;
                * = setenv("TZ", unsafe { @ptrCast(&tz_buf[0]) }, 1);
                tzset();
            }
            return CdpResponse.ok(req.id, "{}");
        }

        // 8. Idle Override
        if (std.mem.eql(u8, req.method, "Emulation.setIdleOverride")) {
            session.has_idle_override = true;
            session.idle_is_user_active = extractJsonBool(req.params_raw, "isUserActive") ?? true;
            session.idle_is_screen_unlocked = extractJsonBool(req.params_raw, "isScreenUnlocked") ?? true;
            session.applyIdleOverrideToJs(true);
            return CdpResponse.ok(req.id, "{}");
        }

        if (std.mem.eql(u8, req.method, "Emulation.clearIdleOverride")) {
            session.has_idle_override = false;
            session.idle_is_user_active = true;
            session.idle_is_screen_unlocked = true;
            session.applyIdleOverrideToJs(true);
            return CdpResponse.ok(req.id, "{}");
        }

        // 9. Locale & Focus/VirtualTime stubs
        if (std.mem.eql(u8, req.method, "Emulation.setLocaleOverride") ||
            std.mem.eql(u8, req.method, "Emulation.setFocusEmulationEnabled") ||
            std.mem.eql(u8, req.method, "Emulation.setVirtualTimePolicy")) {
            return CdpResponse.ok(req.id, "{}");
        }

        return CdpResponse.ok(req.id, "{}");
    }
}
