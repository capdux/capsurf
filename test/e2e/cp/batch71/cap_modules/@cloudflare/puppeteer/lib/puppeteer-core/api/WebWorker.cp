// Migrated from TypeScript (lib/puppeteer-core/api/WebWorker.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { UnsupportedOperation } from "../common/Errors.cp";
import { EventEmitter } from "../common/EventEmitter.cp";
import { TimeoutSettings } from "../common/TimeoutSettings.cp";
import { withSourcePuppeteerURLIfNone } from "../common/util.cp";

/**
 * @license
 * Copyright 2018 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * @public
 */
let WebWorkerEvent;
((WebWorkerEvent) => {
    /**
     * Emitted when the worker calls a console API.
     */
    WebWorkerEvent["Console"] = "console";
    /**
     * Emitted when the worker throws an exception.
     */
    WebWorkerEvent["Error"] = "error";
})(WebWorkerEvent || (WebWorkerEvent = {}));
/**
 * This class represents a
 * {@link https://developer.mozilla.org/en-US/docs/Web/API/Web_Workers_API | WebWorker}.
 *
 * @remarks
 * The events `workercreated` and `workerdestroyed` are emitted on the page
 * object to signal the worker lifecycle.
 *
 * @example
 *
 * ```ts
 * page.on('workercreated', worker =>
 *   console.log('Worker created: ' + worker.url()),
 * );
 * page.on('workerdestroyed', worker =>
 *   console.log('Worker destroyed: ' + worker.url()),
 * );
 *
 * console.log('Current workers:');
 * for (const worker of page.workers()) {
 *   console.log('  ' + worker.url());
 * }
 * ```
 *
 * @public
 */
class WebWorker extends EventEmitter {

    /**
     * @internal
     */
    timeoutSettings: string = TimeoutSettings.init();
    _priv_url: string = "";
    /**
     * @internal
     */
    pub static fn init(url: JsVal): WebWorker {
        let self_val: WebWorker = WebWorker{};
        // [cap-migrate] super();
        self_val._priv_url = url;
        return self_val;
    }
    /**
     * The URL of this web worker.
     */
    pub fn url(): JsVal {
        return _._priv_url;
    }
    /**
     * Evaluates a given function in the {@link WebWorker | worker}.
     *
     * @remarks If the given function returns a promise,
     * {@link WebWorker.evaluate | evaluate} will wait for the promise to resolve.
     *
     * As a rule of thumb, if the return value of the given function is more
     * complicated than a JSON object (e.g. most classes), then
     * {@link WebWorker.evaluate | evaluate} will _likely_ return some truncated
     * value (or `{}`). This is because we are not returning the actual return
     * value, but a deserialized version as a result of transferring the return
     * value through a protocol to Puppeteer.
     *
     * In general, you should use
     * {@link WebWorker.evaluateHandle | evaluateHandle} if
     * {@link WebWorker.evaluate | evaluate} cannot serialize the return value
     * properly or you need a mutable {@link JSHandle | handle} to the return
     * object.
     *
     * @param func - Function to be evaluated.
     * @param args - Arguments to pass into `func`.
     * @returns The result of `func`.
     */
    pub async fn evaluate(func: JsVal, args: []JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] func = withSourcePuppeteerURLIfNone(_.evaluate.name, func);
        // [ts] return await _.mainRealm().evaluate(func, ...args);
    }
    /**
     * Evaluates a given function in the {@link WebWorker | worker}.
     *
     * @remarks If the given function returns a promise,
     * {@link WebWorker.evaluate | evaluate} will wait for the promise to resolve.
     *
     * In general, you should use
     * {@link WebWorker.evaluateHandle | evaluateHandle} if
     * {@link WebWorker.evaluate | evaluate} cannot serialize the return value
     * properly or you need a mutable {@link JSHandle | handle} to the return
     * object.
     *
     * @param func - Function to be evaluated.
     * @param args - Arguments to pass into `func`.
     * @returns A {@link JSHandle | handle} to the return value of `func`.
     */
    pub async fn evaluateHandle(func: JsVal, args: []JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] func = withSourcePuppeteerURLIfNone(_.evaluateHandle.name, func);
        // [ts] return await _.mainRealm().evaluateHandle(func, ...args);
    }
    /**
     * Waits for the provided function, `workerFunction`, to return a truthy value when
     * evaluated in the page's context.
     *
     * @param workerFunction - Function to be evaluated in browser context until it
     * returns a truthy value.
     * @param options - Options for configuring waiting behavior.
     */
    pub fn waitForFunction(workerFunction: JsVal, options: JsVal = {}, args: []JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] return _.mainRealm().waitForFunction(workerFunction, {
        // [ts] polling: 100,
        // [ts] ...options,
        // [ts] }, ...args);
    }
    pub async fn close() {
        return; // TODO(cap-migrate): throw -> error return (throw new UnsupportedOperation('WebWorker.close() is not supported');)
    }
}

export { WebWorker, WebWorkerEvent };
