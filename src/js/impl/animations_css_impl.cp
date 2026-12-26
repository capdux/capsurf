// src/js/impl/animations_css_impl.cp
// Profile-gated thin entry point for the CSS Animations & Transitions Engine.
// Submodules live under src/js/impl/anim/.
// Under `--profile=lite`, the entire CSS/WAAPI animation engine is statically
// eliminated at compile time via `@build_profile`.

import * as BuildProfile from "../../build_profile.cp";
import { JSRuntime, JSContext, JSValue } from "../qjs_engine.cp";
import * as AnimWebApi from "./anim/anim_web_api.cp";
import * as AnimSnapshotReg from "./anim/anim_snapshot_reg.cp";

pub let g_css_transition_class_id: u32 = 0;
pub let g_css_animation_class_id: u32 = 0;
pub let g_css_anim_engine_state_class_id: u32 = 0;
pub let g_el_css_anim_state_class_id: u32 = 0;

pub fn registerAnimationsCssClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    comptime if (BuildProfile.ENABLE_ANIMATIONS_CSS) {
        AnimSnapshotReg.registerAnimationsCssClasses(ctx, rt, global_obj);
        g_css_transition_class_id = AnimWebApi.g_css_transition_class_id;
        g_css_animation_class_id = AnimWebApi.g_css_animation_class_id;
        g_css_anim_engine_state_class_id = AnimWebApi.g_css_anim_engine_state_class_id;
        g_el_css_anim_state_class_id = AnimWebApi.g_el_css_anim_state_class_id;
    } else {
        * = ctx;
        * = rt;
        * = global_obj;
    }
}
