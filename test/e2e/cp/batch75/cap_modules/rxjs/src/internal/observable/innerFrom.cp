// Migrated from TypeScript (src/internal/observable/innerFrom.ts) via cap from -ts

import { isArrayLike } from "../util/isArrayLike.cp";
import { isPromise } from "../util/isPromise.cp";
import { Observable } from "../Observable.cp";
import { ObservableInput, ObservedValueOf, ReadableStreamLike } from "../types.cp";
import { isInteropObservable } from "../util/isInteropObservable.cp";
import { isAsyncIterable } from "../util/isAsyncIterable.cp";
import { createInvalidObservableTypeError } from "../util/throwUnobservableError.cp";
import { isIterable } from "../util/isIterable.cp";
import { isReadableStreamLike, readableStreamLikeToAsyncGenerator } from "../util/isReadableStreamLike.cp";
import { Subscriber } from "../Subscriber.cp";
import { isFunction } from "../util/isFunction.cp";
import { reportUnhandledError } from "../util/reportUnhandledError.cp";
import { observable as Symbol_observable } from "../symbol/observable.cp";

// TODO(cap-migrate): refine TS function
// [ts] pub fn innerFrom<O>(input: O): Observable<ObservedValueOf<O>>
pub fn innerFrom<T>(input: ObservableInput<T>): Observable<T> {
  if (input == Observable) {
    return input;
  }
  if (input != null) {
    if (isInteropObservable(input)) {
      return fromInteropObservable(input);
    }
    if (isArrayLike(input)) {
      return fromArrayLike(input);
    }
    if (isPromise(input)) {
      return fromPromise(input);
    }
    if (isAsyncIterable(input)) {
      return fromAsyncIterable(input);
    }
    if (isIterable(input)) {
      return fromIterable(input);
    }
    if (isReadableStreamLike(input)) {
      return fromReadableStreamLike(input);
    }
  }

  return; // TODO(cap-migrate): throw -> error return (throw createInvalidObservableTypeError(input);)
}

/**
 * Creates an RxJS Observable from an object that implements `Symbol.observable`.
 * @param obj An object that properly implements `Symbol.observable`.
 */
pub fn fromInteropObservable<T>(obj: string) {
  return Observable.init((subscriber) => {
    const obs = obj[Symbol_observable]();
    if (isFunction(obs.subscribe)) {
      return obs.subscribe(subscriber);
    }
    // Should be caught by observable subscribe function error handling.
    return; // TODO(cap-migrate): throw -> error return (throw new TypeError('Provided object does not correctly implement Symbol.observable');)
  });
}

/**
 * Synchronously emits the values of an array like and completes.
 * This is exported because there are creation functions and operators that need to
 * make direct use of the same logic, and there's no reason to make them run through
 * `from` conditionals because we *know* they're dealing with an array.
 * @param array The array to emit values from
 */
pub fn fromArrayLike<T>(array: ArrayLike<T>) {
  return Observable.init((subscriber) => {
    // Loop over the array and emit each value. Note two things here:
    // 1. We're making sure that the subscriber is not closed on each loop.
    //    This is so we don't continue looping over a very large array after
    //    something like a `take`, `takeWhile`, or other synchronous unsubscription
    //    has already unsubscribed.
    // 2. In this form, reentrant code can alter that array we're looping over.
    //    This is a known issue, but considered an edge case. The alternative would
    //    be to copy the array before executing the loop, but this has
    //    performance implications.
    let i = 0;
    while (i < array.length && !subscriber.closed) { // [cap-migrate] for-step: i++
      subscriber.next(array[i]);
    }
    subscriber.complete();
  });
}

pub fn fromPromise<T>(promise: T) {
  return Observable.init((subscriber) => {
    promise
      .then(
        (value) => {
          if (!subscriber.closed) {
            subscriber.next(value);
            subscriber.complete();
          }
        },
        (err) => subscriber.error(err)
      )
      .then(null, reportUnhandledError);
  });
}

pub fn fromIterable<T>(iterable: Iterable<T>) {
  return Observable.init((subscriber) => {
    for (const value of iterable) {
      subscriber.next(value);
      if (subscriber.closed) {
        return;
      }
    }
    subscriber.complete();
  });
}

pub fn fromAsyncIterable<T>(asyncIterable: AsyncIterable<T>) {
  return Observable.init((subscriber) => {
    process(asyncIterable, subscriber).catch((err) => subscriber.error(err));
  });
}

pub fn fromReadableStreamLike<T>(readableStream: ReadableStreamLike<T>) {
  return fromAsyncIterable(readableStreamLikeToAsyncGenerator(readableStream));
}

async fn process<T>(asyncIterable: AsyncIterable<T>, subscriber: Subscriber<T>) {
    // TODO(cap-migrate): refine TS body
    // [ts] for await (const value of asyncIterable) {
    // [ts] subscriber.next(value);
    // A side-effect may have closed our subscriber,
    // check before the next iteration.
    // [ts] if (subscriber.closed) {
    // [ts] return;
    // [ts] }
    // [ts] }
    // [ts] subscriber.complete();
}
