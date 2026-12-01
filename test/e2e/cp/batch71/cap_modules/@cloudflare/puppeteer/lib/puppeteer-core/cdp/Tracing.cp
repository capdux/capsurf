// Migrated from TypeScript (lib/puppeteer-core/cdp/Tracing.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { getReadableFromProtocolStream, getReadableAsTypedArray } from "../common/util.cp";
import { assert } from "../util/assert.cp";
import { Deferred } from "../util/Deferred.cp";
import { isErrorLike } from "../util/ErrorLike.cp";

/**
 * The Tracing class exposes the tracing audit interface.
 * @remarks
 * You can use `tracing.start` and `tracing.stop` to create a trace file
 * which can be opened in Chrome DevTools or {@link https://chromedevtools.github.io/timeline-viewer/ | timeline viewer}.
 *
 * @example
 *
 * ```ts
 * await page.tracing.start({path: 'trace.json'});
 * await page.goto('https://www.google.com');
 * await page.tracing.stop();
 * ```
 *
 * @public
 */
class Tracing {

    _priv_client: string = "";
    _priv_recording: string = false;
    _priv_path: string = "";
    _priv_logger: string = "";
    /**
     * @internal
     */
    pub static fn init(client: JsVal, logger: JsVal): Tracing {
        let self_val: Tracing = Tracing{};
        self_val._priv_client = client;
        self_val._priv_logger = logger;
        return self_val;
    }
    /**
     * @internal
     */
    pub fn updateClient(*_, client: JsVal) {
        _._priv_client = client;
    }
    /**
     * Starts a trace for the current page.
     * @remarks
     * Only one trace can be active at a time per browser.
     *
     * @param options - Optional `TracingOptions`.
     */
    pub async fn start(*_, options: JsVal = {}): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] assert(!_._priv_recording, "Cannot start recording trace while already recording trace.");
        // [ts] const defaultCategories = [
        // [ts] "-*",
        // [ts] "devtools.timeline",
        // [ts] "v8.execute",
        // [ts] "disabled-by-default-devtools.timeline",
        // [ts] "disabled-by-default-devtools.timeline.frame",
        // [ts] "toplevel",
        // [ts] "blink.console",
        // [ts] "blink.user_timing",
        // [ts] "latencyInfo",
        // [ts] "disabled-by-default-devtools.timeline.stack",
        // [ts] "disabled-by-default-v8.cpu_profiler",
        // [ts] ];
        // [ts] const { path, screenshots = false, categories = defaultCategories, bufferSize, } = options;
        // [ts] if (screenshots) {
        // [ts] categories.push("disabled-by-default-devtools.screenshot");
        // [ts] }
        // [ts] const excludedCategories = categories
        // [ts] .filter(cat => {
        // [ts] return cat.startsWith("-");
        // [ts] })
        // [ts] .map(cat => {
        // [ts] return cat.slice(1);
        // [ts] });
        // [ts] const includedCategories = categories.filter(cat => {
        // [ts] return !cat.startsWith("-");
        // [ts] });
        // [ts] _._priv_path = path;
        // [ts] _._priv_recording = true;
        // [ts] await _._priv_client.send("Tracing.start", {
        // [ts] transferMode: "ReturnAsStream",
        // [ts] traceConfig: {
        // [ts] excludedCategories,
        // [ts] includedCategories,
        // [ts] traceBufferSizeInKb: bufferSize,
        // [ts] },
        // [ts] });
    }
    /**
     * Stops a trace started with the `start` method.
     * @returns Promise which resolves to buffer with trace data.
     */
    pub async fn stop(*_): JsVal {
        const contentDeferred = Deferred.create();
        _._priv_client.once("Tracing.tracingComplete", async (event) => {
            { // TODO(cap-migrate): replace try/catch with CP ?T / ?
                assert(event.stream, "Missing \"stream\"");
                const readable = await getReadableFromProtocolStream(_._priv_client, event.stream);
                const typedArray = await getReadableAsTypedArray(readable, _._priv_path, _._priv_logger);
                contentDeferred.resolve(typedArray ?? null);
            }
            { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (error) {)
                if (isErrorLike(error)) {
                    contentDeferred.reject(error);
                }
                else {
                    contentDeferred.reject(Error.init(`Unknown error: ${error}`));
                }
            }
        });
        await _._priv_client.send("Tracing.end");
        _._priv_recording = false;
        return await contentDeferred.valueOrThrow();
    }
}

export { Tracing };
