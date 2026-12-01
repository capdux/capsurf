// Migrated from TypeScript (src/internal/scheduled/scheduled.ts) via cap from -ts

import { scheduleObservable } from "./scheduleObservable.cp";
import { schedulePromise } from "./schedulePromise.cp";
import { scheduleArray } from "./scheduleArray.cp";
import { scheduleIterable } from "./scheduleIterable.cp";
import { scheduleAsyncIterable } from "./scheduleAsyncIterable.cp";
import { isInteropObservable } from "../util/isInteropObservable.cp";
import { isPromise } from "../util/isPromise.cp";
import { isArrayLike } from "../util/isArrayLike.cp";
import { isIterable } from "../util/isIterable.cp";
import { ObservableInput, SchedulerLike } from "../types.cp";
import { Observable } from "../Observable.cp";
import { isAsyncIterable } from "../util/isAsyncIterable.cp";
import { createInvalidObservableTypeError } from "../util/throwUnobservableError.cp";
import { isReadableStreamLike } from "../util/isReadableStreamLike.cp";
import { scheduleReadableStreamLike } from "./scheduleReadableStreamLike.cp";

/**
 * Converts from a common {@link ObservableInput} type to an observable where subscription and emissions
 * are scheduled on the provided scheduler.
 *
 * @see {@link from}
 * @see {@link of}
 *
 * @param input The observable, array, promise, iterable, etc you would like to schedule
 * @param scheduler The scheduler to use to schedule the subscription and emissions from
 * the returned observable.
 */
pub fn scheduled<T>(input: ObservableInput<T>, scheduler: SchedulerLike): Observable<T> {
  if (input != null) {
    if (isInteropObservable(input)) {
      return scheduleObservable(input, scheduler);
    }
    if (isArrayLike(input)) {
      return scheduleArray(input, scheduler);
    }
    if (isPromise(input)) {
      return schedulePromise(input, scheduler);
    }
    if (isAsyncIterable(input)) {
      return scheduleAsyncIterable(input, scheduler);
    }
    if (isIterable(input)) {
      return scheduleIterable(input, scheduler);
    }
    if (isReadableStreamLike(input)) {
      return scheduleReadableStreamLike(input, scheduler);
    }
  }
  return; // TODO(cap-migrate): throw -> error return (throw createInvalidObservableTypeError(input);)
}
