// test/unit/cdp/test_device_profile.cp
// Pure white-box unit tests for src/cdp/device_profile.cp (DeviceProfile presets, defaults, and JS injection).

import { test, expect_eq } from "cap:test";
import { DeviceProfile } from "../../../src/cdp/device_profile.cp";

fn strContains(haystack: []const u8, needle: []const u8): bool {
    return std.mem.indexOf(u8, haystack, needle) != null;
}

fn strStartsWith(s: []const u8, prefix: []const u8): bool {
    return std.mem.startsWith(u8, s, prefix);
}

fn strEndsWith(s: []const u8, suffix: []const u8): bool {
    return std.mem.endsWith(u8, s, suffix);
}

fn assertDefaultPrivacyFlags(p: DeviceProfile)! {
    expect_eq(p.block_loopback_probes, false);
    expect_eq(p.canvas_noise_enabled, false);
    expect_eq(p.audio_noise_enabled, false);
    expect_eq(p.privacy_noise_seed, 0);
    expect_eq(p.smooth_input, false);
}

/// Checks delimiter balance and ensures no raw control characters leak into generated JS.
fn assertJsSyntaxSanity(js: []const u8)! {
    let paren_depth: i32 = 0;
    let brace_depth: i32 = 0;
    let bracket_depth: i32 = 0;
    let in_double: bool = false;
    let in_single: bool = false;
    let escaped: bool = false;
    let i: usize = 0;

    while (i < js.len) : (i += 1) {
        const c = js[i];
        // Generated JS must be a single line without raw CR/LF bytes.
        expect_eq(c != '\n', true);
        expect_eq(c != '\r', true);

        if (escaped) {
            escaped = false;
            continue;
        }
        if (in_double) {
            if (c == '\\') {
                escaped = true;
            } else if (c == '"') {
                in_double = false;
            }
            continue;
        }
        if (in_single) {
            if (c == '\\') {
                escaped = true;
            } else if (c == '\'') {
                in_single = false;
            }
            continue;
        }

        switch (c) {
            '"' => in_double = true,
            '\'' => in_single = true,
            '(' => paren_depth += 1,
            ')' => {
                paren_depth -= 1;
                expect_eq(paren_depth >= 0, true);
            },
            '{' => brace_depth += 1,
            '}' => {
                brace_depth -= 1;
                expect_eq(brace_depth >= 0, true);
            },
            '[' => bracket_depth += 1,
            ']' => {
                bracket_depth -= 1;
                expect_eq(bracket_depth >= 0, true);
            },
            * => {},
        }
    }

    expect_eq(in_double, false);
    expect_eq(in_single, false);
    expect_eq(escaped, false);
    expect_eq(paren_depth, 0);
    expect_eq(brace_depth, 0);
    expect_eq(bracket_depth, 0);
}

fn runDefaultsTest()! {
    const p = DeviceProfile{};
    expect_eq(std.mem.eql(u8, p.preset_name, "default"), true);
    expect_eq(std.mem.eql(u8, p.os_name, "Linux"), true);
    expect_eq(std.mem.eql(u8, p.navigator_platform, "Linux x86_64"), true);
    expect_eq(std.mem.eql(u8, p.sec_ch_ua_platform, "\"Linux\""), true);
    expect_eq(std.mem.eql(u8, p.sec_ch_ua_mobile, "?0"), true);
    expect_eq(p.hardware_concurrency, 8);
    expect_eq(p.device_memory, 8);
    expect_eq(p.screen_width, 1920);
    expect_eq(p.screen_height, 1080);
    expect_eq(p.avail_width, 1920);
    expect_eq(p.avail_height, 1040);
    expect_eq(p.color_depth, 24);
    expect_eq(p.device_pixel_ratio, 1.0);
    expect_eq(std.mem.eql(u8, p.locale, "en-US"), true);
    expect_eq(std.mem.eql(u8, p.timezone, "UTC"), true);
    assertDefaultPrivacyFlags(p)?;
}

fn runPresetsTest()! {
    // Unknown & empty preset names return null
    expect_eq(DeviceProfile.fromPreset("") == null, true);
    expect_eq(DeviceProfile.fromPreset("unknown-device") == null, true);

    // macos-m3 & alias "macos"
    const mac_m3_opt = DeviceProfile.fromPreset("macos-m3");
    expect_eq(mac_m3_opt != null, true);
    if (p := mac_m3_opt) {
        expect_eq(std.mem.eql(u8, p.preset_name, "macos-m3"), true);
        expect_eq(std.mem.eql(u8, p.os_name, "macOS"), true);
        expect_eq(std.mem.eql(u8, p.arch, "arm"), true);
        expect_eq(std.mem.eql(u8, p.bitness, "64"), true);
        expect_eq(std.mem.eql(u8, p.navigator_platform, "MacIntel"), true);
        expect_eq(std.mem.eql(u8, p.sec_ch_ua_platform, "\"macOS\""), true);
        expect_eq(std.mem.eql(u8, p.sec_ch_ua_arch, "\"arm\""), true);
        expect_eq(std.mem.eql(u8, p.sec_ch_ua_mobile, "?0"), true);
        expect_eq(strContains(p.user_agent, "Chrome/136.0.0.0"), true);
        expect_eq(strContains(p.user_agent, "Macintosh; Intel Mac OS X"), true);
        expect_eq(p.hardware_concurrency, 8);
        expect_eq(p.device_pixel_ratio, 2.0);
        expect_eq(strContains(p.webgl_renderer, "Apple M3"), true);
        assertDefaultPrivacyFlags(p)?;
    }

    const mac_alias = DeviceProfile.fromPreset("MacOS");
    expect_eq(mac_alias != null, true);
    if (p := mac_alias) {
        expect_eq(std.mem.eql(u8, p.preset_name, "macos-m3"), true);
    }

    // macos-m4
    const mac_m4_opt = DeviceProfile.fromPreset("macos-m4");
    expect_eq(mac_m4_opt != null, true);
    if (p := mac_m4_opt) {
        expect_eq(std.mem.eql(u8, p.preset_name, "macos-m4"), true);
        expect_eq(std.mem.eql(u8, p.navigator_platform, "MacIntel"), true);
        expect_eq(std.mem.eql(u8, p.sec_ch_ua_platform, "\"macOS\""), true);
        expect_eq(strContains(p.user_agent, "Chrome/136.0.0.0"), true);
        expect_eq(p.hardware_concurrency, 10);
        expect_eq(strContains(p.webgl_renderer, "Apple M4"), true);
        assertDefaultPrivacyFlags(p)?;
    }

    // windows-intel & alias "windows"
    const win_intel_opt = DeviceProfile.fromPreset("windows-intel");
    expect_eq(win_intel_opt != null, true);
    if (p := win_intel_opt) {
        expect_eq(std.mem.eql(u8, p.preset_name, "windows-intel"), true);
        expect_eq(std.mem.eql(u8, p.os_name, "Windows"), true);
        expect_eq(std.mem.eql(u8, p.arch, "x86"), true);
        expect_eq(std.mem.eql(u8, p.navigator_platform, "Win32"), true);
        expect_eq(std.mem.eql(u8, p.sec_ch_ua_platform, "\"Windows\""), true);
        expect_eq(std.mem.eql(u8, p.sec_ch_ua_arch, "\"x86\""), true);
        expect_eq(std.mem.eql(u8, p.sec_ch_ua_mobile, "?0"), true);
        expect_eq(strContains(p.user_agent, "Chrome/136.0.0.0"), true);
        expect_eq(strContains(p.user_agent, "Windows NT 10.0; Win64; x64"), true);
        expect_eq(p.device_pixel_ratio, 1.25);
        assertDefaultPrivacyFlags(p)?;
    }

    const win_alias = DeviceProfile.fromPreset("WINDOWS");
    expect_eq(win_alias != null, true);
    if (p := win_alias) {
        expect_eq(std.mem.eql(u8, p.preset_name, "windows-intel"), true);
    }

    // windows-nvidia
    const win_nv_opt = DeviceProfile.fromPreset("windows-nvidia");
    expect_eq(win_nv_opt != null, true);
    if (p := win_nv_opt) {
        expect_eq(std.mem.eql(u8, p.preset_name, "windows-nvidia"), true);
        expect_eq(std.mem.eql(u8, p.os_name, "Windows"), true);
        expect_eq(std.mem.eql(u8, p.navigator_platform, "Win32"), true);
        expect_eq(std.mem.eql(u8, p.sec_ch_ua_platform, "\"Windows\""), true);
        expect_eq(strContains(p.user_agent, "Chrome/136.0.0.0"), true);
        expect_eq(p.hardware_concurrency, 12);
        expect_eq(p.screen_width, 2560);
        expect_eq(p.screen_height, 1440);
        expect_eq(strContains(p.webgl_vendor, "NVIDIA"), true);
        expect_eq(strContains(p.webgl_renderer, "RTX 4060"), true);
        assertDefaultPrivacyFlags(p)?;
    }

    // linux-desktop & alias "linux"
    const linux_opt = DeviceProfile.fromPreset("linux-desktop");
    expect_eq(linux_opt != null, true);
    if (p := linux_opt) {
        expect_eq(std.mem.eql(u8, p.preset_name, "linux-desktop"), true);
        expect_eq(std.mem.eql(u8, p.os_name, "Linux"), true);
        expect_eq(std.mem.eql(u8, p.arch, "x86"), true);
        expect_eq(std.mem.eql(u8, p.navigator_platform, "Linux x86_64"), true);
        expect_eq(std.mem.eql(u8, p.sec_ch_ua_platform, "\"Linux\""), true);
        expect_eq(std.mem.eql(u8, p.sec_ch_ua_mobile, "?0"), true);
        expect_eq(strContains(p.user_agent, "Chrome/136.0.0.0"), true);
        expect_eq(strContains(p.user_agent, "X11; Linux x86_64"), true);
        assertDefaultPrivacyFlags(p)?;
    }

    const linux_alias = DeviceProfile.fromPreset("Linux");
    expect_eq(linux_alias != null, true);
    if (p := linux_alias) {
        expect_eq(std.mem.eql(u8, p.preset_name, "linux-desktop"), true);
    }
}

fn runBuildApplyJsTest()! {
    const alloc = std.heap.page_allocator;

    // 1. Default profile generated JS contains expected globals, navigator, Client Hints, and zero-side-effect defaults
    const default_p = DeviceProfile{};
    const default_js_buf = default_p.buildApplyJs(alloc)?;
    const default_js = default_js_buf.asSlice();
    expect_eq(strStartsWith(default_js, "(function(){var g=globalThis;var p={"), true);
    expect_eq(strEndsWith(default_js, "})();"), true);
    expect_eq(strContains(default_js, "__capsurf_device_profile"), true);
    expect_eq(strContains(default_js, "__capsurf_block_loopback_probes"), true);
    expect_eq(strContains(default_js, "__capsurf_canvas_noise_seed"), true);
    expect_eq(strContains(default_js, "__capsurf_audio_noise_seed"), true);
    expect_eq(strContains(default_js, "__capsurf_profile_timezone"), true);
    expect_eq(strContains(default_js, "__capsurf_profile_locale"), true);
    expect_eq(strContains(default_js, "g.navigator"), true);
    expect_eq(strContains(default_js, "userAgentData"), true);
    expect_eq(strContains(default_js, "getHighEntropyValues"), true);
    expect_eq(strContains(default_js, "platformVersion"), true);
    expect_eq(strContains(default_js, "uaFullVersion"), true);
    expect_eq(strContains(default_js, "fullVersionList"), true);
    expect_eq(strContains(default_js, "g.screen"), true);
    expect_eq(strContains(default_js, "devicePixelRatio"), true);
    expect_eq(strContains(default_js, "blockLoopback:false"), true);
    expect_eq(strContains(default_js, "canvasNoise:false"), true);
    expect_eq(strContains(default_js, "audioNoise:false"), true);
    expect_eq(strContains(default_js, "seed:0"), true);
    assertJsSyntaxSanity(default_js)?;

    // 2. Preset profile (macos-m3) injects matching platform, UA, arch, and DPR
    const mac_opt = DeviceProfile.fromPreset("macos-m3");
    expect_eq(mac_opt != null, true);
    if (mac_p := mac_opt) {
        const mac_js_buf = mac_p.buildApplyJs(alloc)?;
        const mac_js = mac_js_buf.asSlice();
        expect_eq(strContains(mac_js, "preset:\"macos-m3\""), true);
        expect_eq(strContains(mac_js, "platform:\"MacIntel\""), true);
        expect_eq(strContains(mac_js, "osName:\"macOS\""), true);
        expect_eq(strContains(mac_js, "arch:\"arm\""), true);
        expect_eq(strContains(mac_js, "Chrome/136.0.0.0"), true);
        expect_eq(strContains(mac_js, "dpr:2.00"), true);
        assertJsSyntaxSanity(mac_js)?;
    }

    // 3. Opt-in privacy flags & special-character JS escaping
    const custom_p = DeviceProfile{
        preset_name: "custom\"quote",
        webgl_vendor: "Vendor\\Path",
        webgl_renderer: "Line1\nLine2\rEnd",
        block_loopback_probes: true,
        canvas_noise_enabled: true,
        audio_noise_enabled: true,
        privacy_noise_seed: 42,
    };
    const custom_js_buf = custom_p.buildApplyJs(alloc)?;
    const custom_js = custom_js_buf.asSlice();
    expect_eq(strContains(custom_js, "preset:\"custom\\\"quote\""), true);
    expect_eq(strContains(custom_js, "webglVendor:\"Vendor\\\\Path\""), true);
    expect_eq(strContains(custom_js, "webglRenderer:\"Line1\\nLine2\\rEnd\""), true);
    expect_eq(strContains(custom_js, "blockLoopback:true"), true);
    expect_eq(strContains(custom_js, "canvasNoise:true"), true);
    expect_eq(strContains(custom_js, "audioNoise:true"), true);
    expect_eq(strContains(custom_js, "seed:42"), true);
    assertJsSyntaxSanity(custom_js)?;
}

fn main() {
    test("1. DeviceProfile Defaults & Privacy Flags Off", () => {
        runDefaultsTest() catch unreachable;
    });

    test("2. DeviceProfile Built-in Presets & UA/Platform Matching", () => {
        runPresetsTest() catch unreachable;
    });

    test("3. DeviceProfile buildApplyJs Content, Flags & Escaping", () => {
        runBuildApplyJsTest() catch unreachable;
    });
}
