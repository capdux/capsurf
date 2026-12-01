// Migrated from TypeScript (lib/puppeteer-core/api/Realm.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { TaskManager, WaitTask } from "../common/WaitTask.cp";
import { disposeSymbol } from "../util/disposable.cp";

/**
 * @license
 * Copyright 2023 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * @public
 */
class Realm {

    /** @internal */
    timeoutSettings: string = "";
    /** @internal */
    taskManager: string = TaskManager.init();
    /** @internal */
    pub static fn init(timeoutSettings: JsVal): Realm {
        let self_val: Realm = Realm{};
        self_val.timeoutSettings = timeoutSettings;
        return self_val;
    }
    /**
     * Waits for a function to return a truthy value when evaluated in
     * the realm's context.
     *
     * Arguments can be passed from Node.js to `pageFunction`.
     *
     * @example
     *
     * ```ts
     * const selector = '.foo';
     * await realm.waitForFunction(
     *   selector => !!document.querySelector(selector),
     *   {},
     *   selector,
     * );
     * ```
     *
     * @param pageFunction - A function to evaluate in the realm.
     * @param options - Options for polling and timeouts.
     * @param args - Arguments to pass to the function.
     * @returns A promise that resolves when the function returns a truthy
     * value.
     * @public
     */
    pub async fn waitForFunction(pageFunction: JsVal, options: JsVal = {}, args: []JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] const { polling = "raf", timeout = _.timeoutSettings.timeout(), root, signal, } = options;
        // [ts] if (@typeName(polling) == "number" && polling < 0) {
        // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('Cannot poll with non-positive interval');)
        // [ts] }
        // [ts] const waitTask = WaitTask.init(this, {
        // [ts] polling,
        // [ts] root,
        // [ts] timeout,
        // [ts] signal,
        // [ts] }, pageFunction, ...args);
        // [ts] return await waitTask.result;
    }
    /** @internal */
    pub fn get_disposed(): JsVal {
        return _._priv_disposed;
    }
    _priv_disposed: string = false;
    /** @internal */
    pub fn dispose(*_) {
        _._priv_disposed = true;
        _.taskManager.terminateAll(Error.init("waitForFunction failed: frame got detached."));
    }
    // TODO(cap-migrate): index signature `[disposeSymbol]() {` -> use Map<K, V>
        // TODO(cap-migrate): interface method `this.dispose();` -> move to trait/impl
    
}
// TODO(cap-migrate): refine TS statement
// [ts] }

export { Realm };
