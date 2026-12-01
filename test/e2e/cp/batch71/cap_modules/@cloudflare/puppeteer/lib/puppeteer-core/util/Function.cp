// Migrated from TypeScript (lib/puppeteer-core/util/Function.js) via cap from -ts

import { JsVal } from "cap:js/value";
/**
 * @license
 * Copyright 2023 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
const createdFunctions = Map.init();
/**
 * Creates a function from a string.
 *
 * @internal
 */
fn createFunction(functionValue: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] let fn = createdFunctions.get(functionValue);
    // [ts] if (fn) {
    // [ts] return fn;
    // [ts] }
    // TODO(cap-migrate): dynamic TS metaprogramming not supported in CP: fn = new Function(`return ${functionValue}`)();
    // [ts] createdFunctions.set(functionValue, fn);
    // [ts] return fn;
}
/**
 * @internal
 */
// TODO(cap-migrate): refine TS function
// [ts] fn stringifyFunction(fn: ...args: never): string {
// [ts] let value = fn.toString();
// [ts] const isFunction = value.match("^(async )*function(\\(|\\s)") ||
// [ts] value.match("^(async )*function\\s*\\*\\s*");
// [ts] const isArrow = value.startsWith("(") ||
// [ts] value.match("^async\\s*\\(") ||
// [ts] value.match("^(async)*\\s*(?:[$_\\p{ID_Start}])(?:[$\\u200C\\u200D\\p{ID_Continue}])*\\s*=>");
// [ts] if (!isFunction && !isArrow) {
// This means we might have a function shorthand (e.g. `test(){}`). Let's
// try prefixing.
// [ts] let prefix = "function ";
// [ts] if (value.startsWith("async ")) {
// [ts] prefix = `async ${prefix}`;
// [ts] value = value.substring("async ".length);
// [ts] }
// [ts] value = `${prefix}${value}`;
// [ts] }
// Functions bundled by Wrangler use esbuild's keepNames helper.
// See: https://github.com/cloudflare/workers-sdk/issues/7107
// [ts] return if (globalThis.navigator?.userAgent == "Cloudflare-Workers") `((__name => (${value}))(t => t))` else value;
// [ts] }
/**
 * Replaces `PLACEHOLDER`s with the given replacements.
 *
 * All replacements must be valid JS code.
 *
 * @example
 *
 * ```ts
 * interpolateFunction(() => PLACEHOLDER('test'), {test: 'void 0'});
 * // Equivalent to () => void 0
 * ```
 *
 * @internal
 */
fn interpolateFunction(fn: JsVal, replacements: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] let value = stringifyFunction(fn);
    // [ts] for (const [name, jsValue] of Object.entries(replacements)) {
    // [ts] value = value.replace(RegExp.init(`PLACEHOLDER\\(\\s*(?:'${name}'|"${name}")\\s*\\)`, "g"),
    // Wrapping this ensures tersers that accidentally inline PLACEHOLDER calls
    // are still valid. Without, we may get calls like ()=>{...}() which is
    // not valid.
    // [ts] `(${jsValue})`);
    // [ts] }
    // [ts] return createFunction(value);
}

export { createFunction, interpolateFunction, stringifyFunction };
