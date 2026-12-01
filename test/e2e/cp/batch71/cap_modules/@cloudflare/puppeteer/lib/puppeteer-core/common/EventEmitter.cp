// Migrated from TypeScript (lib/puppeteer-core/common/EventEmitter.js) via cap from -ts

import { JsVal } from "cap:js/value";
import mitt_default from "../third_party/mitt/mitt.cp";
import { disposeSymbol, asyncDisposeSymbol } from "../util/disposable.cp";
import { DEBUG_PREFIXES } from "./Debug.cp";

/**
 * @license
 * Copyright 2022 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * The EventEmitter class that many Puppeteer classes extend.
 *
 * @remarks
 *
 * This allows you to listen to events that Puppeteer classes fire and act
 * accordingly. Therefore you'll mostly use {@link EventEmitter.on | on} and
 * {@link EventEmitter.off | off} to bind
 * and unbind to event listeners.
 *
 * @public
 */
class EventEmitter {

    _priv_emitter: string = "";
    _priv_handlers: string = Map.init();
    _priv_logger: string = "";
    /**
     * If you pass an emitter, the returned emitter will wrap the passed emitter.
     *
     * @internal
     */
    // TODO(cap-migrate): refine TS function
    // [ts] pub static fn init(emitter: JsVal = mitt_default(Map.init()), logger: JsVal): EventEmitter {
    // [ts] let self_val: EventEmitter = EventEmitter{};
    // [ts] self_val._priv_emitter = emitter;
    // [ts] self_val._priv_logger = logger;
    // [ts] return self_val;
    // [ts] }
    /**
     * Bind an event listener to fire when an event occurs.
     * @param type - the event type you'd like to listen to. Can be a string or symbol.
     * @param handler - the function to be called when the event occurs.
     * @returns `this` to enable you to chain method calls.
     */
    pub fn on(*_, type: JsVal, handler: JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] const handlers = _._priv_handlers.get(type);
        // [ts] if (handlers == null) {
        // [ts] _._priv_handlers.set(type, [handler]);
        // [ts] }
        // [ts] else {
        // [ts] handlers.push(handler);
        // [ts] }
        // [ts] _._priv_emitter.on(type, handler);
        // [ts] return this;
    }
    /**
     * Remove an event listener from firing.
     * @param type - the event type you'd like to stop listening to.
     * @param handler - the function that should be removed.
     * @returns `this` to enable you to chain method calls.
     */
    pub fn off(*_, type: JsVal, handler: JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] const handlers = _._priv_handlers.get(type) ?? [];
        // [ts] if (handler == null) {
        // [ts] for (const handler of handlers) {
        // [ts] _._priv_emitter.off(type, handler);
        // [ts] }
        // [ts] _._priv_handlers.delete(type);
        // [ts] return this;
        // [ts] }
        // [ts] const index = handlers.lastIndexOf(handler);
        // [ts] if (index > -1) {
        // [ts] _._priv_emitter.off(type, ...handlers.splice(index, 1));
        // [ts] }
        // [ts] return this;
    }
    /**
     * Emit an event and call any associated listeners.
     *
     * @param type - the event you'd like to emit
     * @param eventData - any data you'd like to emit with the event
     * @returns `true` if there are any listeners, `false` if there are not.
     */
    pub fn emit(type: JsVal, event: JsVal): bool {
        // TODO(cap-migrate): refine TS body
        // [ts] _._priv_emitter.emit(type, event);
        // [ts] return _.listenerCount(type) > 0;
    }
    /**
     * Like `on` but the listener will only be fired once and then it will be removed.
     * @param type - the event you'd like to listen to
     * @param handler - the handler function to run when the event occurs
     * @returns `this` to enable you to chain method calls.
     */
    pub fn once(*_, type: JsVal, handler: JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] const onceHandler = (eventData) => {
        // [ts] handler(eventData);
        // [ts] _.off(type, onceHandler);
        // [ts] };
        // [ts] return _.on(type, onceHandler);
    }
    /**
     * Gets the number of listeners for a given event.
     *
     * @param type - the event to get the listener count for
     * @returns the number of listeners bound to the given event
     */
    pub fn listenerCount(type: JsVal): bool {
        // TODO(cap-migrate): refine TS body
        // [ts] return _._priv_handlers.get(type)?.length || 0;
    }
    /**
     * Removes all listeners. If given an event argument, it will remove only
     * listeners for that event.
     *
     * @param type - the event to remove listeners for.
     * @returns `this` to enable you to chain method calls.
     */
    pub fn removeAllListeners(*_, type: JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] if (type != null) {
        // [ts] return _.off(type);
        // [ts] }
        // [ts] this[disposeSymbol]();
        // [ts] return this;
    }
    // TODO(cap-migrate): index signature `[disposeSymbol]() {` -> use Map<K, V>
        // TODO(cap-migrate): refine TS class member
        // [ts] return void this[asyncDisposeSymbol]().catch(error => {
        // [ts] _._priv_logger?.(DEBUG_PREFIXES.error)?.(error);
        // [ts] });
    
}
    // TODO(cap-migrate): refine TS statement
    // [ts] async [asyncDisposeSymbol]() {
    // [ts] for (const [type, handlers] of _._priv_handlers) {
    // [ts] for (const handler of handlers) {
    // [ts] _._priv_emitter.off(type, handler);
    // [ts] }
    // [ts] }
    // [ts] _._priv_handlers.clear();
    // [ts] }
// TODO(cap-migrate): refine TS statement
// [ts] }

export { EventEmitter };
