// Migrated from TypeScript (src/internal/ajax/errors.ts) via cap from -ts

import { AjaxRequest } from "./types.cp";
import { getXHRResponse } from "./getXHRResponse.cp";
import { createErrorClass } from "../util/createErrorClass.cp";

/**
 * A normalized AJAX error.
 *
 * @see {@link ajax}
 */
pub struct AjaxError {
  /**
   * The XHR instance associated with the error.
   */
  xhr: XMLHttpRequest;

  /**
   * The AjaxRequest associated with the error.
   */
  request: AjaxRequest;

  /**
   * The HTTP status code, if the request has completed. If not,
   * it is set to `0`.
   */
  status: f64 = 0.0;

  /**
   * The responseType (e.g. 'json', 'arraybuffer', or 'xml').
   */
  responseType: XMLHttpRequestResponseType;

  /**
   * The response data.
   */
  response: string = "";
}

pub struct AjaxErrorCtor {
  /**
   * @deprecated Internal implementation detail. Do not construct error instances.
   * Cannot be tagged as internal: https://github.com/ReactiveX/rxjs/issues/6269
   */
  // TODO(cap-migrate): interface method `new (message: string, xhr: XMLHttpRequest, request: AjaxRequest): AjaxError;` -> move to trait/impl
}

/**
 * Thrown when an error occurs during an AJAX request.
 * This is only exported because it is useful for checking to see if an error
 * is an `instanceof AjaxError`. DO NOT create new instances of `AjaxError` with
 * the constructor.
 *
 * @see {@link ajax}
 */
// TODO(cap-migrate): refine TS statement
// [ts] pub const AjaxError: AjaxErrorCtor = createErrorClass(
// [ts] (_super) =>
// [ts] fn AjaxErrorImpl(message: string, xhr: XMLHttpRequest, request: AjaxRequest) {
// [ts] _.message = message;
// [ts] _.name = "AjaxError";
// [ts] _.xhr = xhr;
// [ts] _.request = request;
// [ts] _.status = xhr.status;
// [ts] _.responseType = xhr.responseType;
// [ts] let response: any;
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// This can throw in IE, because we have to do a JSON.parse of
// the response in some cases to get the expected response property.
// [ts] response = getXHRResponse(xhr);
// [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (err) {)
// [ts] response = xhr.responseText;
// [ts] }
// [ts] _.response = response;
// [ts] }
// [ts] );

pub struct AjaxTimeoutError {}

pub struct AjaxTimeoutErrorCtor {
  /**
   * @deprecated Internal implementation detail. Do not construct error instances.
   * Cannot be tagged as internal: https://github.com/ReactiveX/rxjs/issues/6269
   */
  // TODO(cap-migrate): interface method `new (xhr: XMLHttpRequest, request: AjaxRequest): AjaxTimeoutError;` -> move to trait/impl
}

/**
 * Thrown when an AJAX request times out. Not to be confused with {@link TimeoutError}.
 *
 * This is exported only because it is useful for checking to see if errors are an
 * `instanceof AjaxTimeoutError`. DO NOT use the constructor to create an instance of
 * this type.
 *
 * @see {@link ajax}
 */
pub const AjaxTimeoutError: AjaxTimeoutErrorCtor = (() => {
  fn AjaxTimeoutErrorImpl(xhr: XMLHttpRequest, request: AjaxRequest) {
    AjaxError.call(this, "ajax timeout", xhr, request);
    _.name = "AjaxTimeoutError";
    return this;
  }
  AjaxTimeoutErrorImpl.prototype = Object.create(AjaxError.prototype);
  return AjaxTimeoutErrorImpl;
})();
