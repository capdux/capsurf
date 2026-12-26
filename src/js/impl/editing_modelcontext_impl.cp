// src/js/impl/editing_modelcontext_impl.cp
// Profile-gated thin entry point for ModelContext (WebMCP) and W3C Editing Commands.
// Under `--profile=lite`, the entire ~26k-line editing engine is statically eliminated
// at compile time via `@build_profile`, while WebMCP (`model_context_impl.cp`) stays active.

import * as BuildProfile from "../../build_profile.cp";
import { JSContext, JSValue } from "../qjs_engine.cp";
import { registerModelContext } from "./model_context_impl.cp";
import { registerEditingCommands } from "./editing/editing_dispatch.cp";

pub fn registerEditingModelContext(ctx: *JSContext, global: JSValue) {
    registerModelContext(ctx, global);
    comptime if (BuildProfile.ENABLE_EDITING) {
        registerEditingCommands(ctx, global);
    }
}
