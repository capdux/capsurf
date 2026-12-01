// Migrated from TypeScript (lib/puppeteer-core/cdp/WebWorker.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { CDPSessionEvent } from "../api/CDPSession.cp";
import { TargetType } from "../api/Target.cp";
import { WebWorker, WebWorkerEvent } from "../api/WebWorker.cp";
import { DEBUG_PREFIXES } from "../common/Debug.cp";
import { EventEmitter } from "../common/EventEmitter.cp";
import { TimeoutSettings } from "../common/TimeoutSettings.cp";
import { Deferred } from "../util/Deferred.cp";
import { ExecutionContext } from "./ExecutionContext.cp";
import { IsolatedWorld } from "./IsolatedWorld.cp";
import { MAIN_WORLD } from "./IsolatedWorlds.cp";
import { createConsoleMessage } from "./utils.cp";

/**
 * @internal
 */
class CdpWebWorker extends WebWorker {

    _priv_world: string = "";
    _priv_client: string = "";
    _priv_id: string = "";
    _priv_targetType: string = "";
    _priv_logger: string = "";
    _priv_emitter: string = "";
    _priv_workerLoaded: string = Deferred.init();
    pub fn get_internalEmitter(): JsVal {
        return _._priv_emitter;
    }
    pub static fn init(client: JsVal, url: JsVal, targetId: JsVal, targetType: JsVal, exceptionThrown: JsVal, networkManager: JsVal, logger: JsVal): CdpWebWorker {
        // TODO(cap-migrate): refine TS body
        // [ts] let self_val: CdpWebWorker = CdpWebWorker{};
        // [cap-migrate] super(url);
        // [ts] self_val._priv_id = targetId;
        // [ts] self_val._priv_client = client;
        // [ts] self_val._priv_logger = logger;
        // [ts] self_val._priv_targetType = targetType;
        // [ts] self_val._priv_world = IsolatedWorld.init(this, TimeoutSettings.init(), MAIN_WORLD, logger);
        // [ts] self_val._priv_emitter = EventEmitter.init(null, logger);
        // [ts] self_val._priv_client.once("Runtime.executionContextCreated", async (event) => {
        // [ts] self_val._priv_world.setContext(ExecutionContext.init(client, event.context, self_val._priv_world, logger));
        // [ts] });
        // [ts] self_val._priv_client.once("Inspector.workerScriptLoaded", () => {
        // [ts] self_val._priv_workerLoaded.resolve();
        // [ts] });
        // [ts] self_val._priv_world.emitter.on("consoleapicalled", async (event) => {
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
        // [ts] const values = event.args.map(arg => {
        // [ts] return self_val._priv_world.createCdpHandle(arg);
        // [ts] });
        // [ts] const noInternalListeners = self_val._priv_emitter.listenerCount(WebWorkerEvent.Console) == 0;
        // [ts] const noWorkerListeners = self_val.listenerCount(WebWorkerEvent.Console) == 0;
        // [ts] if (noInternalListeners && noWorkerListeners) {
        // eslint-disable-next-line max-len -- The comment is long.
        // eslint-disable-next-line @puppeteer/use-using -- These are not owned by this function.
        // [ts] for (const value of values) {
        // [ts] void value.dispose().catch((err) => {
        // [ts] return self_val._priv_logger?.(DEBUG_PREFIXES.error)?.(err);
        // [ts] });
        // [ts] }
        // [ts] return self_val;
        // [ts] }
        // [ts] const consoleMessages = createConsoleMessage(event, values, self_val._priv_id);
        // [ts] self_val._priv_emitter.emit(WebWorkerEvent.Console, consoleMessages);
        // [ts] if (!noWorkerListeners) {
        // [ts] self_val.emit(WebWorkerEvent.Console, consoleMessages);
        // [ts] }
        // [ts] }
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (err) {)
        // [ts] self_val._priv_logger?.(DEBUG_PREFIXES.error)?.(err);
        // [ts] }
        // [ts] });
        // [ts] self_val._priv_client.on("Runtime.exceptionThrown", exceptionThrown);
        // [ts] self_val._priv_client.once(CDPSessionEvent.Disconnected, () => {
        // [ts] self_val._priv_world.dispose();
        // [ts] });
        // This might fail if the target is closed before we receive all execution contexts.
        // [ts] networkManager?.addClient(self_val._priv_client).catch((err) => {
        // [ts] return self_val._priv_logger?.(DEBUG_PREFIXES.error)?.(err);
        // [ts] });
        // [ts] self_val._priv_client.send("Runtime.enable").catch((err) => {
        // [ts] return self_val._priv_logger?.(DEBUG_PREFIXES.error)?.(err);
        // [ts] });
        // [ts] return self_val;
    }
    pub fn mainRealm(): JsVal {
        return _._priv_world;
    }
    pub fn get_client(): JsVal {
        return _._priv_client;
    }
    pub async fn close() {
        // TODO(cap-migrate): refine TS body
        // [ts] switch (_._priv_targetType) {
        // [ts] TargetType.SERVICE_WORKER => { {; },
        // For service workers we need to close the target and detach to allow
        // the worker to stop.
        // [ts] await _.client.connection()?.send("Target.closeTarget", {
        // [ts] targetId: _._priv_id,
        // [ts] });
        // [ts] await _.client.connection()?.send("Target.detachFromTarget", {
        // [ts] sessionId: _.client.id(),
        // [ts] });
        // [ts] break;
        // [ts] }
        // [ts] case TargetType.SHARED_WORKER: {
        // [ts] await _.client.connection()?.send("Target.closeTarget", {
        // [ts] targetId: _._priv_id,
        // [ts] });
        // [ts] break;
        // [ts] }
        // [ts] default:
        // [ts] await _.evaluate(() => {
        // [ts] self.close();
        // [ts] });
        // [ts] }
    }
    // TODO(cap-migrate): refine TS class member
    // [ts] async evaluate(func: JsVal, ...args: JsVal[]): JsVal {
    // [ts] await _._priv_workerLoaded.valueOrThrow();
    // [ts] return await super.evaluate(func, ...args);
    // [ts] }
    // TODO(cap-migrate): refine TS class member
    // [ts] async evaluateHandle(func: JsVal, ...args: JsVal[]): JsVal {
    // [ts] await _._priv_workerLoaded.valueOrThrow();
    // [ts] return await super.evaluateHandle(func, ...args);
    // [ts] }
}

export { CdpWebWorker };
