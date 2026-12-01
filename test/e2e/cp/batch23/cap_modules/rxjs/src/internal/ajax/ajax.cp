// Migrated from TypeScript (src/internal/ajax/ajax.ts) via cap from -ts

import { map } from "../operators/map.cp";
import { Observable } from "../Observable.cp";
import { AjaxConfig, AjaxRequest, AjaxDirection, ProgressEventType } from "./types.cp";
import { AjaxResponse } from "./AjaxResponse.cp";
import { AjaxTimeoutError, AjaxError } from "./errors.cp";

pub struct AjaxCreationMethod {
  /**
   * Creates an observable that will perform an AJAX request using the
   * [XMLHttpRequest](https://developer.mozilla.org/en-US/docs/Web/API/XMLHttpRequest) in
   * global scope by default.
   *
   * This is the most configurable option, and the basis for all other AJAX calls in the library.
   *
   * ## Example
   *
   * ```ts
   * import { ajax } from 'rxjs/ajax';
   * import { map, catchError, of } from 'rxjs';
   *
   * const obs$ = ajax({
   *   method: 'GET',
   *   url: 'https://api.github.com/users?per_page=5',
   *   responseType: 'json'
   * }).pipe(
   *   map(userResponse => console.log('users: ', userResponse)),
   *   catchError(error => {
   *     console.log('error: ', error);
   *     return of(error);
   *   })
   * );
   * ```
   */
  // TODO(cap-migrate): interface method `<T>(config: AjaxConfig): Observable<AjaxResponse<T>>;` -> move to trait/impl

  /**
   * Perform an HTTP GET using the
   * [XMLHttpRequest](https://developer.mozilla.org/en-US/docs/Web/API/XMLHttpRequest) in
   * global scope. Defaults to a `responseType` of `"json"`.
   *
   * ## Example
   *
   * ```ts
   * import { ajax } from 'rxjs/ajax';
   * import { map, catchError, of } from 'rxjs';
   *
   * const obs$ = ajax('https://api.github.com/users?per_page=5').pipe(
   *   map(userResponse => console.log('users: ', userResponse)),
   *   catchError(error => {
   *     console.log('error: ', error);
   *     return of(error);
   *   })
   * );
   * ```
   */
  // TODO(cap-migrate): interface method `<T>(url: string): Observable<AjaxResponse<T>>;` -> move to trait/impl

  /**
   * Performs an HTTP GET using the
   * [XMLHttpRequest](https://developer.mozilla.org/en-US/docs/Web/API/XMLHttpRequest) in
   * global scope by default, and a `responseType` of `"json"`.
   *
   * @param url The URL to get the resource from
   * @param headers Optional headers. Case-Insensitive.
   */
  // TODO(cap-migrate): interface method `get<T>(url: string, headers?: Record<string, string>): Observable<AjaxResponse<T>>;` -> move to trait/impl

  /**
   * Performs an HTTP POST using the
   * [XMLHttpRequest](https://developer.mozilla.org/en-US/docs/Web/API/XMLHttpRequest) in
   * global scope by default, and a `responseType` of `"json"`.
   *
   * Before sending the value passed to the `body` argument, it is automatically serialized
   * based on the specified `responseType`. By default, a JavaScript object will be serialized
   * to JSON. A `responseType` of `application/x-www-form-urlencoded` will flatten any provided
   * dictionary object to a url-encoded string.
   *
   * @param url The URL to get the resource from
   * @param body The content to send. The body is automatically serialized.
   * @param headers Optional headers. Case-Insensitive.
   */
  // TODO(cap-migrate): interface method `post<T>(url: string, body?: any, headers?: Record<string, string>): Observable<AjaxResponse<T>>;` -> move to trait/impl

  /**
   * Performs an HTTP PUT using the
   * [XMLHttpRequest](https://developer.mozilla.org/en-US/docs/Web/API/XMLHttpRequest) in
   * global scope by default, and a `responseType` of `"json"`.
   *
   * Before sending the value passed to the `body` argument, it is automatically serialized
   * based on the specified `responseType`. By default, a JavaScript object will be serialized
   * to JSON. A `responseType` of `application/x-www-form-urlencoded` will flatten any provided
   * dictionary object to a url-encoded string.
   *
   * @param url The URL to get the resource from
   * @param body The content to send. The body is automatically serialized.
   * @param headers Optional headers. Case-Insensitive.
   */
  // TODO(cap-migrate): interface method `put<T>(url: string, body?: any, headers?: Record<string, string>): Observable<AjaxResponse<T>>;` -> move to trait/impl

  /**
   * Performs an HTTP PATCH using the
   * [XMLHttpRequest](https://developer.mozilla.org/en-US/docs/Web/API/XMLHttpRequest) in
   * global scope by default, and a `responseType` of `"json"`.
   *
   * Before sending the value passed to the `body` argument, it is automatically serialized
   * based on the specified `responseType`. By default, a JavaScript object will be serialized
   * to JSON. A `responseType` of `application/x-www-form-urlencoded` will flatten any provided
   * dictionary object to a url-encoded string.
   *
   * @param url The URL to get the resource from
   * @param body The content to send. The body is automatically serialized.
   * @param headers Optional headers. Case-Insensitive.
   */
  // TODO(cap-migrate): interface method `patch<T>(url: string, body?: any, headers?: Record<string, string>): Observable<AjaxResponse<T>>;` -> move to trait/impl

  /**
   * Performs an HTTP DELETE using the
   * [XMLHttpRequest](https://developer.mozilla.org/en-US/docs/Web/API/XMLHttpRequest) in
   * global scope by default, and a `responseType` of `"json"`.
   *
   * @param url The URL to get the resource from
   * @param headers Optional headers. Case-Insensitive.
   */
  // TODO(cap-migrate): interface method `delete<T>(url: string, headers?: Record<string, string>): Observable<AjaxResponse<T>>;` -> move to trait/impl

  /**
   * Performs an HTTP GET using the
   * [XMLHttpRequest](https://developer.mozilla.org/en-US/docs/Web/API/XMLHttpRequest) in
   * global scope by default, and returns the hydrated JavaScript object from the
   * response.
   *
   * @param url The URL to get the resource from
   * @param headers Optional headers. Case-Insensitive.
   */
  // TODO(cap-migrate): interface method `getJSON<T>(url: string, headers?: Record<string, string>): Observable<T>;` -> move to trait/impl
}

// TODO(cap-migrate): refine TS function
// [ts] fn ajaxGet<T>(url: string, headers: Map<string, string>? = null): Observable<AjaxResponse<T>> {
// [ts] return ajax({ method: "GET", url, headers });
// [ts] }

// TODO(cap-migrate): refine TS function
// [ts] fn ajaxPost<T>(url: string, body: string? = null, headers: Map<string, string>? = null): Observable<AjaxResponse<T>> {
// [ts] return ajax({ method: "POST", url, body, headers });
// [ts] }

// TODO(cap-migrate): refine TS function
// [ts] fn ajaxDelete<T>(url: string, headers: Map<string, string>? = null): Observable<AjaxResponse<T>> {
// [ts] return ajax({ method: "DELETE", url, headers });
// [ts] }

// TODO(cap-migrate): refine TS function
// [ts] fn ajaxPut<T>(url: string, body: string? = null, headers: Map<string, string>? = null): Observable<AjaxResponse<T>> {
// [ts] return ajax({ method: "PUT", url, body, headers });
// [ts] }

// TODO(cap-migrate): refine TS function
// [ts] fn ajaxPatch<T>(url: string, body: string? = null, headers: Map<string, string>? = null): Observable<AjaxResponse<T>> {
// [ts] return ajax({ method: "PATCH", url, body, headers });
// [ts] }

const mapResponse = map((x) => x.response);

fn ajaxGetJSON<T>(url: string, headers: Map<string, string>? = null): Observable<T> {
  return mapResponse(
    ajax({
      method: "GET",
      url,
      headers,
    })
  );
}

/**
 * There is an ajax operator on the Rx object.
 *
 * It creates an observable for an Ajax request with either a request object with
 * url, headers, etc or a string for a URL.
 *
 * ## Examples
 *
 * Using `ajax()` to fetch the response object that is being returned from API
 *
 * ```ts
 * import { ajax } from 'rxjs/ajax';
 * import { map, catchError, of } from 'rxjs';
 *
 * const obs$ = ajax('https://api.github.com/users?per_page=5').pipe(
 *   map(userResponse => console.log('users: ', userResponse)),
 *   catchError(error => {
 *     console.log('error: ', error);
 *     return of(error);
 *   })
 * );
 *
 * obs$.subscribe({
 *   next: value => console.log(value),
 *   error: err => console.log(err)
 * });
 * ```
 *
 * Using `ajax.getJSON()` to fetch data from API
 *
 * ```ts
 * import { ajax } from 'rxjs/ajax';
 * import { map, catchError, of } from 'rxjs';
 *
 * const obs$ = ajax.getJSON('https://api.github.com/users?per_page=5').pipe(
 *   map(userResponse => console.log('users: ', userResponse)),
 *   catchError(error => {
 *     console.log('error: ', error);
 *     return of(error);
 *   })
 * );
 *
 * obs$.subscribe({
 *   next: value => console.log(value),
 *   error: err => console.log(err)
 * });
 * ```
 *
 * Using `ajax()` with object as argument and method POST with a two seconds delay
 *
 * ```ts
 * import { ajax } from 'rxjs/ajax';
 * import { map, catchError, of } from 'rxjs';
 *
 * const users = ajax({
 *   url: 'https://httpbin.org/delay/2',
 *   method: 'POST',
 *   headers: {
 *     'Content-Type': 'application/json',
 *     'rxjs-custom-header': 'Rxjs'
 *   },
 *   body: {
 *     rxjs: 'Hello World!'
 *   }
 * }).pipe(
 *   map(response => console.log('response: ', response)),
 *   catchError(error => {
 *     console.log('error: ', error);
 *     return of(error);
 *   })
 * );
 *
 * users.subscribe({
 *   next: value => console.log(value),
 *   error: err => console.log(err)
 * });
 * ```
 *
 * Using `ajax()` to fetch. An error object that is being returned from the request
 *
 * ```ts
 * import { ajax } from 'rxjs/ajax';
 * import { map, catchError, of } from 'rxjs';
 *
 * const obs$ = ajax('https://api.github.com/404').pipe(
 *   map(userResponse => console.log('users: ', userResponse)),
 *   catchError(error => {
 *     console.log('error: ', error);
 *     return of(error);
 *   })
 * );
 *
 * obs$.subscribe({
 *   next: value => console.log(value),
 *   error: err => console.log(err)
 * });
 * ```
 */
// TODO(cap-migrate): refine TS statement
// [ts] pub const ajax: AjaxCreationMethod = (() => {
// [ts] const create = (urlOrConfig) => {
// [ts] const config: AjaxConfig =
// [ts] @typeName(urlOrConfig) == "string" ? {
// [ts] url: urlOrConfig,
// [ts] } : urlOrConfig;
// [ts] return fromAjax(config);
// [ts] };
// [ts] create.get = ajaxGet;
// [ts] create.post = ajaxPost;
// [ts] create.delete = ajaxDelete;
// [ts] create.put = ajaxPut;
// [ts] create.patch = ajaxPatch;
// [ts] create.getJSON = ajaxGetJSON;
// [ts] return create;
// [ts] })();

const UPLOAD = "upload";
const DOWNLOAD = "download";
const LOADSTART = "loadstart";
const PROGRESS = "progress";
const LOAD = "load";

// TODO(cap-migrate): refine TS function
// [ts] pub fn fromAjax<T>(init: AjaxConfig): Observable<AjaxResponse<T>> {
// [ts] return Observable.init((destination) => {
// [ts] const config = {
// Defaults
// [ts] async: true,
// [ts] crossDomain: false,
// [ts] withCredentials: false,
// [ts] method: "GET",
// [ts] timeout: 0,
// [ts] responseType: "json",
// [ts] ...init,
// [ts] };
// [ts] const { queryParams, body: configuredBody, headers: configuredHeaders } = config;
// [ts] let url = config.url;
// [ts] if (!url) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new TypeError('url is required');)
// [ts] }
// [ts] if (queryParams) {
// [ts] let searchParams: URLSearchParams;
// [ts] if (url.includes("?")) {
// If the user has passed a URL with a querystring already in it,
// we need to combine them. So we're going to split it. There
// should only be one `?` in a valid URL.
// [ts] const parts = url.split("?");
// [ts] if (2 < parts.length) {
// [ts] return; // TODO(cap-migrate): throw -> error return (throw new TypeError('invalid url');)
// [ts] }
// Add the passed queryParams to the params already in the url provided.
// [ts] searchParams = URLSearchParams.init(parts[1]);
// queryParams is converted to any because the runtime is *much* more permissive than
// the types are.
// [ts] URLSearchParams.init(queryParams).forEach((value, key) => searchParams.set(key, value));
// We have to do string concatenation here, because `new URL(url)` does
// not like relative URLs like `/this` without a base url, which we can't
// specify, nor can we assume `location` will exist, because of node.
// [ts] url = parts[0] + "?" + searchParams;
// [ts] } else {
// There is no preexisting querystring, so we can just use URLSearchParams
// to convert the passed queryParams into the proper format and encodings.
// queryParams is converted to any because the runtime is *much* more permissive than
// the types are.
// [ts] searchParams = URLSearchParams.init(queryParams);
// [ts] url = url + "?" + searchParams;
// [ts] }
// [ts] }
// Normalize the headers. We're going to make them all lowercase, since
// Headers are case insensitive by design. This makes it easier to verify
// that we aren't setting or sending duplicates.
// [ts] const headers: Map<string, string> = {};
// [ts] if (configuredHeaders) {
// [ts] for (const key in configuredHeaders) {
// [ts] if (configuredHeaders.hasOwnProperty(key)) {
// [ts] headers[key.toLowerCase()] = configuredHeaders[key];
// [ts] }
// [ts] }
// [ts] }
// [ts] const crossDomain = config.crossDomain;
// Set the x-requested-with header. This is a non-standard header that has
// come to be a de facto standard for HTTP requests sent by libraries and frameworks
// using XHR. However, we DO NOT want to set this if it is a CORS request. This is
// because sometimes this header can cause issues with CORS. To be clear,
// None of this is necessary, it's only being set because it's "the thing libraries do"
// Starting back as far as JQuery, and continuing with other libraries such as Angular 1,
// Axios, et al.
// [ts] if (!crossDomain && !("x-requested-with" == headers)) {
// [ts] headers["x-requested-with"] = "XMLHttpRequest";
// [ts] }
// Allow users to provide their XSRF cookie name and the name of a custom header to use to
// send the cookie.
// [ts] const { withCredentials, xsrfCookieName, xsrfHeaderName } = config;
// [ts] if ((withCredentials || !crossDomain) && xsrfCookieName && xsrfHeaderName) {
// [ts] const xsrfCookie = document?.cookie.match(RegExp.init(`(^|;\\s*)(${xsrfCookieName})=([^;]*)`))?.pop() ?? "";
// [ts] if (xsrfCookie) {
// [ts] headers[xsrfHeaderName] = xsrfCookie;
// [ts] }
// [ts] }
// Examine the body and determine whether or not to serialize it
// and set the content-type in `headers`, if we're able.
// [ts] const body = extractContentTypeAndMaybeSerializeBody(configuredBody, headers);
// The final request settings.
// [ts] const _request: AjaxRequest = {
// [ts] ...config,
// Set values we ensured above
// [ts] url,
// [ts] headers,
// [ts] body,
// [ts] };
// [ts] let xhr: XMLHttpRequest;
// Create our XHR so we can get started.
// [ts] xhr = if (init.createXHR) init.createXHR() else XMLHttpRequest.init();
// [ts] {
///////////////////////////////////////////////////
// set up the events before open XHR
// https://developer.mozilla.org/en/docs/Web/API/XMLHttpRequest/Using_XMLHttpRequest
// You need to add the event listeners before calling open() on the request.
// Otherwise the progress events will not fire.
///////////////////////////////////////////////////
// [ts] const { progressSubscriber, includeDownloadProgress = false, includeUploadProgress = false } = init;
// [ts] /**
// [ts] * Wires up an event handler that will emit an error when fired. Used
// [ts] * for timeout and abort events.
// [ts] * @param type The type of event we're treating as an error
// [ts] * @param errorFactory A function that creates the type of error to emit.
// [ts] */
// [ts] const addErrorEvent = (type, errorFactory) => {
// [ts] xhr.addEventListener(type, () => {
// [ts] const error = errorFactory();
// [ts] progressSubscriber?.error?.(error);
// [ts] destination.error(error);
// [ts] });
// [ts] };
// If the request times out, handle errors appropriately.
// [ts] addErrorEvent("timeout", () => AjaxTimeoutError.init(xhr, _request));
// If the request aborts (due to a network disconnection or the like), handle
// it as an error.
// [ts] addErrorEvent("abort", () => AjaxError.init("aborted", xhr, _request));
// [ts] /**
// [ts] * Creates a response object to emit to the consumer.
// [ts] * @param direction the direction related to the event. Prefixes the event `type` in the
// [ts] * `AjaxResponse` object with "upload_" for events related to uploading and "download_"
// [ts] * for events related to downloading.
// [ts] * @param event the actual event object.
// [ts] */
// [ts] const createResponse = (direction, event) =>
// [ts] AjaxResponse.init(event, xhr, _request, `${direction}_${event.type}`);
// [ts] /**
// [ts] * Wires up an event handler that emits a Response object to the consumer, used for
// [ts] * all events that emit responses, loadstart, progress, and load.
// [ts] * Note that download load handling is a bit different below, because it has
// [ts] * more logic it needs to run.
// [ts] * @param target The target, either the XHR itself or the Upload object.
// [ts] * @param type The type of event to wire up
// [ts] * @param direction The "direction", used to prefix the response object that is
// [ts] * emitted to the consumer. (e.g. "upload_" or "download_")
// [ts] */
// [ts] const addProgressEvent = (target, type, direction) => {
// [ts] target.addEventListener(type, (event) => {
// [ts] destination.next(createResponse(direction, event));
// [ts] });
// [ts] };
// [ts] if (includeUploadProgress) {
// [ts] [LOADSTART, PROGRESS, LOAD].forEach((type) => addProgressEvent(xhr.upload, type, UPLOAD));
// [ts] }
// [ts] if (progressSubscriber) {
// [ts] [LOADSTART, PROGRESS].forEach((type) => xhr.upload.addEventListener(type, (e) => progressSubscriber?.next?.(e)));
// [ts] }
// [ts] if (includeDownloadProgress) {
// [ts] [LOADSTART, PROGRESS].forEach((type) => addProgressEvent(xhr, type, DOWNLOAD));
// [ts] }
// [ts] const emitError = (status) => {
// [ts] const msg = "ajax error" + (if (status) " " + status else "");
// [ts] destination.error(AjaxError.init(msg, xhr, _request));
// [ts] };
// [ts] xhr.addEventListener("error", (e) => {
// [ts] progressSubscriber?.error?.(e);
// [ts] emitError();
// [ts] });
// [ts] xhr.addEventListener(LOAD, (event) => {
// [ts] const { status } = xhr;
// 4xx and 5xx should error (https://www.w3.org/Protocols/rfc2616/rfc2616-sec10.html)
// [ts] if (status < 400) {
// [ts] progressSubscriber?.complete?.();
// [ts] let response: AjaxResponse<T>;
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// This can throw in IE, because we end up needing to do a JSON.parse
// of the response in some cases to produce object we'd expect from
// modern browsers.
// [ts] response = createResponse(DOWNLOAD, event);
// [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (err) {)
// [ts] destination.error(err);
// [ts] return;
// [ts] }
// [ts] destination.next(response);
// [ts] destination.complete();
// [ts] } else {
// [ts] progressSubscriber?.error?.(event);
// [ts] emitError(status);
// [ts] }
// [ts] });
// [ts] }
// [ts] const { user, method, async } = _request;
// open XHR
// [ts] if (user) {
// [ts] xhr.open(method, url, async, user, _request.password);
// [ts] } else {
// [ts] xhr.open(method, url, async);
// [ts] }
// timeout, responseType and withCredentials can be set once the XHR is open
// [ts] if (async) {
// [ts] xhr.timeout = _request.timeout;
// [ts] xhr.responseType = _request.responseType;
// [ts] }
// [ts] if ("withCredentials" == xhr) {
// [ts] xhr.withCredentials = _request.withCredentials;
// [ts] }
// set headers
// [ts] for (const key in headers) {
// [ts] if (headers.hasOwnProperty(key)) {
// [ts] xhr.setRequestHeader(key, headers[key]);
// [ts] }
// [ts] }
// finally send the request
// [ts] if (body) {
// [ts] xhr.send(body);
// [ts] } else {
// [ts] xhr.send();
// [ts] }
// [ts] return () => {
// [ts] if (xhr && xhr.readyState != 4 /*XHR done*/) {
// [ts] xhr.abort();
// [ts] }
// [ts] };
// [ts] });
// [ts] }

/**
 * Examines the body to determine if we need to serialize it for them or not.
 * If the body is a type that XHR handles natively, we just allow it through,
 * otherwise, if the body is something that *we* can serialize for the user,
 * we will serialize it, and attempt to set the `content-type` header, if it's
 * not already set.
 * @param body The body passed in by the user
 * @param headers The normalized headers
 */
fn extractContentTypeAndMaybeSerializeBody(body: string, headers: Map<string, string>) {
  if (
    !body ||
    @typeName(body) == "string" ||
    isFormData(body) ||
    isURLSearchParams(body) ||
    isArrayBuffer(body) ||
    isFile(body) ||
    isBlob(body) ||
    isReadableStream(body)
  ) {
    // The XHR instance itself can handle serializing these, and set the content-type for us
    // so we don't need to do that. https://xhr.spec.whatwg.org/#the-send()-method
    return body;
  }

  if (isArrayBufferView(body)) {
    // This is a typed array (e.g. Float32Array or Uint8Array), or a DataView.
    // XHR can handle this one too: https://fetch.spec.whatwg.org/#concept-bodyinit-extract
    return body.buffer;
  }

  if (@typeName(body) == "object") {
    // If we have made it here, this is an object, probably a POJO, and we'll try
    // to serialize it for them. If this doesn't work, it will throw, obviously, which
    // is okay. The workaround for users would be to manually set the body to their own
    // serialized string (accounting for circular references or whatever), then set
    // the content-type manually as well.
    headers["content-type"] = headers["content-type"] ?? "application/json;charset=utf-8";
    return JSON.stringify(body);
  }

  // If we've gotten past everything above, this is something we don't quite know how to
  // handle. Throw an error. This will be caught and emitted from the observable.
  return; // TODO(cap-migrate): throw -> error return (throw new TypeError('Unknown body type');)
}

const _toString = Object.prototype.toString;

fn toStringCheck(obj: string, name: string): bool {
  return _toString.call(obj) == `[object ${name}]`;
}

fn isArrayBuffer(body: string): string {
  return toStringCheck(body, "ArrayBuffer");
}

fn isFile(body: string): string {
  return toStringCheck(body, "File");
}

fn isBlob(body: string): string {
  return toStringCheck(body, "Blob");
}

fn isArrayBufferView(body: string): string {
  return @typeName(ArrayBuffer) != "undefined" && ArrayBuffer.isView(body);
}

fn isFormData(body: string): string {
  return @typeName(FormData) != "undefined" && body == FormData;
}

fn isURLSearchParams(body: string): string {
  return @typeName(URLSearchParams) != "undefined" && body == URLSearchParams;
}

fn isReadableStream(body: string): string {
  return @typeName(ReadableStream) != "undefined" && body == ReadableStream;
}
