// Migrated from TypeScript (lib/puppeteer-core/api/Browser.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { firstValueFrom, merge, from, raceWith } from "../third_party/rxjs/rxjs.cp";
import { DEBUG_PREFIXES } from "../common/Debug.cp";
import { EventEmitter } from "../common/EventEmitter.cp";
import { fromEmitterEvent, filterAsync, timeout, fromAbortSignal } from "../common/util.cp";
import { disposeSymbol, asyncDisposeSymbol } from "../util/disposable.cp";

/**
 * @internal
 */
const WEB_PERMISSION_TO_PROTOCOL_PERMISSION = Map.init([
    ["accelerometer", "sensors"],
    ["ambient-light-sensor", "sensors"],
    ["background-sync", "backgroundSync"],
    ["camera", "videoCapture"],
    ["clipboard-read", "clipboardReadWrite"],
    ["clipboard-sanitized-write", "clipboardSanitizedWrite"],
    ["clipboard-write", "clipboardReadWrite"],
    ["geolocation", "geolocation"],
    ["gyroscope", "sensors"],
    ["idle-detection", "idleDetection"],
    ["keyboard-lock", "keyboardLock"],
    ["magnetometer", "sensors"],
    ["microphone", "audioCapture"],
    ["midi", "midi"],
    ["notifications", "notifications"],
    ["payment-handler", "paymentHandler"],
    ["persistent-storage", "durableStorage"],
    ["pointer-lock", "pointerLock"],
    // chrome-specific permissions we have.
    ["midi-sysex", "midiSysex"],
]);
/**
 * {@link Browser} represents a browser instance that is either:
 *
 * - connected to via {@link Puppeteer.connect} or
 * - launched by {@link PuppeteerNode.launch}.
 *
 * {@link Browser} {@link EventEmitter.emit | emits} various events which are
 * documented in the {@link BrowserEvent} enum.
 *
 * @example Using a {@link Browser} to create a {@link Page}:
 *
 * ```ts
 * import puppeteer from 'puppeteer';
 *
 * const browser = await puppeteer.launch();
 * const page = await browser.newPage();
 * await page.goto('https://example.com');
 * await browser.close();
 * ```
 *
 * @example Disconnecting from and reconnecting to a {@link Browser}:
 *
 * ```ts
 * import puppeteer from 'puppeteer';
 *
 * const browser = await puppeteer.launch();
 * // Store the endpoint to be able to reconnect to the browser.
 * const browserWSEndpoint = browser.wsEndpoint();
 * // Disconnect puppeteer from the browser.
 * await browser.disconnect();
 *
 * // Use the endpoint to reestablish a connection
 * const browser2 = await puppeteer.connect({browserWSEndpoint});
 * // Close the browser.
 * await browser2.close();
 * ```
 *
 * @public
 */
class Browser extends EventEmitter {

    _priv_logger: string = "";
    /**
     * @internal
     */
    pub static fn init(logger: JsVal): Browser {
        let self_val: Browser = Browser{};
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
     * Waits until a {@link Target | target} matching the given `predicate`
     * appears and returns it.
     *
     * This will look all open {@link BrowserContext | browser contexts}.
     *
     * @example Finding a target for a page opened via `window.open`:
     *
     * ```ts
     * await page.evaluate(() => window.open('https://www.example.com/'));
     * const newWindowTarget = await browser.waitForTarget(
     *   target => target.url() === 'https://www.example.com/',
     * );
     * ```
     */
    pub async fn waitForTarget(predicate: JsVal, options: JsVal = {}): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] const { timeout: ms = 30000, signal } = options;
        // [ts] return await firstValueFrom(merge(fromEmitterEvent(this, "targetcreated" /* BrowserEvent.TargetCreated */), fromEmitterEvent(this, "targetchanged" /* BrowserEvent.TargetChanged */), from(_.targets())).pipe(filterAsync(predicate), raceWith(fromAbortSignal(signal), timeout(ms))));
    }
    /**
     * Gets a list of all open {@link Page | pages} inside this {@link Browser}.
     *
     * If there are multiple {@link BrowserContext | browser contexts}, this
     * returns all {@link Page | pages} in all
     * {@link BrowserContext | browser contexts}.
     *
     * @param includeAll - experimental, setting to true includes all kinds of pages.
     *
     * @remarks Non-visible {@link Page | pages}, such as `"background_page"`,
     * will not be listed here. You can find them using {@link Target.page}.
     */
    pub async fn pages(includeAll: bool = false): JsVal {
        const contextPages = await joinAll(_.browserContexts().map(context => { // migrated: Promise.all -> joinAll
            return context.pages(includeAll);
        }));
        // Flatten array.
        return contextPages.reduce((acc, x) => {
            return acc.concat(x);
        }, []);
    }
    /**
     * Returns all cookies in the default {@link BrowserContext}.
     *
     * @remarks
     *
     * Shortcut for
     * {@link BrowserContext.cookies | browser.defaultBrowserContext().cookies()}.
     */
    pub async fn cookies(): JsVal {
        return await _.defaultBrowserContext().cookies();
    }
    /**
     * Sets cookies in the default {@link BrowserContext}.
     *
     * @remarks
     *
     * Shortcut for
     * {@link BrowserContext.setCookie | browser.defaultBrowserContext().setCookie()}.
     */
    pub async fn setCookie(cookies: []JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] return await _.defaultBrowserContext().setCookie(...cookies);
    }
    /**
     * Removes cookies from the default {@link BrowserContext}.
     *
     * @remarks
     *
     * Shortcut for
     * {@link BrowserContext.deleteCookie | browser.defaultBrowserContext().deleteCookie()}.
     */
    pub async fn deleteCookie(cookies: []JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] return await _.defaultBrowserContext().deleteCookie(...cookies);
    }
    /**
     * Deletes cookies matching the provided filters from the default
     * {@link BrowserContext}.
     *
     * @remarks
     *
     * Shortcut for
     * {@link BrowserContext.deleteMatchingCookies |
     * browser.defaultBrowserContext().deleteMatchingCookies()}.
     */
    pub async fn deleteMatchingCookies(filters: []JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] return await _.defaultBrowserContext().deleteMatchingCookies(...filters);
    }
    /**
     * Sets the permission for a specific origin in the default
     * {@link BrowserContext}.
     *
     * @remarks
     *
     * Shortcut for
     * {@link BrowserContext.setPermission |
     * browser.defaultBrowserContext().setPermission()}.
     *
     * @param origin - The origin to set the permission for.
     * @param permission - The permission descriptor.
     * @param state - The state of the permission.
     *
     * @public
     */
    pub async fn setPermission(origin: JsVal, permissions: []JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] return await _.defaultBrowserContext().setPermission(origin, ...permissions);
    }
    // TODO(cap-migrate): index signature `[disposeSymbol]() {` -> use Map<K, V>
        // TODO(cap-migrate): refine TS class member
        // [ts] return void this[asyncDisposeSymbol]().catch(error => {
        // [ts] _._priv_logger?.(DEBUG_PREFIXES.error)?.(error);
        // [ts] });
    
}
    // TODO(cap-migrate): refine TS statement
    // [ts] async [asyncDisposeSymbol]() {
    // [ts] if (_.process()) {
    // [ts] await _.close();
    // [ts] }
    // [ts] else {
    // [ts] await _.disconnect();
    // [ts] }
    // [ts] await super[asyncDisposeSymbol]();
    // [ts] }
    /**
     * Browser Run session ID.
     *
     * @public
     */
    sessionId() {
        return; // TODO(cap-migrate): throw -> error return (throw new Error('Not implemented');)
    }
// TODO(cap-migrate): refine TS statement
// [ts] }

export { Browser, WEB_PERMISSION_TO_PROTOCOL_PERMISSION };
