// Migrated from TypeScript (src/internal/ajax/types.ts) via cap from -ts

import { PartialObserver } from "../types.cp";

/**
 * Valid Ajax direction types. Prefixes the event `type` in the
 * {@link AjaxResponse} object with "upload_" for events related
 * to uploading and "download_" for events related to downloading.
 */
pub type AjaxDirection = string;

pub type ProgressEventType = string; // TODO(cap-migrate): complex TS conditional/mapped type

pub type AjaxResponseType = string; // TODO(cap-migrate): complex TS conditional/mapped type

/**
 * The object containing values RxJS used to make the HTTP request.
 *
 * This is provided in {@link AjaxError} instances as the `request`
 * object.
 */
pub struct AjaxRequest {

  // TODO(cap-migrate): refine TS struct entry
  // [ts] /**
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * The URL requested.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] */
  url: string = "";

  // TODO(cap-migrate): refine TS struct entry
  // [ts] /**
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * The body to send over the HTTP request.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] */
  body: string? = null;

  // TODO(cap-migrate): refine TS struct entry
  // [ts] /**
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * The HTTP method used to make the HTTP request.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] */
  method: string = "";

  // TODO(cap-migrate): refine TS struct entry
  // [ts] /**
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * Whether or not the request was made asynchronously.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] */
  // TODO(cap-migrate): refine TS struct entry
  // [ts] async: bool = false;

  // TODO(cap-migrate): refine TS struct entry
  // [ts] /**
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * The headers sent over the HTTP request.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] */
  headers: Map<string, string>;

  // TODO(cap-migrate): refine TS struct entry
  // [ts] /**
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * The timeout value used for the HTTP request.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * Note: this is only honored if the request is asynchronous (`async` is `true`).
   // TODO(cap-migrate): refine TS struct entry
   // [ts] */
  timeout: f64 = 0.0;

  // TODO(cap-migrate): refine TS struct entry
  // [ts] /**
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * The user credentials user name sent with the HTTP request.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] */
  user: string? = null;

  // TODO(cap-migrate): refine TS struct entry
  // [ts] /**
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * The user credentials password sent with the HTTP request.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] */
  password: string? = null;

  // TODO(cap-migrate): refine TS struct entry
  // [ts] /**
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * Whether or not the request was a CORS request.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] */
  crossDomain: bool = false;

  // TODO(cap-migrate): refine TS struct entry
  // [ts] /**
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * Whether or not a CORS request was sent with credentials.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * If `false`, will also ignore cookies in the CORS response.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] */
  withCredentials: bool = false;

  // TODO(cap-migrate): refine TS struct entry
  // [ts] /**
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * The [`responseType`](https://developer.mozilla.org/en-US/docs/Web/API/XMLHttpRequest/responseType) set before sending the request.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] */
  responseType: XMLHttpRequestResponseType;
}

/**
 * Configuration for the {@link ajax} creation function.
 */
pub struct AjaxConfig {

  /** The address of the resource to request via HTTP. */
  url: string = "";

  // TODO(cap-migrate): refine TS struct entry
  // [ts] /**
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * The body of the HTTP request to send.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] *
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * This is serialized, by default, based off of the value of the `"content-type"` header.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * For example, if the `"content-type"` is `"application/json"`, the body will be serialized
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * as JSON. If the `"content-type"` is `"application/x-www-form-urlencoded"`, whatever object passed
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * to the body will be serialized as URL, using key-value pairs based off of the keys and values of the object.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * In all other cases, the body will be passed directly.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] */
  body: string? = null;

  // TODO(cap-migrate): refine TS struct entry
  // [ts] /**
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * Whether or not to send the request asynchronously. Defaults to `true`.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * If set to `false`, this will block the thread until the AJAX request responds.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] */
  // TODO(cap-migrate): refine TS struct entry
  // [ts] async: bool? = null;

  // TODO(cap-migrate): refine TS struct entry
  // [ts] /**
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * The HTTP Method to use for the request. Defaults to "GET".
   // TODO(cap-migrate): refine TS struct entry
   // [ts] */
  method: string? = null;

  // TODO(cap-migrate): refine TS struct entry
  // [ts] /**
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * The HTTP headers to apply.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] *
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * Note that, by default, RxJS will add the following headers under certain conditions:
   // TODO(cap-migrate): refine TS struct entry
   // [ts] *
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * 1. If the `"content-type"` header is **NOT** set, and the `body` is [`FormData`](https://developer.mozilla.org/en-US/docs/Web/API/FormData),
   // TODO(cap-migrate): refine TS struct entry
   // [ts] *    a `"content-type"` of `"application/x-www-form-urlencoded; charset=UTF-8"` will be set automatically.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * 2. If the `"x-requested-with"` header is **NOT** set, and the `crossDomain` configuration property is **NOT** explicitly set to `true`,
   // TODO(cap-migrate): refine TS struct entry
   // [ts] *    (meaning it is not a CORS request), a `"x-requested-with"` header with a value of `"XMLHttpRequest"` will be set automatically.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] *    This header is generally meaningless, and is set by libraries and frameworks using `XMLHttpRequest` to make HTTP requests.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] */
  headers: Map<string, string>? = null;

  // TODO(cap-migrate): refine TS struct entry
  // [ts] /**
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * The time to wait before causing the underlying XMLHttpRequest to timeout. This is only honored if the
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * `async` configuration setting is unset or set to `true`. Defaults to `0`, which is idiomatic for "never timeout".
   // TODO(cap-migrate): refine TS struct entry
   // [ts] */
  timeout: f64? = null;

  /** The user credentials user name to send with the HTTP request */
  user: string? = null;

  /** The user credentials password to send with the HTTP request*/
  password: string? = null;

  // TODO(cap-migrate): refine TS struct entry
  // [ts] /**
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * Whether or not to send the HTTP request as a CORS request.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * Defaults to `false`.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] *
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * @deprecated Will be removed in version 8. Cross domain requests and what creates a cross
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * domain request, are dictated by the browser, and a boolean that forces it to be cross domain
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * does not make sense. If you need to force cross domain, make sure you're making a secure request,
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * then add a custom header to the request or use `withCredentials`. For more information on what
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * triggers a cross domain request, see the [MDN documentation](https://developer.mozilla.org/en-US/docs/Web/HTTP/Access_control_CORS#Requests_with_credentials).
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * In particular, the section on [Simple Requests](https://developer.mozilla.org/en-US/docs/Web/HTTP/CORS#Simple_requests) is useful
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * for understanding when CORS will not be used.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] */
  crossDomain: bool? = null;

  // TODO(cap-migrate): refine TS struct entry
  // [ts] /**
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * To send user credentials in a CORS request, set to `true`. To exclude user credentials from
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * a CORS request, _OR_ when cookies are to be ignored by the CORS response, set to `false`.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] *
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * Defaults to `false`.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] */
  withCredentials: bool? = null;

  // TODO(cap-migrate): refine TS struct entry
  // [ts] /**
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * The name of your site's XSRF cookie.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] */
  xsrfCookieName: string? = null;

  // TODO(cap-migrate): refine TS struct entry
  // [ts] /**
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * The name of a custom header that you can use to send your XSRF cookie.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] */
  xsrfHeaderName: string? = null;

  // TODO(cap-migrate): refine TS struct entry
  // [ts] /**
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * Can be set to change the response type.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * Valid values are `"arraybuffer"`, `"blob"`, `"document"`, `"json"`, and `"text"`.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * Note that the type of `"document"` (such as an XML document) is ignored if the global context is
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * not `Window`.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] *
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * Defaults to `"json"`.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] */
  responseType: XMLHttpRequestResponseType? = null;

  // TODO(cap-migrate): refine TS struct entry
  // [ts] /**
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * An optional factory used to create the XMLHttpRequest object used to make the AJAX request.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * This is useful in environments that lack `XMLHttpRequest`, or in situations where you
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * wish to override the default `XMLHttpRequest` for some reason.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] *
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * If not provided, the `XMLHttpRequest` in global scope will be used.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] *
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * NOTE: This AJAX implementation relies on the built-in serialization and setting
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * of Content-Type headers that is provided by standards-compliant XMLHttpRequest implementations,
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * be sure any implementation you use meets that standard.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] */
  createXHR: string? = null;

  // TODO(cap-migrate): refine TS struct entry
  // [ts] /**
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * An observer for watching the upload progress of an HTTP request. Will
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * emit progress events, and completes on the final upload load event, will error for
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * any XHR error or timeout.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] *
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * This will **not** error for errored status codes. Rather, it will always _complete_ when
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * the HTTP response comes back.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] *
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * @deprecated If you're looking for progress events, use {@link includeDownloadProgress} and
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * {@link includeUploadProgress} instead. Will be removed in v8.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] */
  progressSubscriber: PartialObserver<ProgressEvent>? = null;

  // TODO(cap-migrate): refine TS struct entry
  // [ts] /**
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * If `true`, will emit all download progress and load complete events as {@link AjaxResponse}
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * from the observable. The final download event will also be emitted as a {@link AjaxResponse}.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] *
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * If both this and {@link includeUploadProgress} are `false`, then only the {@link AjaxResponse} will
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * be emitted from the resulting observable.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] */
  includeDownloadProgress: bool? = null;

  // TODO(cap-migrate): refine TS struct entry
  // [ts] /**
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * If `true`, will emit all upload progress and load complete events as {@link AjaxResponse}
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * from the observable. The final download event will also be emitted as a {@link AjaxResponse}.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] *
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * If both this and {@link includeDownloadProgress} are `false`, then only the {@link AjaxResponse} will
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * be emitted from the resulting observable.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] */
  includeUploadProgress: bool? = null;

  // TODO(cap-migrate): refine TS struct entry
  // [ts] /**
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * Query string parameters to add to the URL in the request.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * <em>This will require a polyfill for `URL` and `URLSearchParams` in Internet Explorer!</em>
   // TODO(cap-migrate): refine TS struct entry
   // [ts] *
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * Accepts either a query string, a `URLSearchParams` object, a dictionary of key/value pairs, or an
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * array of key/value entry tuples. (Essentially, it takes anything that `new URLSearchParams` would normally take).
   // TODO(cap-migrate): refine TS struct entry
   // [ts] *
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * If, for some reason you have a query string in the `url` argument, this will append to the query string in the url,
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * but it will also overwrite the value of any keys that are an exact match. In other words, a url of `/test?a=1&b=2`,
   // TODO(cap-migrate): refine TS struct entry
   // [ts] * with queryParams of `{ b: 5, c: 6 }` will result in a url of roughly `/test?a=1&b=5&c=6`.
   // TODO(cap-migrate): refine TS struct entry
   // [ts] */
  queryParams: string? = null;
    // [ts-iface] | string
    // [ts-iface] | URLSearchParams
    // [ts-iface] | Record<string, string | number | boolean | string[] | number[] | boolean[]>
    // [ts-iface] | [string, string | number | boolean | string[] | number[] | boolean[]][];
}
