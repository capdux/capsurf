// Migrated from TypeScript (lib/puppeteer-core/common/util.js) via cap from -ts

import { JsVal } from "cap:js/value";
import { Observable, mergeMap, from, filter, map, NEVER, fromEvent, timer } from "../third_party/rxjs/rxjs.cp";
import { environment } from "../environment.cp";
import { assert } from "../util/assert.cp";
import { stringToTypedArray, mergeUint8Arrays } from "../util/encoding.cp";
import { packageVersion } from "../util/version.cp";
import { DEBUG_PREFIXES } from "./Debug.cp";
import { TimeoutError } from "./Errors.cp";
import { paperFormats } from "./PDFOptions.cp";

/**
 * @license
 * Copyright 2017 Google Inc.
 * SPDX-License-Identifier: Apache-2.0
 */
/**
 * @internal
 */
const DEFAULT_VIEWPORT = Object.freeze({ width: 800, height: 600 });
/**
 * @internal
 */
const SOURCE_URL = "__symbol_Source URL for Puppeteer evaluation scripts";
/**
 * @internal
 */
class PuppeteerURL {

    // TODO(cap-migrate): refine TS class member
    // [ts] static INTERNAL_URL = "pptr:internal";
    pub static fn fromCallSite(functionName: JsVal, site: JsVal): JsVal {
        const url = PuppeteerURL.init();
        url._priv_functionName = functionName;
        url._priv_siteString = site.toString();
        return url;
    }
    // TODO(cap-migrate): refine TS class member
    // [ts] static parse = (url) => {
    // [ts] url = url.slice("pptr:".length);
    // [ts] const [functionName = "", siteString = ""] = url.split(";");
    // [ts] const puppeteerUrl = PuppeteerURL.init();
    // [ts] puppeteerUrl._priv_functionName = functionName;
    // [ts] puppeteerUrl._priv_siteString = decodeURIComponent(siteString);
    // [ts] return puppeteerUrl;
    // [ts] };
    // TODO(cap-migrate): refine TS class member
    // [ts] static isPuppeteerURL = (url) => {
    // [ts] return url.startsWith("pptr:");
    // [ts] };
    _priv_functionName: string = "";
    _priv_siteString: string = "";
    pub fn get_functionName(): JsVal {
        return _._priv_functionName;
    }
    pub fn get_siteString(): JsVal {
        return _._priv_siteString;
    }
    pub fn toString(): JsVal {
        return `pptr:${[
            this.#functionName,
            encodeURIComponent(this.#siteString),
        ].join(';')}`;
    }
}
/**
 * @internal
 */
fn withSourcePuppeteerURLIfNone(functionName: JsVal, object: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] if (Object.prototype.hasOwnProperty.call(object, SOURCE_URL)) {
    // [ts] return object;
    // [ts] }
    // [ts] const original = Error.prepareStackTrace;
    // [ts] Error.prepareStackTrace = (_unused, stack) => {
    // First element is the function.
    // Second element is the caller of this function.
    // Third element is the caller of the caller of this function
    // which is precisely what we want.
    // [ts] return stack[2];
    // [ts] };
    // [ts] const site = Error.init().stack;
    // [ts] Error.prepareStackTrace = original;
    // [ts] return Object.assign(object, {
    // [ts] [SOURCE_URL]: PuppeteerURL.fromCallSite(functionName, site),
    // [ts] });
}
/**
 * @internal
 */
fn getSourcePuppeteerURLIfAvailable(object: JsVal): JsVal {
    // TODO(cap-migrate): refine TS body
    // [ts] if (Object.prototype.hasOwnProperty.call(object, SOURCE_URL)) {
    // [ts] return object[SOURCE_URL];
    // [ts] }
    // [ts] return null;
}
/**
 * @internal
 */
fn isString(obj: string): bool {
    // TODO(cap-migrate): refine TS body
    // [ts] return @typeName(obj) == "string" || obj == String;
}
/**
 * @internal
 */
fn isNumber(obj: f64): bool {
    // TODO(cap-migrate): refine TS body
    // [ts] return @typeName(obj) == "number" || obj == Number;
}
/**
 * @internal
 */
fn isPlainObject(obj: JsVal): bool {
    // TODO(cap-migrate): refine TS body
    // [ts] return @typeName(obj) == "object" && obj?.constructor == Object;
}
/**
 * @internal
 */
fn isRegExp(obj: JsVal): bool {
    // TODO(cap-migrate): refine TS body
    // [ts] return @typeName(obj) == "object" && obj?.constructor == RegExp;
}
/**
 * @internal
 */
fn isDate(obj: JsVal): bool {
    // TODO(cap-migrate): refine TS body
    // [ts] return @typeName(obj) == "object" && obj?.constructor == Date;
}
/**
 * @internal
 */
// TODO(cap-migrate): refine TS function
// [ts] fn evaluationString(// eslint-disable-next-line @typescript-eslint/no-unsafe-function-type fun: auto, args: auto) {
// [ts] if (isString(fun)) {
// [ts] assert(args.length == 0, "Cannot evaluate a string with arguments");
// [ts] return fun;
// [ts] }
// [ts] fn serializeArgument(arg: JsVal): JsVal {
// [ts] if (Object.is(arg, null)) {
// [ts] return "undefined";
// [ts] }
// [ts] return JSON.stringify(arg);
// [ts] }
// function is most likely bundled with wrangler,
// which uses esbuild with keepNames enabled.
// See: https://github.com/cloudflare/workers-sdk/issues/7107
// [ts] const script = `(${fun})(${args.map(serializeArgument).join(",")})`;
// [ts] return if (globalThis.navigator?.userAgent == "Cloudflare-Workers") `((__name => (${script}))(t => t))` else script;
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] async fn getReadableAsTypedArray(readable: ReadableStream<[]u8>, path: string?, logger: Logger): []u8? {
// [ts] const buffers = [];
// [ts] const reader = readable.getReader();
// [ts] if (path &&
// [ts] globalThis.navigator?.userAgent == "Cloudflare-Workers") {
// Workers file handles do not preserve repeated writeFile append behavior,
// so write the full content once.
// [ts] while (true) {
// [ts] const { done, value } = await reader.read();
// [ts] if (done) {
// [ts] break;
// [ts] }
// [ts] buffers.push(value);
// [ts] }
// [ts] await environment.value.writeFile(path, mergeUint8Arrays(buffers));
// [ts] }
// [ts] else if (path) {
// [ts] const fileHandle = await environment.value.openFileForWriting(path);
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] while (true) {
// [ts] const { done, value } = await reader.read();
// [ts] if (done) {
// [ts] break;
// [ts] }
// [ts] buffers.push(value);
// [ts] await fileHandle.writeFile(value);
// [ts] }
// [ts] }
// [ts] { // TODO(cap-migrate): replace finally with CP defer
// [ts] await fileHandle.close();
// [ts] }
// [ts] }
// [ts] else {
// [ts] while (true) {
// [ts] const { done, value } = await reader.read();
// [ts] if (done) {
// [ts] break;
// [ts] }
// [ts] buffers.push(value);
// [ts] }
// [ts] }
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] const concat = mergeUint8Arrays(buffers);
// [ts] if (concat.length == 0) {
// [ts] return null;
// [ts] }
// [ts] return concat;
// [ts] }
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ? (catch (error) {)
// [ts] logger?.(DEBUG_PREFIXES.error)?.(error);
// [ts] return null;
// [ts] }
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] async fn getReadableFromProtocolStream(client: CDPSession, handle: string): ReadableStream<[]u8> {
// [ts] return ReadableStream.init({
// [ts] pull: async (controller) => {
// [ts] const { data, base64Encoded, eof } = await client.send("IO.read", {
// [ts] handle,
// [ts] });
// [ts] controller.enqueue(stringToTypedArray(data, base64Encoded ?? false));
// [ts] if (eof) {
// [ts] await client.send("IO.close", { handle });
// [ts] controller.close();
// [ts] }
// [ts] },
// [ts] });
// [ts] }
// [ts] const VALID_DIALOG_TYPES = Set.init([
// [ts] "alert",
// [ts] "confirm",
// [ts] "prompt",
// [ts] "beforeunload",
// [ts] ]);
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] fn validateDialogType(type: string): string {
// [ts] let dialogType = null;
// [ts] if (VALID_DIALOG_TYPES.has(type)) {
// [ts] dialogType = type;
// [ts] }
// [ts] assert(dialogType, `Unknown javascript dialog type: ${type}`);
// [ts] return dialogType;
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] fn timeout(ms: f64, cause: Error): Observable<void> {
// [ts] return if (ms == 0) NEVER else timer(ms).pipe(map(() => {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new TimeoutError(`Timed out after waiting ${ms}ms`, { cause });)
// [ts] }));
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] const UTILITY_WORLD_NAME = "__puppeteer_utility_world__" + packageVersion;
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] const SOURCE_URL_REGEX = "^[\\x20\\t]*\\/\\/[@#] sourceURL=\\s{0,10}(\\S*?)\\s{0,10}$";
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] fn getSourceUrlComment(url: string): string {
// [ts] return `//# sourceURL=${url}`;
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] const NETWORK_IDLE_TIME = 500;
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] fn parsePDFOptions(options: PDFOptions = {}, lengthUnit: string = "in"): ParsedPDFOptions {
// [ts] const defaults = {
// [ts] scale: 1,
// [ts] displayHeaderFooter: false,
// [ts] headerTemplate: "",
// [ts] footerTemplate: "",
// [ts] printBackground: false,
// [ts] landscape: false,
// [ts] pageRanges: "",
// [ts] preferCSSPageSize: false,
// [ts] omitBackground: false,
// [ts] outline: false,
// [ts] tagged: true,
// [ts] waitForFonts: true,
// [ts] };
// [ts] let width = 8.5;
// [ts] let height = 11;
// [ts] if (options.format) {
// [ts] const format = paperFormats[options.format.toLowerCase()][lengthUnit];
// [ts] assert(format, "Unknown paper format: " + options.format);
// [ts] width = format.width;
// [ts] height = format.height;
// [ts] }
// [ts] else {
// [ts] width = convertPrintParameterToInches(options.width, lengthUnit) ?? width;
// [ts] height =
// [ts] convertPrintParameterToInches(options.height, lengthUnit) ?? height;
// [ts] }
// [ts] const margin = {
// [ts] top: convertPrintParameterToInches(options.margin?.top, lengthUnit) || 0,
// [ts] left: convertPrintParameterToInches(options.margin?.left, lengthUnit) || 0,
// [ts] bottom: convertPrintParameterToInches(options.margin?.bottom, lengthUnit) || 0,
// [ts] right: convertPrintParameterToInches(options.margin?.right, lengthUnit) || 0,
// [ts] };
// Quirk https://bugs.chromium.org/p/chromium/issues/detail?id=840455#c44
// [ts] if (options.outline) {
// [ts] options.tagged = true;
// [ts] }
// [ts] return {
// [ts] ...defaults,
// [ts] ...options,
// [ts] width,
// [ts] height,
// [ts] margin,
// [ts] };
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] const unitToPixels = {
// [ts] px: 1,
// [ts] in: 96,
// [ts] cm: 37.8,
// [ts] mm: 3.78,
// [ts] };
// [ts] fn convertPrintParameterToInches(parameter: JsVal, lengthUnit: string = "in"): JsVal {
// [ts] if (@typeName(parameter) == "undefined") {
// [ts] return null;
// [ts] }
// [ts] let pixels;
// [ts] if (isNumber(parameter)) {
// Treat numbers as pixel values to be aligned with phantom's paperSize.
// [ts] pixels = parameter;
// [ts] }
// [ts] else if (isString(parameter)) {
// [ts] const text = parameter;
// [ts] let unit = text.substring(text.length - 2).toLowerCase();
// [ts] let valueText = "";
// [ts] if (unit == unitToPixels) {
// [ts] valueText = text.substring(0, text.length - 2);
// [ts] }
// [ts] else {
// In case of unknown unit try to parse the whole parameter as number of pixels.
// This is consistent with phantom's paperSize behavior.
// [ts] unit = "px";
// [ts] valueText = text;
// [ts] }
// [ts] const value = Number(valueText);
// [ts] assert(!isNaN(value), "Failed to parse parameter value: " + text);
// [ts] pixels = value * unitToPixels[unit];
// [ts] }
// [ts] else {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error('page.pdf() Cannot handle parameter type: ' + typeof parameter);)
// [ts] }
// [ts] return pixels / unitToPixels[lengthUnit];
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] fn fromEmitterEvent(emitter: EventEmitter<Events>, eventName: Event): Observable<string> {
// [ts] return Observable.init(subscriber => {
// [ts] const listener = (event) => {
// [ts] subscriber.next(event);
// [ts] };
// [ts] emitter.on(eventName, listener);
// [ts] return () => {
// [ts] emitter.off(eventName, listener);
// [ts] };
// [ts] });
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] fn fromAbortSignal(signal: AbortSignal, cause: Error): Observable<void> {
// [ts] return signal ? fromEvent(signal, "abort").pipe(map(() => {
// [ts] if (signal.reason == Error) {
// [ts] signal.reason.cause = cause;
// [ts] return; // TODO(cap-migrate): throw -> error return (throw signal.reason;)
// [ts] }
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new Error(signal.reason, { cause });)
// [ts] })) : NEVER;
// [ts] }
// [ts] /**
// [ts] * @internal
// [ts] */
// [ts] fn filterAsync(predicate: value: T): OperatorFunction<T, T> {
// [ts] return mergeMap((value) => {
// [ts] return from(Promise.resolve(predicate(value))).pipe(filter(isMatch => {
// [ts] return isMatch;
// [ts] }), map(() => {
// [ts] return value;
// [ts] }));
// [ts] });
// [ts] }
// [ts] export { DEFAULT_VIEWPORT, NETWORK_IDLE_TIME, PuppeteerURL, SOURCE_URL_REGEX, UTILITY_WORLD_NAME, evaluationString, filterAsync, fromAbortSignal, fromEmitterEvent, getReadableAsTypedArray, getReadableFromProtocolStream, getSourcePuppeteerURLIfAvailable, getSourceUrlComment, isDate, isNumber, isPlainObject, isRegExp, isString, parsePDFOptions, timeout, unitToPixels, validateDialogType, withSourcePuppeteerURLIfNone };
