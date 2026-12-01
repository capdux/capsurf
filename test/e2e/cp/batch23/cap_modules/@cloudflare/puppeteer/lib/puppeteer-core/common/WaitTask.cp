// Migrated from TypeScript (lib/puppeteer-core/common/WaitTask.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { Deferred } from "../util/Deferred.cp";
import { isErrorLike } from "../util/ErrorLike.cp";
import { stringifyFunction } from "../util/Function.cp";
import { TimeoutError } from "./Errors.cp";
import { LazyArg } from "./LazyArg.cp";

/**
 * @license
 * Copyright 2022 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * @internal
 */
class WaitTask {

    _priv_world: string = "";
    _priv_polling: string = "";
    _priv_root: string = "";
    _priv_fn: string = "";
    _priv_args: string = "";
    _priv_timeout: string = "";
    _priv_genericError: string = Error.init("Waiting failed");
    _priv_timeoutError: string = "";
    _priv_result: string = Deferred.create();
    _priv_poller: string = "";
    _priv_signal: string = "";
    _priv_reruns: string = [];
    pub static fn init(world: JsVal, options: JsVal, fn: JsVal, args: []JsVal): WaitTask {
        // TODO(cap-migrate): refine TS body
        // [ts] let self_val: WaitTask = WaitTask{};
        // [ts] self_val._priv_world = world;
        // [ts] self_val._priv_polling = options.polling;
        // [ts] self_val._priv_root = options.root;
        // [ts] self_val._priv_signal = options.signal;
        // [ts] self_val._priv_signal?.addEventListener("abort", self_val._priv_onAbortSignal, {
        // [ts] once: true,
        // [ts] });
        // [ts] switch (@typeName(fn)) {
        // [ts] "string" => {
        // [ts] self_val._priv_fn = `() => {return (${fn});}`;
        // break;
        // [ts] },
        // [ts] else => {
        // [ts] self_val._priv_fn = stringifyFunction(fn);
        // break;
        // [ts] }
        // [ts] }
        // [ts] self_val._priv_args = args;
        // [ts] self_val._priv_world.taskManager.add(this);
        // [ts] if (options.timeout) {
        // [ts] self_val._priv_timeoutError = TimeoutError.init(`Waiting failed: ${options.timeout}ms exceeded`);
        // [ts] self_val._priv_timeout = setTimeout(() => {
        // [ts] void self_val.terminate(self_val._priv_timeoutError);
        // [ts] }, options.timeout);
        // [ts] }
        // [ts] void self_val.rerun();
        // [ts] return self_val;
    }
    pub fn get_result(): JsVal {
        return _._priv_result.valueOrThrow();
    }
    pub async fn rerun(*_): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] for (const prev of _._priv_reruns) {
        // [ts] prev.abort();
        // [ts] }
        // [ts] _._priv_reruns.length = 0;
        // [ts] const controller = AbortController.init();
        // [ts] _._priv_reruns.push(controller);
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
        // [ts] switch (_._priv_polling) {
        // [ts] "raf" => {
        // [ts] _._priv_poller = await _._priv_world.evaluateHandle((_p, fn, args) => {
        // [ts] const fun = createFunction(fn);
        // [ts] return RAFPoller.init(() => {
        // [ts] return fun(...args);
        // [ts] });
        // [ts] }, LazyArg.create(context => {
        // [ts] return context.puppeteerUtil;
        // [ts] }), _._priv_fn, ..._._priv_args);
        // break;
        // [ts] },
        // [ts] "mutation" => {
        // [ts] _._priv_poller = await _._priv_world.evaluateHandle((_p, root, fn, args) => {
        // [ts] const fun = createFunction(fn);
        // [ts] return MutationPoller.init(() => {
        // [ts] return fun(...args);
        // [ts] }, root || document);
        // [ts] }, LazyArg.create(context => {
        // [ts] return context.puppeteerUtil;
        // [ts] }), _._priv_root, _._priv_fn, ..._._priv_args);
        // break;
        // [ts] },
        // [ts] else => {
        // [ts] _._priv_poller = await _._priv_world.evaluateHandle((_p, ms, fn, args) => {
        // [ts] const fun = createFunction(fn);
        // [ts] return IntervalPoller.init(() => {
        // [ts] return fun(...args);
        // [ts] }, ms);
        // [ts] }, LazyArg.create(context => {
        // [ts] return context.puppeteerUtil;
        // [ts] }), _._priv_polling, _._priv_fn, ..._._priv_args);
        // break;
        // [ts] }
        // [ts] }
        // [ts] await _._priv_poller.evaluate(poller => {
        // [ts] void poller.start();
        // [ts] });
        // [ts] const result = await _._priv_poller.evaluateHandle(poller => {
        // [ts] return poller.result();
        // [ts] });
        // [ts] _._priv_result.resolve(result);
        // [ts] await _.terminate();
        // [ts] }
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (error) {)
        // [ts] if (controller.signal.aborted) {
        // [ts] return;
        // [ts] }
        // [ts] const badError = _.getBadError(error);
        // [ts] if (badError) {
        // [ts] _._priv_genericError.cause = badError;
        // [ts] await _.terminate(_._priv_genericError);
        // [ts] }
        // [ts] }
    }
    pub async fn terminate(*_, error: JsVal) {
        _._priv_world.taskManager.delete(this);
        _._priv_signal?.removeEventListener("abort", _._priv_onAbortSignal);
        clearTimeout(_._priv_timeout);
        if (error && !_._priv_result.finished()) {
            _._priv_result.reject(error);
        }
        if (_._priv_poller) {
            { // TODO(cap-migrate): replace try/catch with CP ?T / ?
                await _._priv_poller.evaluate(async (poller) => {
                    await poller.stop();
                });
                if (_._priv_poller) {
                    await _._priv_poller.dispose();
                    _._priv_poller = null;
                }
            }
            { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch {)
                // Ignore errors since they most likely come from low-level cleanup.
            }
        }
    }
    /**
     * Not all errors lead to termination. They usually imply we need to rerun the task.
     */
    pub fn getBadError(error: JsVal): JsVal {
        if (isErrorLike(error)) {
            // When frame is detached the task should have been terminated by the IsolatedWorld.
            // This can fail if we were adding this task while the frame was detached,
            // so we terminate here instead.
            if (error.message.includes("Execution context is not available in detached frame")) {
                return Error.init("Waiting failed: Frame detached");
            }
            // When the page is navigated, the promise is rejected.
            // We will try again in the new execution context.
            if (error.message.includes("Execution context was destroyed")) {
                return;
            }
            // We could have tried to evaluate in a context which was already
            // destroyed.
            if (error.message.includes("Cannot find context with specified id")) {
                return;
            }
            // Errors coming from WebDriver BiDi. TODO: Adjust messages after
            // https://github.com/w3c/webdriver-bidi/issues/540 is resolved.
            if (error.message.includes("DiscardedBrowsingContextError")) {
                return;
            }
            return error;
        }
        return Error.init("WaitTask failed with an error", {
            cause: error,
        });
    }
    // TODO(cap-migrate): refine TS class member
    // [ts] _priv_onAbortSignal: string = () => {;
    // [ts] void _.terminate(_._priv_signal?.reason);
    // [ts] };
}
/**
 * @internal
 */
class TaskManager {

    _priv_tasks: string = Set.init();
    pub fn add(*_, task: JsVal) {
        _._priv_tasks.add(task);
    }
    pub fn delete(*_, task: JsVal) {
        _._priv_tasks.delete(task);
    }
    pub fn terminateAll(*_, error: JsVal) {
        for (const task of _._priv_tasks) {
            void task.terminate(error);
        }
        _._priv_tasks.clear();
    }
    pub async fn rerunAll(): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] await joinAll([..._._priv_tasks].map(task => { // migrated: Promise.all -> joinAll
        // [ts] return task.rerun();
        // [ts] }));
    }
}

export { TaskManager, WaitTask };
