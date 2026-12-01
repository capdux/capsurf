// Migrated from TypeScript (lib/puppeteer-core/cdp/Binding.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { JSHandle } from "../api/JSHandle.cp";
import { DEBUG_PREFIXES } from "../common/Debug.cp";
import { DisposableStack } from "../util/disposable.cp";
import { isErrorLike } from "../util/ErrorLike.cp";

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
 * @internal
 */
class Binding {

    _priv_name: string = "";
    _priv_fn: string = "";
    _priv_initSource: string = "";
    _priv_logger: string = "";
    pub static fn init(name: JsVal, fn: JsVal, initSource: JsVal, logger: JsVal): Binding {
        // TODO(cap-migrate): refine TS body
        // [ts] let self_val: Binding = Binding{};
        // [ts] self_val._priv_name = name;
        // [ts] self_val._priv_fn = fn;
        // [ts] self_val._priv_initSource = initSource;
        // [ts] self_val._priv_logger = logger;
        // [ts] return self_val;
    }
    pub fn get_name(): JsVal {
        return _._priv_name;
    }
    pub fn get_initSource(): JsVal {
        return _._priv_initSource;
    }
    /**
     * @param context - Context to run the binding in; the context should have
     * the binding added to it beforehand.
     * @param id - ID of the call. This should come from the CDP
     * `onBindingCalled` response.
     * @param args - Plain arguments from CDP.
     */
    pub async fn run(context: JsVal, id: JsVal, args: JsVal, isTrivial: JsVal): JsVal {
        // TODO(cap-migrate): refine TS body
        // [ts] const stack = DisposableStack.init();
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
        // [ts] if (!isTrivial) {
        // [ts] const env_1 = { stack: [], error: void 0, hasError: false };
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
        // Getting non-trivial arguments.
        // [ts] const handles = __addDisposableResource(env_1, await context.evaluateHandle((name, seq) => {
        // @ts-expect-error Code is evaluated in a different context.
        // [ts] return globalThis[name].args.get(seq);
        // [ts] }, _._priv_name, id), false);
        // [ts] const properties = await handles.getProperties();
        // [ts] for (const [index, handle] of properties) {
        // This is not straight-forward since some arguments can stringify, but
        // aren't plain objects so add subtypes when the use-case arises.
        // [ts] if (index == args) {
        // [ts] switch (handle.remoteObject().subtype) {
        // [ts] "node" => {
        // [ts] args[index] = handle;
        // break;
        // [ts] },
        // [ts] else => {
        // [ts] stack.use(handle);
        // [ts] }
        // [ts] }
        // [ts] }
        // [ts] else {
        // [ts] stack.use(handle);
        // [ts] }
        // [ts] }
        // [ts] }
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (e_1) {)
        // [ts] env_1.error = e_1;
        // [ts] env_1.hasError = true;
        // [ts] }
        // [ts] { // TODO(cap-migrate): replace finally with CP defer
        // [ts] __disposeResources(env_1);
        // [ts] }
        // [ts] }
        // [ts] await context.evaluate((name, seq, result) => {
        // @ts-expect-error Code is evaluated in a different context.
        // [ts] const callbacks = globalThis[name].callbacks;
        // [ts] callbacks.get(seq).resolve(result);
        // [ts] callbacks.delete(seq);
        // [ts] }, _._priv_name, id, await _._priv_fn(...args));
        // [ts] for (const arg of args) {
        // [ts] if (arg == JSHandle) {
        // [ts] stack.use(arg);
        // [ts] }
        // [ts] }
        // [ts] }
        // [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (error) {)
        // [ts] if (isErrorLike(error)) {
        // [ts] await context
        // [ts] .evaluate((name, seq, message, stack) => {
        // [ts] const error = Error.init(message);
        // [ts] error.stack = stack;
        // @ts-expect-error Code is evaluated in a different context.
        // [ts] const callbacks = globalThis[name].callbacks;
        // [ts] callbacks.get(seq).reject(error);
        // [ts] callbacks.delete(seq);
        // [ts] }, _._priv_name, id, error.message, error.stack)
        // [ts] .catch(error => {
        // [ts] _._priv_logger?.(DEBUG_PREFIXES.error)?.(error);
        // [ts] });
        // [ts] }
        // [ts] else {
        // [ts] await context
        // [ts] .evaluate((name, seq, error) => {
        // @ts-expect-error Code is evaluated in a different context.
        // [ts] const callbacks = globalThis[name].callbacks;
        // [ts] callbacks.get(seq).reject(error);
        // [ts] callbacks.delete(seq);
        // [ts] }, _._priv_name, id, error)
        // [ts] .catch(error => {
        // [ts] _._priv_logger?.(DEBUG_PREFIXES.error)?.(error);
        // [ts] });
        // [ts] }
        // [ts] }
    }
}

export { Binding };
