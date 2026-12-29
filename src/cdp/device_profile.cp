// src/cdp/device_profile.cp
// Self-consistent per-session DeviceProfile presets (OS/Platform, UA, Client Hints,
// Screen metrics, Locale/Timezone, Loopback port-scan protection, and opt-in privacy noise).
// Reference presets aligned with _ref/Moltskin-Browser/packages/js/src/presets.mjs (MIT).

import { OwnedBytes } from "cap:col";

pub struct DeviceProfile {
    preset_name: []const u8 = "default",
    os_name: []const u8 = "Linux",
    os_version: []const u8 = "6.8.0",
    arch: []const u8 = "x86_64",
    bitness: []const u8 = "64",
    navigator_platform: []const u8 = "Linux x86_64",
    user_agent: []const u8 = "",
    sec_ch_ua_platform: []const u8 = "\"Linux\"",
    sec_ch_ua_platform_version: []const u8 = "\"6.8.0\"",
    sec_ch_ua_arch: []const u8 = "\"x86\"",
    sec_ch_ua_bitness: []const u8 = "\"64\"",
    sec_ch_ua_mobile: []const u8 = "?0",
    hardware_concurrency: u32 = 8,
    device_memory: u32 = 8,
    screen_width: u32 = 1920,
    screen_height: u32 = 1080,
    avail_width: u32 = 1920,
    avail_height: u32 = 1040,
    color_depth: u32 = 24,
    device_pixel_ratio: f64 = 1.0,
    locale: []const u8 = "en-US",
    accept_language: []const u8 = "en-US,en;q=0.9",
    timezone: []const u8 = "UTC",
    webgl_vendor: []const u8 = "Google Inc. (Intel)",
    webgl_renderer: []const u8 = "ANGLE (Intel, Mesa Intel(R) UHD Graphics, OpenGL 4.6)",
    // Security & opt-in privacy controls (all disabled by default to preserve WPT bit-exactness)
    block_loopback_probes: bool = false,
    canvas_noise_enabled: bool = false,
    audio_noise_enabled: bool = false,
    privacy_noise_seed: u64 = 0,
    smooth_input: bool = false,

    static fn fromPreset(name: []const u8): DeviceProfile? {
        if (std.ascii.eqlIgnoreCase(name, "macos-m3") || std.ascii.eqlIgnoreCase(name, "macos")) {
            return DeviceProfile{
                preset_name: "macos-m3",
                os_name: "macOS",
                os_version: "15.5.0",
                arch: "arm",
                bitness: "64",
                navigator_platform: "MacIntel",
                user_agent: "Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/136.0.0.0 Safari/537.36",
                sec_ch_ua_platform: "\"macOS\"",
                sec_ch_ua_platform_version: "\"15.5.0\"",
                sec_ch_ua_arch: "\"arm\"",
                sec_ch_ua_bitness: "\"64\"",
                sec_ch_ua_mobile: "?0",
                hardware_concurrency: 8,
                device_memory: 8,
                screen_width: 1512,
                screen_height: 982,
                avail_width: 1512,
                avail_height: 902,
                color_depth: 24,
                device_pixel_ratio: 2.0,
                locale: "en-US",
                accept_language: "en-US,en;q=0.9",
                timezone: "America/Los_Angeles",
                webgl_vendor: "Google Inc. (Apple)",
                webgl_renderer: "ANGLE (Apple, ANGLE Metal Renderer: Apple M3, Unspecified Version)",
            };
        }
        if (std.ascii.eqlIgnoreCase(name, "macos-m4")) {
            return DeviceProfile{
                preset_name: "macos-m4",
                os_name: "macOS",
                os_version: "15.5.0",
                arch: "arm",
                bitness: "64",
                navigator_platform: "MacIntel",
                user_agent: "Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/136.0.0.0 Safari/537.36",
                sec_ch_ua_platform: "\"macOS\"",
                sec_ch_ua_platform_version: "\"15.5.0\"",
                sec_ch_ua_arch: "\"arm\"",
                sec_ch_ua_bitness: "\"64\"",
                sec_ch_ua_mobile: "?0",
                hardware_concurrency: 10,
                device_memory: 8,
                screen_width: 1512,
                screen_height: 982,
                avail_width: 1512,
                avail_height: 902,
                color_depth: 24,
                device_pixel_ratio: 2.0,
                locale: "en-US",
                accept_language: "en-US,en;q=0.9",
                timezone: "America/Los_Angeles",
                webgl_vendor: "Google Inc. (Apple)",
                webgl_renderer: "ANGLE (Apple, ANGLE Metal Renderer: Apple M4, Unspecified Version)",
            };
        }
        if (std.ascii.eqlIgnoreCase(name, "windows-intel") || std.ascii.eqlIgnoreCase(name, "windows")) {
            return DeviceProfile{
                preset_name: "windows-intel",
                os_name: "Windows",
                os_version: "15.0.0",
                arch: "x86",
                bitness: "64",
                navigator_platform: "Win32",
                user_agent: "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/136.0.0.0 Safari/537.36",
                sec_ch_ua_platform: "\"Windows\"",
                sec_ch_ua_platform_version: "\"15.0.0\"",
                sec_ch_ua_arch: "\"x86\"",
                sec_ch_ua_bitness: "\"64\"",
                sec_ch_ua_mobile: "?0",
                hardware_concurrency: 8,
                device_memory: 8,
                screen_width: 1920,
                screen_height: 1080,
                avail_width: 1920,
                avail_height: 1040,
                color_depth: 24,
                device_pixel_ratio: 1.25,
                locale: "en-US",
                accept_language: "en-US,en;q=0.9",
                timezone: "America/New_York",
                webgl_vendor: "Google Inc. (Intel)",
                webgl_renderer: "ANGLE (Intel, Intel(R) Iris(R) Xe Graphics (0x00009A49) Direct3D11 vs_5_0 ps_5_0, D3D11)",
            };
        }
        if (std.ascii.eqlIgnoreCase(name, "windows-nvidia")) {
            return DeviceProfile{
                preset_name: "windows-nvidia",
                os_name: "Windows",
                os_version: "15.0.0",
                arch: "x86",
                bitness: "64",
                navigator_platform: "Win32",
                user_agent: "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/136.0.0.0 Safari/537.36",
                sec_ch_ua_platform: "\"Windows\"",
                sec_ch_ua_platform_version: "\"15.0.0\"",
                sec_ch_ua_arch: "\"x86\"",
                sec_ch_ua_bitness: "\"64\"",
                sec_ch_ua_mobile: "?0",
                hardware_concurrency: 12,
                device_memory: 8,
                screen_width: 2560,
                screen_height: 1440,
                avail_width: 2560,
                avail_height: 1400,
                color_depth: 24,
                device_pixel_ratio: 1.0,
                locale: "en-US",
                accept_language: "en-US,en;q=0.9",
                timezone: "America/New_York",
                webgl_vendor: "Google Inc. (NVIDIA)",
                webgl_renderer: "ANGLE (NVIDIA, NVIDIA GeForce RTX 4060 Direct3D11 vs_5_0 ps_5_0, D3D11)",
            };
        }
        if (std.ascii.eqlIgnoreCase(name, "linux-desktop") || std.ascii.eqlIgnoreCase(name, "linux")) {
            return DeviceProfile{
                preset_name: "linux-desktop",
                os_name: "Linux",
                os_version: "6.8.0",
                arch: "x86",
                bitness: "64",
                navigator_platform: "Linux x86_64",
                user_agent: "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/136.0.0.0 Safari/537.36",
                sec_ch_ua_platform: "\"Linux\"",
                sec_ch_ua_platform_version: "\"6.8.0\"",
                sec_ch_ua_arch: "\"x86\"",
                sec_ch_ua_bitness: "\"64\"",
                sec_ch_ua_mobile: "?0",
                hardware_concurrency: 8,
                device_memory: 8,
                screen_width: 1920,
                screen_height: 1080,
                avail_width: 1920,
                avail_height: 1040,
                color_depth: 24,
                device_pixel_ratio: 1.0,
                locale: "en-US",
                accept_language: "en-US,en;q=0.9",
                timezone: "UTC",
                webgl_vendor: "Google Inc. (Intel)",
                webgl_renderer: "ANGLE (Intel, Mesa Intel(R) UHD Graphics, OpenGL 4.6)",
            };
        }
        return null;
    }

    /// Generates an idempotent JS snippet that synchronizes Navigator, UserAgentData (Client Hints),
    /// Screen metrics, Intl/Timezone metadata, and opt-in privacy/security flags in Window + Workers.
    fn buildApplyJs(allocator: std.mem.Allocator): OwnedBytes! {
        let out = OwnedBytes.init(allocator);
        out.appendSlice("(function(){var g=globalThis;var p={")?;
        let num_buf: [64]u8 = undefined;

        out.appendSlice("preset:")?;
        dpAppendJsString(&out, _.preset_name)?;
        out.appendSlice(",platform:")?;
        dpAppendJsString(&out, _.navigator_platform)?;
        out.appendSlice(",ua:")?;
        dpAppendJsString(&out, _.user_agent)?;
        out.appendSlice(",osName:")?;
        dpAppendJsString(&out, _.os_name)?;
        out.appendSlice(",osVersion:")?;
        dpAppendJsString(&out, _.os_version)?;
        out.appendSlice(",arch:")?;
        dpAppendJsString(&out, _.arch)?;
        out.appendSlice(",bitness:")?;
        dpAppendJsString(&out, _.bitness)?;
        out.appendSlice(",locale:")?;
        dpAppendJsString(&out, _.locale)?;
        out.appendSlice(",acceptLanguage:")?;
        dpAppendJsString(&out, _.accept_language)?;
        out.appendSlice(",timezone:")?;
        dpAppendJsString(&out, _.timezone)?;
        out.appendSlice(",webglVendor:")?;
        dpAppendJsString(&out, _.webgl_vendor)?;
        out.appendSlice(",webglRenderer:")?;
        dpAppendJsString(&out, _.webgl_renderer)?;

        const nums = std.fmt.bufPrint(
            &num_buf,
            ",hc:{d},mem:{d},sw:{d},sh:{d},aw:{d},ah:{d},cd:{d},dpr:{d:.2}",
            .{ _.hardware_concurrency, _.device_memory, _.screen_width, _.screen_height, _.avail_width, _.avail_height, _.color_depth, _.device_pixel_ratio },
        ) catch "";
        out.appendSlice(nums)?;

        const flags = std.fmt.bufPrint(
            &num_buf,
            ",blockLoopback:{s},canvasNoise:{s},audioNoise:{s},seed:{d}",
            .{
                if (_.block_loopback_probes) "true" else "false",
                if (_.canvas_noise_enabled) "true" else "false",
                if (_.audio_noise_enabled) "true" else "false",
                _.privacy_noise_seed,
            },
        ) catch "";
        out.appendSlice(flags)?;

        out.appendSlice("};")?;
        out.appendSlice(
            "var defHid=function(o,k,v){try{Object.defineProperty(o,k,{value:v,configurable:true,writable:true,enumerable:false});}catch(_){}};" ++
            "defHid(g,'__capsurf_device_profile',p);" ++
            "defHid(g,'__capsurf_block_loopback_probes',p.blockLoopback);" ++
            "defHid(g,'__capsurf_canvas_noise_seed',p.canvasNoise?(p.seed||1):0);" ++
            "defHid(g,'__capsurf_audio_noise_seed',p.audioNoise?(p.seed||1):0);" ++
            "defHid(g,'__capsurf_profile_timezone',p.timezone);" ++
            "defHid(g,'__capsurf_profile_locale',p.locale);" ++
            "if(g.navigator){" ++
            "  var dpNav=function(k,val){try{Object.defineProperty(g.navigator,k,{get:function(){return val;},configurable:true,enumerable:true});}catch(_){}};" ++
            "  if(p.ua)dpNav('userAgent',p.ua);" ++
            "  if(p.platform)dpNav('platform',p.platform);" ++
            "  dpNav('hardwareConcurrency',p.hc);" ++
            "  dpNav('deviceMemory',p.mem);" ++
            "  if(p.locale){dpNav('language',p.locale);dpNav('languages',Object.freeze([p.locale,p.locale.split('-')[0]]));}" ++
            "  var uad={brands:[{brand:'Chromium',version:'136'},{brand:'Not.A/Brand',version:'99'}],mobile:false,platform:p.osName," ++
            "    getHighEntropyValues:function(hints){var res={brands:this.brands,mobile:false,platform:p.osName};" ++
            "      if(Array.isArray(hints)){for(var i=0;i<hints.length;i++){var h=hints[i];" ++
            "        if(h==='architecture')res.architecture=p.arch;" ++
            "        else if(h==='bitness')res.bitness=p.bitness;" ++
            "        else if(h==='platformVersion')res.platformVersion=p.osVersion;" ++
            "        else if(h==='uaFullVersion')res.uaFullVersion='136.0.0.0';" ++
            "        else if(h==='fullVersionList')res.fullVersionList=[{brand:'Chromium',version:'136.0.0.0'},{brand:'Not.A/Brand',version:'99.0.0.0'}];" ++
            "        else if(h==='model')res.model='';" ++
            "      }}return Promise.resolve(res);}," ++
            "    toJSON:function(){return{brands:this.brands,mobile:false,platform:p.osName};}};" ++
            "  dpNav('userAgentData',uad);" ++
            "}" ++
            "if(g.screen){" ++
            "  var dpScr=function(k,val){try{Object.defineProperty(g.screen,k,{get:function(){return val;},configurable:true,enumerable:true});}catch(_){}};" ++
            "  dpScr('width',p.sw);dpScr('height',p.sh);dpScr('availWidth',p.aw);dpScr('availHeight',p.ah);" ++
            "  dpScr('colorDepth',p.cd);dpScr('pixelDepth',p.cd);" ++
            "}" ++
            "try{Object.defineProperty(g,'devicePixelRatio',{get:function(){return p.dpr;},configurable:true,enumerable:true});}catch(_){}" ++
            "})();"
        )?;
        return out;
    }
}

fn dpAppendJsString(out: *OwnedBytes, s: []const u8)! {
    out.appendByte('"')?;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        switch (c) {
            '"' => out.appendSlice("\\\"")?,
            '\\' => out.appendSlice("\\\\")?,
            '\n' => out.appendSlice("\\n")?,
            '\r' => out.appendSlice("\\r")?,
            else => out.appendByte(c)?,
        }
    }
    out.appendByte('"')?;
}
