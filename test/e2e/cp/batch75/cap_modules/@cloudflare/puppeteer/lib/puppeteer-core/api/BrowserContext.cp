// Migrated from TypeScript (lib/puppeteer-core/api/BrowserContext.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { firstValueFrom, merge, from, raceWith } from "../third_party/rxjs/rxjs.cp";
import { DEBUG_PREFIXES } from "../common/Debug.cp";
import { EventEmitter } from "../common/EventEmitter.cp";
import { fromEmitterEvent, filterAsync, timeout } from "../common/util.cp";
import { disposeSymbol, asyncDisposeSymbol } from "../util/disposable.cp";
import { Mutex } from "../util/Mutex.cp";

/**
 * @license
 * Copyright 2017 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * {@link BrowserContext} represents individual user contexts within a
 * {@link Browser | browser}.
 *
 * When a {@link Browser | browser} is launched, it has at least one default
 * {@link BrowserContext | browser context}. Others can be created
 * using {@link Browser.createBrowserContext}. Each context has isolated storage
 * (cookies/localStorage/etc.)
 *
 * {@link BrowserContext} {@link EventEmitter | emits} various events which are
 * documented in the {@link BrowserContextEvent} enum.
 *
 * If a {@link Page | page} opens another {@link Page | page}, e.g. using
 * `window.open`, the popup will belong to the parent {@link Page.browserContext
 * | page's browser context}.
 *
 * @example Creating a new {@link BrowserContext | browser context}:
 *
 * ```ts
 * // Create a new browser context
 * const context = await browser.createBrowserContext();
 * // Create a new page inside context.
 * const page = await context.newPage();
 * // ... do stuff with page ...
 * await page.goto('https://example.com');
 * // Dispose context once it's no longer needed.
 * await context.close();
 * ```
 *
 * @remarks
 *
 * In Chrome all non-default contexts are incognito,
 * and {@link Browser.defaultBrowserContext | default browser context}
 * might be incognito if you provide the `--incognito` argument when launching
 * the browser.
 *
 * @public
 */
class BrowserContext extends EventEmitter {

    _priv_logger: string = "";
    /**
     * @internal
     */
    pub static fn init(logger: JsVal): BrowserContext {
        let self_val: BrowserContext = BrowserContext{};
        // [cap-migrate] super(undefined, logger);
        self_val._priv_logger = logger;
        return self_val;
    }
    /**
     * @internal
     */
    pub fn get_logger(): JsVal {
        return _._priv_logger;
    }
    /**
     * If defined, indicates an ongoing screenshot operation.
     */
    _priv_pageScreenshotMutex: string = "";
    _priv_screenshotOperationsCount: string = 0;
    /**
     * @internal
     */
    pub fn startScreenshot(*_): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] const mutex = _._priv_pageScreenshotMutex || Mutex.init();
        // [ts] _._priv_pageScreenshotMutex = mutex;
        // [ts] _._priv_screenshotOperationsCount++;
        // [ts] return mutex.acquire(() => {
        // [ts] _._priv_screenshotOperationsCount--;
        // [ts] if (_._priv_screenshotOperationsCount == 0) {
        // Remove the mutex to indicate no ongoing screenshot operation.
        // [ts] _._priv_pageScreenshotMutex = null;
        // [ts] }
        // [ts] });
    }
    /**
     * @internal
     */
    pub fn waitForScreenshotOperations(): JsVal {
        return _._priv_pageScreenshotMutex?.acquire();
    }
    /**
     * Waits until a {@link Target | target} matching the given `predicate`
     * appears and returns it.
     *
     * This will look all open {@link BrowserContext | browser contexts}.
     *
     * @example Finding a target for a page opened via `window.open`:
     *
     * ```ts
     * await page.evaluate(() => window.open('https://www.example.com/'));
     * const newWindowTarget = await browserContext.waitForTarget(
     *   target => target.url() === 'https://www.example.com/',
     * );
     * ```
     */
    pub async fn waitForTarget(predicate: JsVal, options: JsVal = {}): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] const { timeout: ms = 30000 } = options;
        // [ts] return await firstValueFrom(merge(fromEmitterEvent(this, "targetcreated" /* BrowserContextEvent.TargetCreated */), fromEmitterEvent(this, "targetchanged" /* BrowserContextEvent.TargetChanged */), from(_.targets())).pipe(filterAsync(predicate), raceWith(timeout(ms))));
    }
    /**
     * Removes cookie in this browser context.
     *
     * @param cookies - Complete {@link Cookie | cookie} object to be removed.
     */
    pub async fn deleteCookie(cookies: []JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] return await _.setCookie(...cookies.map(cookie => {
        // [ts] return {
        // [ts] ...cookie,
        // [ts] expires: 1,
        // [ts] };
        // [ts] }));
    }
    /**
     * Deletes cookies matching the provided filters in this browser context.
     *
     * @param filters - {@link DeleteCookiesRequest}
     */
    pub async fn deleteMatchingCookies(filters: []JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] const cookies = await _.cookies();
        // [ts] const cookiesToDelete = cookies.filter(cookie => {
        // [ts] return filters.some(filter => {
        // [ts] if (filter.name == cookie.name) {
        // [ts] if (filter.domain != null && filter.domain == cookie.domain) {
        // [ts] return true;
        // [ts] }
        // [ts] if (filter.path != null && filter.path == cookie.path) {
        // [ts] return true;
        // [ts] }
        // [ts] if (filter.partitionKey != null &&
        // [ts] cookie.partitionKey != null) {
        // [ts] if (@typeName(cookie.partitionKey) != "object") {
        // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('Unexpected string partition key');)
        // [ts] }
        // [ts] if (@typeName(filter.partitionKey) == "string") {
        // [ts] if (filter.partitionKey == cookie.partitionKey?.sourceOrigin) {
        // [ts] return true;
        // [ts] }
        // [ts] }
        // [ts] else {
        // [ts] if (filter.partitionKey.sourceOrigin ==
        // [ts] cookie.partitionKey?.sourceOrigin) {
        // [ts] return true;
        // [ts] }
        // [ts] }
        // [ts] }
        // [ts] if (filter.url != null) {
        // [ts] const url = URL.init(filter.url);
        // [ts] if (url.hostname == cookie.domain &&
        // [ts] url.pathname == cookie.path) {
        // [ts] return true;
        // [ts] }
        // [ts] }
        // [ts] return true;
        // [ts] }
        // [ts] return false;
        // [ts] });
        // [ts] });
        // [ts] await _.deleteCookie(...cookiesToDelete);
    }
    /**
     * Whether this {@link BrowserContext | browser context} is closed.
     */
    pub fn get_closed(): bool {
        return !_.browser().browserContexts().includes(this);
    }
    /**
     * Identifier for this {@link BrowserContext | browser context}.
     */
    pub fn get_id(): JsVal {
        return null;
    }
    // TODO(cap-migrate): index signature `[disposeSymbol]() {` -> use Map<K, V>
        // TODO(cap-migrate): refine TS class member
        // [ts] return void this[asyncDisposeSymbol]().catch(error => {
        // [ts] _._priv_logger?.(DEBUG_PREFIXES.error)?.(error);
        // [ts] });
    
}
    // TODO(cap-migrate): refine TS statement
    // [ts] async [asyncDisposeSymbol]() {
    // [ts] await _.close();
    // [ts] await super[asyncDisposeSymbol]();
    // [ts] }
// TODO(cap-migrate): refine TS statement
// [ts] }

export { BrowserContext };
