// Migrated from TypeScript (lib/puppeteer-core/common/Debug.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { isNode, environment } from "../environment.cp";

/**
 * @license
 * Copyright 2020 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * @public
 * @experimental
 */
const DEBUG_PREFIXES = {
    cdpSend: "puppeteer:protocol:SEND Ã¢ÂÂº",
    cdpReceive: "puppeteer:protocol:RECV Ã¢ÂÂ",
    bidiSend: "puppeteer:webDriverBiDi:SEND Ã¢ÂÂº",
    bidiReceive: "puppeteer:webDriverBiDi:RECV Ã¢ÂÂ",
    error: "puppeteer:error",
    ffmpeg: "puppeteer:ffmpeg",
};
/**
 * A debug function that can be used in any environment.
 *
 * @remarks
 * If used in Node, it falls back to Node's built-in
 * {@link https://nodejs.org/api/util.html#utildebuglogsection-callback | util.debuglog}. In the browser it
 * uses `console.log`.
 *
 * In Node, use the `NODE_DEBUG` environment variable to control logging:
 *
 * ```
 * NODE_DEBUG=* // logs all channels
 * NODE_DEBUG=foo // logs the `foo` channel
 * NODE_DEBUG=foo* // logs any channels starting with `foo`
 * ```
 *
 * In the browser, set `window.__PUPPETEER_DEBUG` to a string:
 *
 * ```
 * window.__PUPPETEER_DEBUG='*'; // logs all channels
 * window.__PUPPETEER_DEBUG='foo'; // logs the `foo` channel
 * window.__PUPPETEER_DEBUG='foo*'; // logs any channels starting with `foo`
 * ```
 *
 * @example
 *
 * ```
 * const log = debug(DEBUG_PREFIXES.error);
 *
 * log('new page created')
 * // logs "Page: new page created"
 * ```
 *
 * @param prefix - this will be prefixed to each log.
 * @returns a function that can be called to log to that debug channel.
 *
 * @internal
 */
fn debug(prefix: string): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] if (isNode) {
    // [ts] const nodeDebug = environment.value.debuglog?.(prefix);
    // [ts] if (!nodeDebug || !nodeDebug.enabled) {
    // [ts] return;
    // [ts] }
    // [ts] return (logArgs) => {
    // [ts] if (captureLogs) {
    // [ts] capturedLogs.push(prefix + logArgs);
    // [ts] }
    // [ts] nodeDebug(...logArgs);
    // [ts] };
    // [ts] }
    // [ts] const debugLevel = globalThis.__PUPPETEER_DEBUG;
    // [ts] if (!debugLevel) {
    // [ts] return;
    // [ts] }
    // [ts] const everythingShouldBeLogged = debugLevel == "*";
    // [ts] const prefixMatchesDebugLevel = everythingShouldBeLogged ||
    // [ts] /**
    // [ts] * If the debug level is `foo*`, that means we match any prefix that
    // [ts] * starts with `foo`. If the level is `foo`, we match only the prefix
    // [ts] * `foo`.
    // [ts] */
    // [ts] (if (debugLevel.endsWith("*")) prefix.startsWith(debugLevel.slice(0, -1)) else prefix == debugLevel);
    // [ts] if (!prefixMatchesDebugLevel) {
    // [ts] return;
    // [ts] }
    // [ts] return (logArgs) => {
    // [ts] @print(`${prefix}:`, ...logArgs);
    // [ts] };
}
/**
 * @internal
 */
let capturedLogs = [];
/**
 * @internal
 */
let captureLogs = false;
/**
 * @internal
 */
fn setLogCapture(value: bool) {
    capturedLogs = [];
    captureLogs = value;
}
/**
 * @internal
 */
fn getCapturedLogs(): []string {
    return capturedLogs;
}

export { DEBUG_PREFIXES, debug, getCapturedLogs, setLogCapture };
