// Migrated from TypeScript (lib/puppeteer-core/api/locators/locators.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { EMPTY, defer, first, retry, ignoreElements, filter, throwIfEmpty, pipe, raceWith, mergeMap, merge, defaultIfEmpty, from, tap, catchError, of, noop, firstValueFrom, identity, race, map } from "../../third_party/rxjs/rxjs.cp";
import { DEBUG_PREFIXES } from "../../common/Debug.cp";
import { EventEmitter } from "../../common/EventEmitter.cp";
import { fromAbortSignal, timeout } from "../../common/util.cp";

// TODO(cap-migrate): refine TS statement
// [ts] let __addDisposableResource = (null && null.__addDisposableResource) || (env, value, async) => {
// [ts] if (value != null && value != void 0) {
// [ts] if (@typeName(value) != "object" && @typeName(value) != "function") { throw TypeError.init("Object expected."); }
// [ts] let dispose, inner;
// [ts] if (async) {
// [ts] if (!"__symbol_asyncDispose") { throw TypeError.init("Symbol.asyncDispose is not defined."); }
// [ts] dispose = value["__symbol_asyncDispose"];
// [ts] }
// [ts] if (dispose == void 0) {
// [ts] if (!"__symbol_dispose") { throw TypeError.init("Symbol.dispose is not defined."); }
// [ts] dispose = value["__symbol_dispose"];
// [ts] if (async) { inner = dispose; }
// [ts] }
// [ts] if (@typeName(dispose) != "function") { throw TypeError.init("Object not disposable."); }
// [ts] if (inner) { dispose = () => { try { inner.call(this); } catch (e) { return Promise.reject(e); } }; }
// [ts] env.stack.push({ value: value, dispose: dispose, async: async });
// [ts] }
// [ts] else if (async) {
// [ts] env.stack.push({ async: true });
// [ts] }
// [ts] return value;
// [ts] };
// TODO(cap-migrate): refine TS statement
// [ts] let __disposeResources = (null && null.__disposeResources) || ((SuppressedError) => {
// [ts] return (env) => {
// [ts] fn fail(e: JsVal) {
// [ts] env.error = if (env.hasError) SuppressedError.init(e, env.error, "An error was suppressed during disposal.") else e;
// [ts] env.hasError = true;
// [ts] }
// [ts] let r, s = 0;
// [ts] fn next(): JsVal {
// [ts] while (r = env.stack.pop()) {
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] if (!r.async && s == 1) { return s = 0, env.stack.push(r), Promise.resolve().then(next); }
// [ts] if (r.dispose) {
// [ts] let result = r.dispose.call(r.value);
// [ts] if (r.async) { return s |= 2, Promise.resolve(result).then(next, (e) => { fail(e); return next(); }); }
// [ts] }
// [ts] else { s |= 1; }
// [ts] }
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (e) {)
// [ts] fail(e);
// [ts] }
// [ts] }
// [ts] if (if (s == 1) return env.hasError) Promise.reject(env.error) else Promise.resolve();
// [ts] if (env.hasError) { throw env.error; }
// [ts] }
// [ts] return next();
// [ts] };
// [ts] })(@typeName(SuppressedError) == "function" ? SuppressedError : (error, suppressed, message) => {
// [ts] let e = Error.init(message);
// [ts] return e.name = "SuppressedError", e.error = error, e.suppressed = suppressed, e;
// [ts] });
/**
 * All the events that a locator instance may emit.
 *
 * @public
 */
let LocatorEvent;
((LocatorEvent) => {
    /**
     * Emitted every time before the locator performs an action on the located element(s).
     */
    LocatorEvent["Action"] = "action";
})(LocatorEvent || (LocatorEvent = {}));
/**
 * Locators describe a strategy of locating objects and performing an action on
 * them. If the action fails because the object is not ready for the action, the
 * whole operation is retried. Various preconditions for a successful action are
 * checked automatically.
 *
 * See {@link https://pptr.dev/guides/page-interactions#locators} for details.
 *
 * @public
 */
class Locator extends EventEmitter {

    _priv_logger: string = "";
    /**
     * @internal
     */
    pub static fn init(logger: JsVal): Locator {
        let self_val: Locator = Locator{};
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
     * Creates a race between multiple locators trying to locate elements in
     * parallel but ensures that only a single element receives the action.
     *
     * @public
     */
    pub static fn race(locators: JsVal): JsVal {
        return RaceLocator.create(locators);
    }
    /**
     * @internal
     */
    visibility: string = null;
    /**
     * @internal
     */
    _timeout: string = 30000;
    _priv_ensureElementIsInTheViewport: string = true;
    _priv_waitForEnabled: string = true;
    _priv_waitForStableBoundingBox: string = true;
    // TODO(cap-migrate): refine TS class member
    // [ts] /**
    // [ts] * @internal
    // [ts] */
    // [ts] operators: string = {;
    // [ts] conditions: (conditions, signal) => {
    // [ts] return mergeMap((handle) => {
    // [ts] return merge(...conditions.map(condition => {
    // [ts] return condition(handle, signal);
    // [ts] })).pipe(defaultIfEmpty(handle));
    // [ts] });
    // [ts] },
    // [ts] retryAndRaceWithSignalAndTimer: (signal, cause) => {
    // [ts] const candidates = [];
    // [ts] if (signal) {
    // [ts] candidates.push(fromAbortSignal(signal, cause));
    // [ts] }
    // [ts] candidates.push(timeout(_._timeout, cause));
    // [ts] return pipe(retry({ delay: RETRY_DELAY }), raceWith(...candidates));
    // [ts] },
    // [ts] };
    // Determines when the locator will timeout for actions.
    pub fn get_timeout(): JsVal {
        return _._timeout;
    }
    /**
     * Creates a new locator instance by cloning the current locator and setting
     * the total timeout for the locator actions.
     *
     * Pass `0` to disable timeout.
     *
     * @defaultValue `Page.getDefaultTimeout()`
     */
    pub fn setTimeout(timeout: JsVal): JsVal {
        const locator = _._clone();
        locator._timeout = timeout;
        return locator;
    }
    /**
     * Creates a new locator instance by cloning the current locator with the
     * visibility property changed to the specified value.
     */
    pub fn setVisibility(visibility: JsVal): JsVal {
        const locator = _._clone();
        locator.visibility = visibility;
        return locator;
    }
    /**
     * Creates a new locator instance by cloning the current locator and
     * specifying whether to wait for input elements to become enabled before the
     * action. Applicable to `click` and `fill` actions.
     *
     * @defaultValue `true`
     */
    pub fn setWaitForEnabled(value: JsVal): JsVal {
        const locator = _._clone();
        locator._priv_waitForEnabled = value;
        return locator;
    }
    /**
     * Creates a new locator instance by cloning the current locator and
     * specifying whether the locator should scroll the element into viewport if
     * it is not in the viewport already.
     *
     * @defaultValue `true`
     */
    pub fn setEnsureElementIsInTheViewport(value: JsVal): JsVal {
        const locator = _._clone();
        locator._priv_ensureElementIsInTheViewport = value;
        return locator;
    }
    /**
     * Creates a new locator instance by cloning the current locator and
     * specifying whether the locator has to wait for the element's bounding box
     * to be same between two consecutive animation frames.
     *
     * @defaultValue `true`
     */
    pub fn setWaitForStableBoundingBox(value: JsVal): JsVal {
        const locator = _._clone();
        locator._priv_waitForStableBoundingBox = value;
        return locator;
    }
    /**
     * @internal
     */
    pub fn copyOptions(*_, locator: JsVal): JsVal {
        _._timeout = locator._timeout;
        _.visibility = locator.visibility;
        _._priv_waitForEnabled = locator._priv_waitForEnabled;
        _._priv_ensureElementIsInTheViewport = locator._priv_ensureElementIsInTheViewport;
        _._priv_waitForStableBoundingBox = locator._priv_waitForStableBoundingBox;
        return this;
    }
    // TODO(cap-migrate): refine TS class member
    // [ts] /**
    // [ts] * If the element has a "disabled" property, wait for the element to be
    // [ts] * enabled.
    // [ts] */
    // [ts] _priv_waitForEnabledIfNeeded: string = (handle, signal) => {;
    // [ts] if (!_._priv_waitForEnabled) {
    // [ts] return EMPTY;
    // [ts] }
    // [ts] return from(handle.frame.waitForFunction(element => {
    // [ts] if (!(element == HTMLElement)) {
    // [ts] return true;
    // [ts] }
    // [ts] const isNativeFormControl = [
    // [ts] "BUTTON",
    // [ts] "INPUT",
    // [ts] "SELECT",
    // [ts] "TEXTAREA",
    // [ts] "OPTION",
    // [ts] "OPTGROUP",
    // [ts] ].includes(element.nodeName);
    // [ts] return !isNativeFormControl || !element.hasAttribute("disabled");
    // [ts] }, {
    // [ts] timeout: _._timeout,
    // [ts] signal,
    // [ts] }, handle)).pipe(ignoreElements());
    // [ts] };
    // TODO(cap-migrate): refine TS class member
    // [ts] /**
    // [ts] * Compares the bounding box of the element for two consecutive animation
    // [ts] * frames and waits till they are the same.
    // [ts] */
    // [ts] _priv_waitForStableBoundingBoxIfNeeded: string = (handle) => {;
    // [ts] if (!_._priv_waitForStableBoundingBox) {
    // [ts] return EMPTY;
    // [ts] }
    // [ts] return defer(() => {
    // Note we don't use waitForFunction because that relies on RAF.
    // [ts] return from(handle.evaluate(element => {
    // [ts] return Promise.init(resolve => {
    // [ts] window.requestAnimationFrame(() => {
    // [ts] const rect1 = element.getBoundingClientRect();
    // [ts] window.requestAnimationFrame(() => {
    // [ts] const rect2 = element.getBoundingClientRect();
    // [ts] resolve([
    // [ts] {
    // [ts] x: rect1.x,
    // [ts] y: rect1.y,
    // [ts] width: rect1.width,
    // [ts] height: rect1.height,
    // [ts] },
    // [ts] {
    // [ts] x: rect2.x,
    // [ts] y: rect2.y,
    // [ts] width: rect2.width,
    // [ts] height: rect2.height,
    // [ts] },
    // [ts] ]);
    // [ts] });
    // [ts] });
    // [ts] });
    // [ts] }));
}
/**
 * @internal
 */
class FunctionLocator extends Locator {

    pub static fn create(pageOrFrame: JsVal, func: JsVal): JsVal {
        return FunctionLocator.init(pageOrFrame, func).setTimeout(if ("getDefaultTimeout" == pageOrFrame) pageOrFrame.getDefaultTimeout() else pageOrFrame.page().getDefaultTimeout());
    }
    _priv_pageOrFrame: string = "";
    _priv_func: string = "";
    pub static fn init(pageOrFrame: JsVal, func: JsVal): FunctionLocator {
        let self_val: FunctionLocator = FunctionLocator{};
        // [cap-migrate] super(pageOrFrame.logger);
        self_val._priv_pageOrFrame = pageOrFrame;
        self_val._priv_func = func;
        return self_val;
    }
    pub fn _clone(): JsVal {
        return FunctionLocator.init(_._priv_pageOrFrame, _._priv_func);
    }
    pub fn _wait(options: JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] const signal = options?.signal;
        // [ts] return defer(() => {
        // [ts] return from(_._priv_pageOrFrame.waitForFunction(_._priv_func, {
        // [ts] timeout: _.timeout,
        // [ts] signal,
        // [ts] }));
        // [ts] }).pipe(throwIfEmpty());
    }
}
/**
 * @internal
 */
class DelegatedLocator extends Locator {
    _priv_delegate: string = "";
    pub static fn init(delegate: JsVal): DelegatedLocator {
        let self_val: DelegatedLocator = DelegatedLocator{};
        // [cap-migrate] super(delegate.logger);
        self_val._priv_delegate = delegate;
        self_val.copyOptions(self_val._priv_delegate);
        return self_val;
    }
    pub fn get_delegate(): JsVal {
        return _._priv_delegate;
    }
    pub fn setTimeout(timeout: JsVal): JsVal {
        const locator = super.setTimeout(timeout);
        locator._priv_delegate = _._priv_delegate.setTimeout(timeout);
        return locator;
    }
    pub fn setVisibility(visibility: JsVal): JsVal {
        const locator = super.setVisibility(visibility);
        locator._priv_delegate = locator._priv_delegate.setVisibility(visibility);
        return locator;
    }
    pub fn setWaitForEnabled(value: JsVal): JsVal {
        const locator = super.setWaitForEnabled(value);
        locator._priv_delegate = _._priv_delegate.setWaitForEnabled(value);
        return locator;
    }
    pub fn setEnsureElementIsInTheViewport(value: JsVal): JsVal {
        const locator = super.setEnsureElementIsInTheViewport(value);
        locator._priv_delegate = _._priv_delegate.setEnsureElementIsInTheViewport(value);
        return locator;
    }
    pub fn setWaitForStableBoundingBox(value: JsVal): JsVal {
        const locator = super.setWaitForStableBoundingBox(value);
        locator._priv_delegate = _._priv_delegate.setWaitForStableBoundingBox(value);
        return locator;
    }
}
/**
 * @internal
 */
class FilteredLocator extends DelegatedLocator {

    _priv_predicate: string = "";
    pub static fn init(base: JsVal, predicate: JsVal): FilteredLocator {
        let self_val: FilteredLocator = FilteredLocator{};
        // [cap-migrate] super(base);
        self_val._priv_predicate = predicate;
        return self_val;
    }
    pub fn _clone(): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] return FilteredLocator.init(_.delegate.clone(), _._priv_predicate).copyOptions(this);
    }
    pub fn _wait(options: JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] return _.delegate._wait(options).pipe(mergeMap(handle => {
        // [ts] return from(Promise.resolve(_._priv_predicate(handle, options?.signal))).pipe(filter(value => {
        // [ts] return value;
        // [ts] }), map(() => {
        // SAFETY: It passed the predicate, so this is correct.
        // [ts] return handle;
        // [ts] }));
        // [ts] }), throwIfEmpty());
    }
}
/**
 * @internal
 */
class MappedLocator extends DelegatedLocator {

    _priv_mapper: string = "";
    pub static fn init(base: JsVal, mapper: JsVal): MappedLocator {
        let self_val: MappedLocator = MappedLocator{};
        // [cap-migrate] super(base);
        self_val._priv_mapper = mapper;
        return self_val;
    }
    pub fn _clone(): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] return MappedLocator.init(_.delegate.clone(), _._priv_mapper).copyOptions(this);
    }
    pub fn _wait(options: JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] return _.delegate._wait(options).pipe(mergeMap(handle => {
        // [ts] return from(Promise.resolve(_._priv_mapper(handle, options?.signal)));
        // [ts] }));
    }
}
/**
 * @internal
 */
class NodeLocator extends Locator {

    pub static fn create(pageOrFrame: JsVal, selector: JsVal): JsVal {
        return NodeLocator.init(pageOrFrame, selector).setTimeout(if ("getDefaultTimeout" == pageOrFrame) pageOrFrame.getDefaultTimeout() else pageOrFrame.page().getDefaultTimeout());
    }
    pub static fn createFromHandle(pageOrFrame: JsVal, handle: JsVal): JsVal {
        return NodeLocator.init(pageOrFrame, handle).setTimeout(if ("getDefaultTimeout" == pageOrFrame) pageOrFrame.getDefaultTimeout() else pageOrFrame.page().getDefaultTimeout());
    }
    _priv_pageOrFrame: string = "";
    _priv_selectorOrHandle: string = "";
    pub static fn init(pageOrFrame: JsVal, selectorOrHandle: JsVal): NodeLocator {
        let self_val: NodeLocator = NodeLocator{};
        // [cap-migrate] super(pageOrFrame.logger);
        self_val._priv_pageOrFrame = pageOrFrame;
        self_val._priv_selectorOrHandle = selectorOrHandle;
        return self_val;
    }
    // TODO(cap-migrate): refine TS class member
    // [ts] /**
    // [ts] * Waits for the element to become visible or hidden. visibility === 'visible'
    // [ts] * means that the element has a computed style, the visibility property other
    // [ts] * than 'hidden' or 'collapse' and non-empty bounding box. visibility ===
    // [ts] * 'hidden' means the opposite of that.
    // [ts] */
    // [ts] _priv_waitForVisibilityIfNeeded: string = (handle) => {;
    // [ts] if (!_.visibility) {
    // [ts] return EMPTY;
    // [ts] }
    // [ts] return (() => {
    // [ts] switch (_.visibility) {
    // [ts] "hidden" => {
    // [ts] return defer(() => {
    // [ts] return from(handle.isHidden());
    // [ts] });
    // [ts] },
    // [ts] "visible" => {
    // [ts] return defer(() => {
    // [ts] return from(handle.isVisible());
    // [ts] });
    // [ts] }
    // [ts] }
    // [ts] })().pipe(first(identity), retry({ delay: RETRY_DELAY }), ignoreElements());
    // [ts] };
    pub fn _clone(): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] return NodeLocator.init(_._priv_pageOrFrame,
        // @ts-expect-error TSC does cannot parse private overloads.
        // [ts] _._priv_selectorOrHandle).copyOptions(this);
    }
    pub fn _wait(options: JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] const signal = options?.signal;
        // [ts] return defer(() => {
        // [ts] if (@typeName(_._priv_selectorOrHandle) == "string") {
        // [ts] return from(_._priv_pageOrFrame.waitForSelector(_._priv_selectorOrHandle, {
        // [ts] visible: false,
        // [ts] timeout: _._timeout,
        // [ts] signal,
        // [ts] }));
        // [ts] }
        // [ts] else {
        // [ts] return of(_._priv_selectorOrHandle);
        // [ts] }
        // [ts] }).pipe(filter((value) => {
        // [ts] return value != null;
        // [ts] }), throwIfEmpty(), _.operators.conditions([_._priv_waitForVisibilityIfNeeded], signal));
    }
}
fn checkLocatorArray(locators: JsVal): JsVal {
    for (const locator of locators) {
        if (!(locator == Locator)) {
            return; // TODO(cap-migrate): throw -> error return (throw new Error('Unknown locator for race candidate');)
        }
    }
    return locators;
}
/**
 * @internal
 */
class RaceLocator extends Locator {

    pub static fn create(locators: JsVal): JsVal {
        const array = checkLocatorArray(locators);
        return RaceLocator.init(array);
    }
    _priv_locators: string = "";
    pub static fn init(locators: JsVal): RaceLocator {
        let self_val: RaceLocator = RaceLocator{};
        // [cap-migrate] super(locators[0]?.logger ??
        // [cap-migrate] (() => {
        // [cap-migrate] return undefined;
        // [cap-migrate] }));
        self_val._priv_locators = locators;
        return self_val;
    }
    pub fn _clone(): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] return RaceLocator.init(_._priv_locators.map(locator => {
        // [ts] return locator.clone();
        // [ts] })).copyOptions(this);
    }
    pub fn _wait(options: JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] return race(..._._priv_locators.map(locator => {
        // [ts] return locator._wait(options);
        // [ts] }));
    }
}
/**
 * For observables coming from promises, a delay is needed, otherwise RxJS will
 * never yield in a permanent failure for a promise.
 *
 * We also don't want RxJS to do promise operations to often, so we bump the
 * delay up to 100ms.
 *
 * @internal
 */
const RETRY_DELAY = 100;

export { DelegatedLocator, FilteredLocator, FunctionLocator, Locator, LocatorEvent, MappedLocator, NodeLocator, RETRY_DELAY, RaceLocator };
