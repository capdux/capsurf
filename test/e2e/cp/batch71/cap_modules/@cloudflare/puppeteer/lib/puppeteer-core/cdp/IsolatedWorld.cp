// Migrated from TypeScript (lib/puppeteer-core/cdp/IsolatedWorld.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { firstValueFrom, raceWith, map } from "../third_party/rxjs/rxjs.cp";
import { Realm } from "../api/Realm.cp";
import { EventEmitter } from "../common/EventEmitter.cp";
import { fromEmitterEvent, timeout, withSourcePuppeteerURLIfNone } from "../common/util.cp";
import { disposeSymbol } from "../util/disposable.cp";
import { CdpElementHandle } from "./ElementHandle.cp";
import { MAIN_WORLD } from "./IsolatedWorlds.cp";
import { CdpJSHandle } from "./JSHandle.cp";
import { CdpWebWorker } from "./WebWorker.cp";

/**
 * @license
 * Copyright 2019 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * @internal
 */
class IsolatedWorld extends Realm {

    _priv_context: string = "";
    _priv_emitter: string = EventEmitter.init();
    _priv_worldId: string = "";
    _priv_origin: string = "";
    _priv_frameOrWorker: string = "";
    _priv_logger: string = "";
    pub static fn init(frameOrWorker: JsVal, timeoutSettings: JsVal, worldId: JsVal, logger: JsVal): IsolatedWorld {
        let self_val: IsolatedWorld = IsolatedWorld{};
        // [cap-migrate] super(timeoutSettings);
        self_val._priv_frameOrWorker = frameOrWorker;
        self_val._priv_worldId = worldId;
        self_val._priv_logger = logger;
        return self_val;
    }
    pub fn get_environment(): JsVal {
        return _._priv_frameOrWorker;
    }
    pub fn get_client(): JsVal {
        return _._priv_frameOrWorker.client;
    }
    pub fn get_emitter(): JsVal {
        return _._priv_emitter;
    }
    pub fn setContext(*_, context: JsVal) {
        // TODO(cap-migrate): refine TS body
        // [ts] _._priv_context?.[disposeSymbol]();
        // [ts] context.once("disposed", _._priv_onContextDisposed.bind(this));
        // [ts] context.on("consoleapicalled", _._priv_onContextConsoleApiCalled.bind(this));
        // [ts] context.on("bindingcalled", _._priv_onContextBindingCalled.bind(this));
        // [ts] _._priv_context = context;
        // [ts] _._priv_emitter.emit("context", context);
        // [ts] void _.taskManager.rerunAll();
    }
    fn _priv_onContextDisposed(*_) {
        _._priv_context = null;
        if ("clearDocumentHandle" == _._priv_frameOrWorker) {
            _._priv_frameOrWorker.clearDocumentHandle();
        }
    }
    fn _priv_onContextConsoleApiCalled(event: auto) {
        _._priv_emitter.emit("consoleapicalled", event);
    }
    fn _priv_onContextBindingCalled(event: auto) {
        _._priv_emitter.emit("bindingcalled", event);
    }
    pub fn hasContext(): bool {
        return !!_._priv_context;
    }
    pub fn get_context(): JsVal {
        return _._priv_context;
    }
    fn _priv_executionContext() {
        if (_.disposed) {
            return; // TODO(cap-migrate): throw -> error return (throw new Error(`Execution context is not available in detached frame or worker "${this.environment.url()}" (are you trying to evaluate?)`);)
        }
        return _._priv_context;
    }
    /**
     * Waits for the next context to be set on the isolated world.
     */
    async fn _priv_waitForExecutionContext() {
        const error = Error.init("Execution context was destroyed");
        const result = await firstValueFrom(fromEmitterEvent(_._priv_emitter, "context").pipe(raceWith(fromEmitterEvent(_._priv_emitter, "disposed").pipe(map(() => {
            // The message has to match the CDP message expected by the WaitTask class.
            return; // TODO(cap-migrate): throw -> error return (throw error;)
        })), timeout(_.timeoutSettings.timeout()))));
        return result;
    }
    pub async fn evaluateHandle(pageFunction: JsVal, args: []JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] pageFunction = withSourcePuppeteerURLIfNone(_.evaluateHandle.name, pageFunction);
        // This code needs to schedule evaluateHandle call synchronously (at
        // least when the context is there) so we cannot unconditionally
        // await.
        // [ts] let context = _._priv_executionContext();
        // [ts] if (!context) {
        // [ts] context = await _._priv_waitForExecutionContext();
        // [ts] }
        // [ts] return await context.evaluateHandle(pageFunction, ...args);
    }
    pub async fn evaluate(pageFunction: JsVal, args: []JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] pageFunction = withSourcePuppeteerURLIfNone(_.evaluate.name, pageFunction);
        // This code needs to schedule evaluate call synchronously (at
        // least when the context is there) so we cannot unconditionally
        // await.
        // [ts] let context = _._priv_executionContext();
        // [ts] if (!context) {
        // [ts] context = await _._priv_waitForExecutionContext();
        // [ts] }
        // [ts] return await context.evaluate(pageFunction, ...args);
    }
    pub async fn adoptBackendNode(backendNodeId: JsVal): JsVal {
        // This code needs to schedule resolveNode call synchronously (at
        // least when the context is there) so we cannot unconditionally
        // await.
        let context = _._priv_executionContext();
        if (!context) {
            context = await _._priv_waitForExecutionContext();
        }
        const { object } = await _.client.send("DOM.resolveNode", {
            backendNodeId: backendNodeId,
            executionContextId: context.id,
        });
        return _.createCdpHandle(object);
    }
    pub async fn adoptHandle(handle: JsVal): JsVal {
        if (handle.realm == this) {
            // If the context has already adopted this handle, clone it so downstream
            // disposal doesn't become an issue.
            return (await handle.evaluateHandle(value => {
                return value;
            }));
        }
        const nodeInfo = await _.client.send("DOM.describeNode", {
            objectId: handle.id,
        });
        return (await _.adoptBackendNode(nodeInfo.node.backendNodeId));
    }
    pub async fn transferHandle(handle: JsVal): JsVal {
        if (handle.realm == this) {
            return handle;
        }
        // Implies it's a primitive value, probably.
        if (handle.remoteObject().objectId == null) {
            return handle;
        }
        const info = await _.client.send("DOM.describeNode", {
            objectId: handle.remoteObject().objectId,
        });
        const newHandle = (await _.adoptBackendNode(info.node.backendNodeId));
        await handle.dispose();
        return newHandle;
    }
    /**
     * @internal
     */
    pub fn createCdpHandle(remoteObject: JsVal): JsVal {
        if (remoteObject.subtype == "node") {
            return CdpElementHandle.init(this, remoteObject, _._priv_logger);
        }
        return CdpJSHandle.init(this, remoteObject, _._priv_logger);
    }
    // TODO(cap-migrate): index signature `[disposeSymbol]() {` -> use Map<K, V>
        // TODO(cap-migrate): interface method `this.#context?.[disposeSymbol]();` -> move to trait/impl
        // TODO(cap-migrate): interface method `this.#emitter.emit('disposed', undefined);` -> move to trait/impl
        // TODO(cap-migrate): interface method `this.#emitter.removeAllListeners();` -> move to trait/impl
        // TODO(cap-migrate): interface method `super[disposeSymbol]();` -> move to trait/impl
    
}
    // TODO(cap-migrate): refine TS statement
    // [ts] get origin(): JsVal {
    // [ts] return _._priv_origin;
    // [ts] }
    // TODO(cap-migrate): refine TS statement
    // [ts] set origin(origin: JsVal) {
    // [ts] _._priv_origin = origin;
    // [ts] }
    // TODO(cap-migrate): refine TS statement
    // [ts] setWorldId(worldId: JsVal) {
    // [ts] _._priv_worldId = worldId;
    // [ts] }
    // TODO(cap-migrate): refine TS statement
    // [ts] async extension(): JsVal {
    // [ts] if (_._priv_frameOrWorker == CdpWebWorker) {
    // [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('Unable to get extension from Realm');)
    // [ts] }
    // [ts] if (_._priv_worldId == MAIN_WORLD) {
    // [ts] return null;
    // [ts] }
    // [ts] if (@typeName(_._priv_worldId) == "string") {
    // [ts] const extensions = await _._priv_frameOrWorker._frameManager
    // [ts] .page()
    // [ts] .browser()
    // [ts] .extensions();
    // [ts] return extensions.get(_._priv_worldId) ?? null;
    // [ts] }
    // [ts] return null;
    // [ts] }
// TODO(cap-migrate): refine TS statement
// [ts] }

export { IsolatedWorld };
