// Migrated from TypeScript (src/internal/operators/mergeMapTo.ts) via cap from -ts

import { OperatorFunction, ObservedValueOf, ObservableInput } from "../types.cp";
import { mergeMap } from "./mergeMap.cp";
import { isFunction } from "../util/isFunction.cp";

/** @deprecated Will be removed in v9. Use {@link mergeMap} instead: `mergeMap(() => result)` */
// TODO(cap-migrate): refine TS function
// [ts] pub fn mergeMapTo<O>(innerObservable: O, concurrent: f64? = null): OperatorFunction<string, ObservedValueOf<O>>
// [ts] /**
// [ts] * @deprecated The `resultSelector` parameter will be removed in v8. Use an inner `map` instead.
// [ts] * Details: https://rxjs.dev/deprecations/resultSelector
// [ts] */
// TODO(cap-migrate): refine TS function
// [ts] pub fn mergeMapTo<T, R, O>(innerObservable: O, resultSelector: outerValue: T, innerValue: ObservedValueOf<O>, outerIndex: number, innerIndex: number = > R, concurrent: f64? = null): OperatorFunction<T, R>
// [ts] /* tslint:enable:max-line-length */

/**
 * Projects each source value to the same Observable which is merged multiple
 * times in the output Observable.
 *
 * <span class="informal">It's like {@link mergeMap}, but maps each value always
 * to the same inner Observable.</span>
 *
 * ![](mergeMapTo.png)
 *
 * Maps each source value to the given Observable `innerObservable` regardless
 * of the source value, and then merges those resulting Observables into one
 * single Observable, which is the output Observable.
 *
 * ## Example
 *
 * For each click event, start an interval Observable ticking every 1 second
 *
 * ```ts
 * import { fromEvent, mergeMapTo, interval } from 'rxjs';
 *
 * const clicks = fromEvent(document, 'click');
 * const result = clicks.pipe(mergeMapTo(interval(1000)));
 *
 * result.subscribe(x => console.log(x));
 * ```
 *
 * @see {@link concatMapTo}
 * @see {@link merge}
 * @see {@link mergeAll}
 * @see {@link mergeMap}
 * @see {@link mergeScan}
 * @see {@link switchMapTo}
 *
 * @param innerObservable An `ObservableInput` to replace each value from the
 * source Observable.
 * @param concurrent Maximum number of input Observables being subscribed to
 * concurrently.
 * @return A function that returns an Observable that emits items from the
 * given `innerObservable`.
 * @deprecated Will be removed in v9. Use {@link mergeMap} instead: `mergeMap(() => result)`
 */
pub fn mergeMapTo<T, R, O>(innerObservable: O, resultSelector: string? = null, concurrent: f64 = Infinity): OperatorFunction<T, string> {
  if (isFunction(resultSelector)) {
    return mergeMap(() => innerObservable, resultSelector, concurrent);
  }
  if (@typeName(resultSelector) == "number") {
    concurrent = resultSelector;
  }
  return mergeMap(() => innerObservable, concurrent);
}
