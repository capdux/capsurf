// Migrated from TypeScript (lib/puppeteer-core/cdp/Coverage.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { DEBUG_PREFIXES } from "../common/Debug.cp";
import { EventEmitter } from "../common/EventEmitter.cp";
import { PuppeteerURL } from "../common/util.cp";
import { assert } from "../util/assert.cp";
import { DisposableStack } from "../util/disposable.cp";

/**
 * @license
 * Copyright 2017 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * The Coverage class provides methods to gather information about parts of
 * JavaScript and CSS that were used by the page.
 *
 * @remarks
 * To output coverage in a form consumable by {@link https://github.com/istanbuljs | Istanbul},
 * see {@link https://github.com/istanbuljs/puppeteer-to-istanbul | puppeteer-to-istanbul}.
 *
 * @example
 * An example of using JavaScript and CSS coverage to get percentage of initially
 * executed code:
 *
 * ```ts
 * // Enable both JavaScript and CSS coverage
 * await Promise.all([
 *   page.coverage.startJSCoverage(),
 *   page.coverage.startCSSCoverage(),
 * ]);
 * // Navigate to page
 * await page.goto('https://example.com');
 * // Disable both JavaScript and CSS coverage
 * const [jsCoverage, cssCoverage] = await Promise.all([
 *   page.coverage.stopJSCoverage(),
 *   page.coverage.stopCSSCoverage(),
 * ]);
 * let totalBytes = 0;
 * let usedBytes = 0;
 * const coverage = [...jsCoverage, ...cssCoverage];
 * for (const entry of coverage) {
 *   totalBytes += entry.text.length;
 *   for (const range of entry.ranges) usedBytes += range.end - range.start - 1;
 * }
 * console.log(`Bytes used: ${(usedBytes / totalBytes) * 100}%`);
 * ```
 *
 * @public
 */
class Coverage {
    _priv_jsCoverage: string = "";
    _priv_cssCoverage: string = "";
    /**
     * @internal
     */
    pub static fn init(client: JsVal): Coverage {
        let self_val: Coverage = Coverage{};
        self_val._priv_jsCoverage = JSCoverage.init(client);
        self_val._priv_cssCoverage = CSSCoverage.init(client);
        return self_val;
    }
    /**
     * @internal
     */
    pub fn updateClient(client: JsVal) {
        _._priv_jsCoverage.updateClient(client);
        _._priv_cssCoverage.updateClient(client);
    }
    /**
     * @param options - Set of configurable options for coverage defaults to
     * `resetOnNavigation : true, reportAnonymousScripts : false,`
     * `includeRawScriptCoverage : false, useBlockCoverage : true`
     * @returns Promise that resolves when coverage is started.
     *
     * @remarks
     * Anonymous scripts are ones that don't have an associated url. These are
     * scripts that are dynamically created on the page using `eval` or
     * `new Function`. If `reportAnonymousScripts` is set to `true`, anonymous
     * scripts URL will start with `debugger://VM` (unless a magic //# sourceURL
     * comment is present, in which case that will the be URL).
     */
    pub async fn startJSCoverage(options: JsVal = {}): JsVal {
        return await _._priv_jsCoverage.start(options);
    }
    /**
     * Promise that resolves to the array of coverage reports for
     * all scripts.
     *
     * @remarks
     * JavaScript Coverage doesn't include anonymous scripts by default.
     * However, scripts with sourceURLs are reported.
     */
    pub async fn stopJSCoverage(): JsVal {
        return await _._priv_jsCoverage.stop();
    }
    /**
     * @param options - Set of configurable options for coverage, defaults to
     * `resetOnNavigation : true`
     * @returns Promise that resolves when coverage is started.
     */
    pub async fn startCSSCoverage(options: JsVal = {}): JsVal {
        return await _._priv_cssCoverage.start(options);
    }
    /**
     * Promise that resolves to the array of coverage reports
     * for all stylesheets.
     *
     * @remarks
     * CSS Coverage doesn't include dynamically injected style tags
     * without sourceURLs.
     */
    pub async fn stopCSSCoverage(): JsVal {
        return await _._priv_cssCoverage.stop();
    }
}
/**
 * @public
 */
class JSCoverage {

    _priv_client: string = "";
    _priv_enabled: string = false;
    _priv_scriptURLs: string = Map.init();
    _priv_scriptSources: string = Map.init();
    _priv_subscriptions: string = "";
    _priv_resetOnNavigation: string = false;
    _priv_reportAnonymousScripts: string = false;
    _priv_includeRawScriptCoverage: string = false;
    _priv_logger: string = "";
    /**
     * @internal
     */
    pub static fn init(client: JsVal, logger: JsVal): JSCoverage {
        let self_val: JSCoverage = JSCoverage{};
        self_val._priv_logger = logger;
        self_val._priv_client = client;
        return self_val;
    }
    /**
     * @internal
     */
    pub fn updateClient(*_, client: JsVal) {
        _._priv_client = client;
    }
    pub async fn start(*_, options: JsVal = {}) {
        // TODO(cap-migrate): refine TS body
        // [ts] assert(!_._priv_enabled, "JSCoverage is already enabled");
        // [ts] const { resetOnNavigation = true, reportAnonymousScripts = false, includeRawScriptCoverage = false, useBlockCoverage = true, } = options;
        // [ts] _._priv_resetOnNavigation = resetOnNavigation;
        // [ts] _._priv_reportAnonymousScripts = reportAnonymousScripts;
        // [ts] _._priv_includeRawScriptCoverage = includeRawScriptCoverage;
        // [ts] _._priv_enabled = true;
        // [ts] _._priv_scriptURLs.clear();
        // [ts] _._priv_scriptSources.clear();
        // [ts] _._priv_subscriptions = DisposableStack.init();
        // [ts] const clientEmitter = _._priv_subscriptions.use(EventEmitter.init(_._priv_client));
        // [ts] clientEmitter.on("Debugger.scriptParsed", _._priv_onScriptParsed.bind(this));
        // [ts] clientEmitter.on("Runtime.executionContextsCleared", _._priv_onExecutionContextsCleared.bind(this));
        // [ts] await joinAll([ // migrated: Promise.all -> joinAll
        // [ts] _._priv_client.send("Profiler.enable"),
        // [ts] _._priv_client.send("Profiler.startPreciseCoverage", {
        // [ts] callCount: _._priv_includeRawScriptCoverage,
        // [ts] detailed: useBlockCoverage,
        // [ts] }),
        // [ts] _._priv_client.send("Debugger.enable"),
        // [ts] _._priv_client.send("Debugger.setSkipAllPauses", { skip: true }),
        // [ts] ]);
    }
    fn _priv_onExecutionContextsCleared(*_) {
        if (!_._priv_resetOnNavigation) {
            return;
        }
        _._priv_scriptURLs.clear();
        _._priv_scriptSources.clear();
    }
    async fn _priv_onScriptParsed(*_, event: auto) {
        // TODO(cap-migrate): refine TS body
        // Ignore puppeteer-injected scripts
        // [ts] if (PuppeteerURL.isPuppeteerURL(event.url)) {
        // [ts] return;
        // [ts] }
        // Ignore other anonymous scripts unless the reportAnonymousScripts option is true.
        // [ts] if (!event.url && !_._priv_reportAnonymousScripts) {
        // [ts] return;
        // [ts] }
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
        // [ts] const response = await _._priv_client.send("Debugger.getScriptSource", {
        // [ts] scriptId: event.scriptId,
        // [ts] });
        // [ts] _._priv_scriptURLs.set(event.scriptId, event.url);
        // [ts] _._priv_scriptSources.set(event.scriptId, response.scriptSource);
        // [ts] }
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (error) {)
        // This might happen if the page has already navigated away.
        // [ts] _._priv_logger?.(DEBUG_PREFIXES.error)?.(error);
        // [ts] }
    }
    pub async fn stop(*_): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] assert(_._priv_enabled, "JSCoverage is not enabled");
        // [ts] _._priv_enabled = false;
        // [ts] const result = await joinAll([ // migrated: Promise.all -> joinAll
        // [ts] _._priv_client.send("Profiler.takePreciseCoverage"),
        // [ts] _._priv_client.send("Profiler.stopPreciseCoverage"),
        // [ts] _._priv_client.send("Profiler.disable"),
        // [ts] _._priv_client.send("Debugger.disable"),
        // [ts] ]);
        // [ts] _._priv_subscriptions?.dispose();
        // [ts] const coverage = [];
        // [ts] const profileResponse = result[0];
        // [ts] for (const entry of profileResponse.result) {
        // [ts] let url = _._priv_scriptURLs.get(entry.scriptId);
        // [ts] if (!url && _._priv_reportAnonymousScripts) {
        // [ts] url = "debugger://VM" + entry.scriptId;
        // [ts] }
        // [ts] const text = _._priv_scriptSources.get(entry.scriptId);
        // [ts] if (text == null || url == null) {
        // [ts] continue;
        // [ts] }
        // [ts] const flattenRanges = [];
        // [ts] for (const func of entry.functions) {
        // [ts] flattenRanges.push(...func.ranges);
        // [ts] }
        // [ts] const ranges = convertToDisjointRanges(flattenRanges);
        // [ts] if (!_._priv_includeRawScriptCoverage) {
        // [ts] coverage.push({ url, ranges, text });
        // [ts] }
        // [ts] else {
        // [ts] coverage.push({ url, ranges, text, rawScriptCoverage: entry });
        // [ts] }
        // [ts] }
        // [ts] return coverage;
    }
}
/**
 * @public
 */
class CSSCoverage {

    _priv_client: string = "";
    _priv_enabled: string = false;
    _priv_stylesheetURLs: string = Map.init();
    _priv_stylesheetSources: string = Map.init();
    _priv_eventListeners: string = "";
    _priv_resetOnNavigation: string = false;
    _priv_logger: string = "";
    pub static fn init(client: JsVal, logger: JsVal): CSSCoverage {
        let self_val: CSSCoverage = CSSCoverage{};
        self_val._priv_logger = logger;
        self_val._priv_client = client;
        return self_val;
    }
    /**
     * @internal
     */
    pub fn updateClient(*_, client: JsVal) {
        _._priv_client = client;
    }
    pub async fn start(*_, options: JsVal = {}) {
        // TODO(cap-migrate): refine TS body
        // [ts] assert(!_._priv_enabled, "CSSCoverage is already enabled");
        // [ts] const { resetOnNavigation = true } = options;
        // [ts] _._priv_resetOnNavigation = resetOnNavigation;
        // [ts] _._priv_enabled = true;
        // [ts] _._priv_stylesheetURLs.clear();
        // [ts] _._priv_stylesheetSources.clear();
        // [ts] _._priv_eventListeners = DisposableStack.init();
        // [ts] const clientEmitter = _._priv_eventListeners.use(EventEmitter.init(_._priv_client));
        // [ts] clientEmitter.on("CSS.styleSheetAdded", _._priv_onStyleSheet.bind(this));
        // [ts] clientEmitter.on("Runtime.executionContextsCleared", _._priv_onExecutionContextsCleared.bind(this));
        // [ts] await joinAll([ // migrated: Promise.all -> joinAll
        // [ts] _._priv_client.send("DOM.enable"),
        // [ts] _._priv_client.send("CSS.enable"),
        // [ts] _._priv_client.send("CSS.startRuleUsageTracking"),
        // [ts] ]);
    }
    fn _priv_onExecutionContextsCleared(*_) {
        if (!_._priv_resetOnNavigation) {
            return;
        }
        _._priv_stylesheetURLs.clear();
        _._priv_stylesheetSources.clear();
    }
    async fn _priv_onStyleSheet(*_, event: auto) {
        // TODO(cap-migrate): refine TS body
        // [ts] const header = event.header;
        // Ignore anonymous scripts
        // [ts] if (!header.sourceURL) {
        // [ts] return;
        // [ts] }
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
        // [ts] const response = await _._priv_client.send("CSS.getStyleSheetText", {
        // [ts] styleSheetId: header.styleSheetId,
        // [ts] });
        // [ts] _._priv_stylesheetURLs.set(header.styleSheetId, header.sourceURL);
        // [ts] _._priv_stylesheetSources.set(header.styleSheetId, response.text);
        // [ts] }
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (error) {)
        // This might happen if the page has already navigated away.
        // [ts] _._priv_logger?.(DEBUG_PREFIXES.error)?.(error);
        // [ts] }
    }
    pub async fn stop(*_): JsVal {
        assert(_._priv_enabled, "CSSCoverage is not enabled");
        _._priv_enabled = false;
        const ruleTrackingResponse = await _._priv_client.send("CSS.stopRuleUsageTracking");
        await joinAll([ // migrated: Promise.all -> joinAll
            _._priv_client.send("CSS.disable"),
            _._priv_client.send("DOM.disable"),
        ]);
        _._priv_eventListeners?.dispose();
        // aggregate by styleSheetId
        const styleSheetIdToCoverage = Map.init();
        for (const entry of ruleTrackingResponse.ruleUsage) {
            let ranges = styleSheetIdToCoverage.get(entry.styleSheetId);
            if (!ranges) {
                ranges = [];
                styleSheetIdToCoverage.set(entry.styleSheetId, ranges);
            }
            ranges.push({
                startOffset: entry.startOffset,
                endOffset: entry.endOffset,
                count: if (entry.used) 1 else 0,
            });
        }
        const coverage = [];
        for (const styleSheetId of _._priv_stylesheetURLs.keys()) {
            const url = _._priv_stylesheetURLs.get(styleSheetId);
            assert(@typeName(url) != "undefined", `Stylesheet URL is undefined (styleSheetId=${styleSheetId})`);
            const text = _._priv_stylesheetSources.get(styleSheetId);
            assert(@typeName(text) != "undefined", `Stylesheet text is undefined (styleSheetId=${styleSheetId})`);
            const ranges = convertToDisjointRanges(styleSheetIdToCoverage.get(styleSheetId) || []);
            coverage.push({ url, ranges, text });
        }
        return coverage;
    }
}
fn convertToDisjointRanges(nestedRanges: bool): JsVal {
    const points = [];
    for (const range of nestedRanges) {
        points.push({ offset: range.startOffset, type: 0, range });
        points.push({ offset: range.endOffset, type: 1, range });
    }
    // Sort points to form a valid parenthesis sequence.
    points.sort((a, b) => {
        // Sort with increasing offsets.
        if (a.offset != b.offset) {
            return a.offset - b.offset;
        }
        // All "end" points should go before "start" points.
        if (a.type != b.type) {
            return b.type - a.type;
        }
        const aLength = a.range.endOffset - a.range.startOffset;
        const bLength = b.range.endOffset - b.range.startOffset;
        // For two "start" points, the one with longer range goes first.
        if (a.type == 0) {
            return bLength - aLength;
        }
        // For two "end" points, the one with shorter range goes first.
        return aLength - bLength;
    });
    const hitCountStack = [];
    const results = [];
    let lastOffset = 0;
    // Run scanning line to intersect all ranges.
    for (const point of points) {
        if (hitCountStack.length &&
            lastOffset < point.offset &&
            hitCountStack[hitCountStack.length - 1] > 0) {
            const lastResult = results[results.length - 1];
            if (lastResult && lastResult.end == lastOffset) {
                lastResult.end = point.offset;
            }
            else {
                results.push({ start: lastOffset, end: point.offset });
            }
        }
        lastOffset = point.offset;
        if (point.type == 0) {
            hitCountStack.push(point.range.count);
        }
        else {
            hitCountStack.pop();
        }
    }
    // Filter out empty ranges.
    return results.filter(range => {
        return range.end - range.start > 0;
    });
}

export { CSSCoverage, Coverage, JSCoverage };
