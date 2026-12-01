// Migrated from TypeScript (src/internal/observable/fromEvent.ts) via cap from -ts

import { innerFrom } from "../observable/innerFrom.cp";
import { Observable } from "../Observable.cp";
import { mergeMap } from "../operators/mergeMap.cp";
import { isArrayLike } from "../util/isArrayLike.cp";
import { isFunction } from "../util/isFunction.cp";
import { mapOneOrManyArgs } from "../util/mapOneOrManyArgs.cp";

// These constants are used to create handler registry functions using array mapping below.
const nodeEventEmitterMethods = ["addListener", "removeListener"];
const eventTargetMethods = ["addEventListener", "removeEventListener"];
const jqueryMethods = ["on", "off"];

pub struct NodeStyleEventEmitter {
  // TODO(cap-migrate): interface method `addListener(eventName: string | symbol, handler: NodeEventHandler): this;` -> move to trait/impl
  // TODO(cap-migrate): interface method `removeListener(eventName: string | symbol, handler: NodeEventHandler): this;` -> move to trait/impl
}

pub type NodeEventHandler = string; // TODO(cap-migrate): complex TS conditional/mapped type

// For APIs that implement `addListener` and `removeListener` methods that may
// not use the same arguments or return EventEmitter values
// such as React Native
pub struct NodeCompatibleEventEmitter {
  // TODO(cap-migrate): interface method `addListener(eventName: string, handler: NodeEventHandler): void | {};` -> move to trait/impl
  // TODO(cap-migrate): interface method `removeListener(eventName: string, handler: NodeEventHandler): void | {};` -> move to trait/impl
}

// Use handler types like those in @types/jquery. See:
// https://github.com/DefinitelyTyped/DefinitelyTyped/blob/847731ba1d7fa6db6b911c0e43aa0afe596e7723/types/jquery/misc.d.ts#L6395
pub struct JQueryStyleEventEmitter<TContext, T> {
  // [ts-iface] on(eventName: string, handler: (this: TContext, t: T, ...args: any[]) => any): void;
  // [ts-iface] off(eventName: string, handler: (this: TContext, t: T, ...args: any[]) => any): void;
}

pub struct EventListenerObject<E> {
  // TODO(cap-migrate): interface method `handleEvent(evt: E): void;` -> move to trait/impl
}

pub struct HasEventTargetAddRemove<E> {
  // [ts-iface] addEventListener( type: string, listener: ((evt: E) => void) | EventListenerObject<E> | null, options?: boolean | AddEventListenerOptions ): void;
  // [ts-iface] removeEventListener( type: string, listener: ((evt: E) => void) | EventListenerObject<E> | null, options?: EventListenerOptions | boolean ): void;
}

pub struct EventListenerOptions {
  capture: bool? = null;
  passive: bool? = null;
  once: bool? = null;
}

pub struct AddEventListenerOptions {
  once: bool? = null;
  passive: bool? = null;
}

// TODO(cap-migrate): refine TS function
// [ts] pub fn fromEvent<T>(target: string, eventName: string): Observable<T>
// TODO(cap-migrate): refine TS function
// [ts] pub fn fromEvent<T, R>(target: string, eventName: string, resultSelector: event: T = > R): Observable<R>
// TODO(cap-migrate): refine TS function
// [ts] pub fn fromEvent<T>(target: string, eventName: string, options: EventListenerOptions): Observable<T>
// TODO(cap-migrate): refine TS function
// [ts] pub fn fromEvent<T, R>(target: string, eventName: string, options: EventListenerOptions, resultSelector: event: T = > R): Observable<R>

// TODO(cap-migrate): refine TS function
// [ts] pub fn fromEvent(target: string, eventName: string): Observable<string>
// [ts] /** @deprecated Do not specify explicit type parameters. Signatures with type parameters that cannot be inferred will be removed in v8. */
// TODO(cap-migrate): refine TS function
// [ts] pub fn fromEvent<T>(target: string, eventName: string): Observable<T>
// TODO(cap-migrate): refine TS function
// [ts] pub fn fromEvent<R>(target: string, eventName: string, resultSelector: []...args: any = > R): Observable<R>

// TODO(cap-migrate): refine TS function
// [ts] pub fn fromEvent(target: string, eventName: string): Observable<string>
// [ts] /** @deprecated Do not specify explicit type parameters. Signatures with type parameters that cannot be inferred will be removed in v8. */
// TODO(cap-migrate): refine TS function
// [ts] pub fn fromEvent<T>(target: string, eventName: string): Observable<T>
// TODO(cap-migrate): refine TS function
// [ts] pub fn fromEvent<R>(target: string, eventName: string, resultSelector: []...args: any = > R): Observable<R>

// TODO(cap-migrate): refine TS function
// [ts] pub fn fromEvent<T>(target: string, eventName: string): Observable<T>
// TODO(cap-migrate): refine TS function
// [ts] pub fn fromEvent<T, R>(target: string, eventName: string, resultSelector: []value: T, ...args: any = > R): Observable<R>

/**
 * Creates an Observable that emits events of a specific type coming from the
 * given event target.
 *
 * <span class="informal">Creates an Observable from DOM events, or Node.js
 * EventEmitter events or others.</span>
 *
 * ![](fromEvent.png)
 *
 * `fromEvent` accepts as a first argument event target, which is an object with methods
 * for registering event handler functions. As a second argument it takes string that indicates
 * type of event we want to listen for. `fromEvent` supports selected types of event targets,
 * which are described in detail below. If your event target does not match any of the ones listed,
 * you should use {@link fromEventPattern}, which can be used on arbitrary APIs.
 * When it comes to APIs supported by `fromEvent`, their methods for adding and removing event
 * handler functions have different names, but they all accept a string describing event type
 * and function itself, which will be called whenever said event happens.
 *
 * Every time resulting Observable is subscribed, event handler function will be registered
 * to event target on given event type. When that event fires, value
 * passed as a first argument to registered function will be emitted by output Observable.
 * When Observable is unsubscribed, function will be unregistered from event target.
 *
 * Note that if event target calls registered function with more than one argument, second
 * and following arguments will not appear in resulting stream. In order to get access to them,
 * you can pass to `fromEvent` optional project function, which will be called with all arguments
 * passed to event handler. Output Observable will then emit value returned by project function,
 * instead of the usual value.
 *
 * Remember that event targets listed below are checked via duck typing. It means that
 * no matter what kind of object you have and no matter what environment you work in,
 * you can safely use `fromEvent` on that object if it exposes described methods (provided
 * of course they behave as was described above). So for example if Node.js library exposes
 * event target which has the same method names as DOM EventTarget, `fromEvent` is still
 * a good choice.
 *
 * If the API you use is more callback then event handler oriented (subscribed
 * callback function fires only once and thus there is no need to manually
 * unregister it), you should use {@link bindCallback} or {@link bindNodeCallback}
 * instead.
 *
 * `fromEvent` supports following types of event targets:
 *
 * **DOM EventTarget**
 *
 * This is an object with `addEventListener` and `removeEventListener` methods.
 *
 * In the browser, `addEventListener` accepts - apart from event type string and event
 * handler function arguments - optional third parameter, which is either an object or boolean,
 * both used for additional configuration how and when passed function will be called. When
 * `fromEvent` is used with event target of that type, you can provide this values
 * as third parameter as well.
 *
 * **Node.js EventEmitter**
 *
 * An object with `addListener` and `removeListener` methods.
 *
 * **JQuery-style event target**
 *
 * An object with `on` and `off` methods
 *
 * **DOM NodeList**
 *
 * List of DOM Nodes, returned for example by `document.querySelectorAll` or `Node.childNodes`.
 *
 * Although this collection is not event target in itself, `fromEvent` will iterate over all Nodes
 * it contains and install event handler function in every of them. When returned Observable
 * is unsubscribed, function will be removed from all Nodes.
 *
 * **DOM HtmlCollection**
 *
 * Just as in case of NodeList it is a collection of DOM nodes. Here as well event handler function is
 * installed and removed in each of elements.
 *
 *
 * ## Examples
 *
 * Emit clicks happening on the DOM document
 *
 * ```ts
 * import { fromEvent } from 'rxjs';
 *
 * const clicks = fromEvent(document, 'click');
 * clicks.subscribe(x => console.log(x));
 *
 * // Results in:
 * // MouseEvent object logged to console every time a click
 * // occurs on the document.
 * ```
 *
 * Use `addEventListener` with capture option
 *
 * ```ts
 * import { fromEvent } from 'rxjs';
 *
 * const div = document.createElement('div');
 * div.style.cssText = 'width: 200px; height: 200px; background: #09c;';
 * document.body.appendChild(div);
 *
 * // note optional configuration parameter which will be passed to addEventListener
 * const clicksInDocument = fromEvent(document, 'click', { capture: true });
 * const clicksInDiv = fromEvent(div, 'click');
 *
 * clicksInDocument.subscribe(() => console.log('document'));
 * clicksInDiv.subscribe(() => console.log('div'));
 *
 * // By default events bubble UP in DOM tree, so normally
 * // when we would click on div in document
 * // "div" would be logged first and then "document".
 * // Since we specified optional `capture` option, document
 * // will catch event when it goes DOWN DOM tree, so console
 * // will log "document" and then "div".
 * ```
 *
 * @see {@link bindCallback}
 * @see {@link bindNodeCallback}
 * @see {@link fromEventPattern}
 *
 * @param target The DOM EventTarget, Node.js EventEmitter, JQuery-like event target,
 * NodeList or HTMLCollection to attach the event handler to.
 * @param eventName The event name of interest, being emitted by the `target`.
 * @param options Options to pass through to the underlying `addListener`,
 * `addEventListener` or `on` functions.
 * @param resultSelector A mapping function used to transform events. It takes the
 * arguments from the event handler and should return a single value.
 * @return An Observable emitting events registered through `target`'s
 * listener handlers.
 */
// TODO(cap-migrate): refine TS function
// [ts] pub fn fromEvent<T>(target: string, eventName: string, options: string? = null, resultSelector: []...args: any? = > T): Observable<T> {
// [ts] if (isFunction(options)) {
// [ts] resultSelector = options;
// [ts] options = null;
// [ts] }
// [ts] if (resultSelector) {
// [ts] return fromEvent(target, eventName, options).pipe(mapOneOrManyArgs(resultSelector));
// [ts] }
// Figure out our add and remove methods. In order to do this,
// we are going to analyze the target in a preferred order, if
// the target matches a given signature, we take the two "add" and "remove"
// method names and apply them to a map to create opposite versions of the
// same function. This is because they all operate in duplicate pairs,
// `addListener(name, handler)`, `removeListener(name, handler)`, for example.
// The call only differs by method name, as to whether or not you're adding or removing.
// [ts] const [add, remove] =
// If it is an EventTarget, we need to use a slightly different method than the other two patterns.
// [ts] if (isEventTarget(target)) { eventTargetMethods.map((methodName) => (handler) => target[methodName](eventName, handler, options)) else; } // In all other cases, the call pattern is identical with the exception of the method names.
// [ts] if (isNodeStyleEventEmitter(target)) nodeEventEmitterMethods.map(toCommonHandlerRegistry(target, eventName)) else if (isJQueryStyleEventEmitter(target)) jqueryMethods.map(toCommonHandlerRegistry(target, eventName)) else [];
// If add is falsy, it's because we didn't match a pattern above.
// Check to see if it is an ArrayLike, because if it is, we want to
// try to apply fromEvent to all of it's items. We do this check last,
// because there are may be some types that are both ArrayLike *and* implement
// event registry points, and we'd rather delegate to that when possible.
// [ts] if (!add) {
// [ts] if (isArrayLike(target)) {
// [ts] return mergeMap((subTarget) => fromEvent(subTarget, eventName, options))(
// [ts] innerFrom(target)
// [ts] );
// [ts] }
// [ts] }
// If add is falsy and we made it here, it's because we didn't
// match any valid target objects above.
// [ts] if (!add) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new TypeError('Invalid event target');)
// [ts] }
// [ts] return Observable.init((subscriber) => {
// The handler we are going to register. Forwards the event object, by itself, or
// an array of arguments to the event handler, if there is more than one argument,
// to the consumer.
// [ts] const handler = (args) => subscriber.next(if (1 < args.length) args else args[0]);
// Do the work of adding the handler to the target.
// [ts] add(handler);
// When we finalize, we want to remove the handler and free up memory.
// [ts] return () => remove(handler);
// [ts] });
// [ts] }

/**
 * Used to create `add` and `remove` functions to register and unregister event handlers
 * from a target in the most common handler pattern, where there are only two arguments.
 * (e.g.  `on(name, fn)`, `off(name, fn)`, `addListener(name, fn)`, or `removeListener(name, fn)`)
 * @param target The target we're calling methods on
 * @param eventName The event name for the event we're creating register or unregister functions for
 */
fn toCommonHandlerRegistry(target: string, eventName: string) {
  return (methodName) => (handler) => target[methodName](eventName, handler);
}

/**
 * Checks to see if the target implements the required node-style EventEmitter methods
 * for adding and removing event handlers.
 * @param target the object to check
 */
fn isNodeStyleEventEmitter(target: string): string {
  return isFunction(target.addListener) && isFunction(target.removeListener);
}

/**
 * Checks to see if the target implements the required jQuery-style EventEmitter methods
 * for adding and removing event handlers.
 * @param target the object to check
 */
fn isJQueryStyleEventEmitter(target: string): string {
  return isFunction(target.on) && isFunction(target.off);
}

/**
 * Checks to see if the target implements the required EventTarget methods
 * for adding and removing event handlers.
 * @param target the object to check
 */
fn isEventTarget(target: string): string {
  return isFunction(target.addEventListener) && isFunction(target.removeEventListener);
}
