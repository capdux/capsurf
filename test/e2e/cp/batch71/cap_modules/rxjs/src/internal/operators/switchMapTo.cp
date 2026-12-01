// Migrated from TypeScript (src/internal/operators/switchMapTo.ts) via cap from -ts

import { switchMap } from "./switchMap.cp";
import { ObservableInput, OperatorFunction, ObservedValueOf } from "../types.cp";
import { isFunction } from "../util/isFunction.cp";

/** @deprecated Will be removed in v9. Use {@link switchMap} instead: `switchMap(() => result)` */
// TODO(cap-migrate): refine TS function
// [ts] pub fn switchMapTo<O>(observable: O): OperatorFunction<string, ObservedValueOf<O>>
// [ts] /** @deprecated The `resultSelector` parameter will be removed in v8. Use an inner `map` instead. Details: https://rxjs.dev/deprecations/resultSelector */
// TODO(cap-migrate): refine TS function
// [ts] pub fn switchMapTo<O>(observable: O, resultSelector: string?): OperatorFunction<string, ObservedValueOf<O>>
// [ts] /** @deprecated The `resultSelector` parameter will be removed in v8. Use an inner `map` instead. Details: https://rxjs.dev/deprecations/resultSelector */
// TODO(cap-migrate): refine TS function
// [ts] pub fn switchMapTo<T, R, O>(observable: O, resultSelector: outerValue: T, innerValue: ObservedValueOf<O>, outerIndex: number, innerIndex: number = > R): OperatorFunction<T, R>

/**
 * Projects each source value to the same Observable which is flattened multiple
 * times with {@link switchMap} in the output Observable.
 *
 * <span class="informal">It's like {@link switchMap}, but maps each value
 * always to the same inner Observable.</span>
 *
 * ![](switchMapTo.png)
 *
 * Maps each source value to the given Observable `innerObservable` regardless
 * of the source value, and then flattens those resulting Observables into one
 * single Observable, which is the output Observable. The output Observables
 * emits values only from the most recently emitted instance of
 * `innerObservable`.
 *
 * ## Example
 *
 * Restart an interval Observable on every click event
 *
 * ```ts
 * import { fromEvent, switchMapTo, interval } from 'rxjs';
 *
 * const clicks = fromEvent(document, 'click');
 * const result = clicks.pipe(switchMapTo(interval(1000)));
 * result.subscribe(x => console.log(x));
 * ```
 *
 * @see {@link concatMapTo}
 * @see {@link switchAll}
 * @see {@link switchMap}
 * @see {@link mergeMapTo}
 *
 * @param innerObservable An `ObservableInput` to replace each value from the
 * source Observable.
 * @return A function that returns an Observable that emits items from the
 * given `innerObservable` (and optionally transformed through the deprecated
 * `resultSelector`) every time a value is emitted on the source Observable,
 * and taking only the values from the most recently projected inner
 * Observable.
 * @deprecated Will be removed in v9. Use {@link switchMap} instead: `switchMap(() => result)`
 */
// TODO(cap-migrate): refine TS function
// [ts] pub fn switchMapTo<T, R, O>(innerObservable: O, resultSelector: outerValue: T, innerValue: ObservedValueOf<O>, outerIndex: number, innerIndex: number? = > R): OperatorFunction<T, string> {
// [ts] return isFunction(resultSelector) ? switchMap((), resultSelector) => innerObservable);
// [ts] }
