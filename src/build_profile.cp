// src/build_profile.cp
// Compile-time feature flags driven by cpc built-in @build_profile ("full" | "lite").

pub const IS_LITE: bool = std.mem.eql(u8, @build_profile, "lite");
pub const ENABLE_EDITING: bool = !IS_LITE;
pub const ENABLE_WEBMCP: bool = true;
pub const ENABLE_WASM: bool = !IS_LITE;
pub const ENABLE_TEST_DRIVER: bool = !IS_LITE;
pub const ENABLE_CANVAS2D: bool = !IS_LITE;
pub const ENABLE_ANIMATIONS_CSS: bool = !IS_LITE;
pub const ENABLE_PDF_PRINT: bool = !IS_LITE;
pub const ENABLE_CJK_LEGACY_TABLES: bool = !IS_LITE;
pub const ENABLE_CSSOM_FULL_JS: bool = !IS_LITE;
pub const ENABLE_PAINTER_ADVANCED: bool = !IS_LITE;
