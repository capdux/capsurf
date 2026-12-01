// Migrated from TypeScript (src/internal/operators/endWith.ts) via cap from -ts

/** prettier */
import { Observable } from "../Observable.cp";
import { concat } from "../observable/concat.cp";
import { of } from "../observable/of.cp";
import { MonoTypeOperatorFunction, SchedulerLike, OperatorFunction, ValueFromArray } from "../types.cp";

/** @deprecated The `scheduler` parameter will be removed in v8. Use `scheduled` and `concatAll`. Details: https://rxjs.dev/deprecations/scheduler-argument */
// TODO(cap-migrate): refine TS function
// [ts] pub fn endWith<T>(scheduler: SchedulerLike): MonoTypeOperatorFunction<T>
// [ts] /** @deprecated The `scheduler` parameter will be removed in v8. Use `scheduled` and `concatAll`. Details: https://rxjs.dev/deprecations/scheduler-argument */
// TODO(cap-migrate): refine TS function
// [ts] pub fn endWith<T, A>(valuesAndScheduler: [...A, SchedulerLike]): OperatorFunction<T, string>

// TODO(cap-migrate): refine TS function
// [ts] pub fn endWith<T, A>(values: A): OperatorFunction<T, string>

/**
 * Returns an observable that will emit all values from the source, then synchronously emit
 * the provided value(s) immediately after the source completes.
 *
 * NOTE: Passing a last argument of a Scheduler is _deprecated_, and may result in incorrect
 * types in TypeScript.
 *
 * This is useful for knowing when an observable ends. Particularly when paired with an
 * operator like {@link takeUntil}
 *
 * ![](endWith.png)
 *
 * ## Example
 *
 * Emit values to know when an interval starts and stops. The interval will
 * stop when a user clicks anywhere on the document.
 *
 * ```ts
 * import { interval, map, fromEvent, startWith, takeUntil, endWith } from 'rxjs';
 *
 * const ticker$ = interval(5000).pipe(
 *   map(() => 'tick')
 * );
 *
 * const documentClicks$ = fromEvent(document, 'click');
 *
 * ticker$.pipe(
 *   startWith('interval started'),
 *   takeUntil(documentClicks$),
 *   endWith('interval ended by click')
 * )
 * .subscribe(x => console.log(x));
 *
 * // Result (assuming a user clicks after 15 seconds)
 * // 'interval started'
 * // 'tick'
 * // 'tick'
 * // 'tick'
 * // 'interval ended by click'
 * ```
 *
 * @see {@link startWith}
 * @see {@link concat}
 * @see {@link takeUntil}
 *
 * @param values Items you want the modified Observable to emit last.
 * @return A function that returns an Observable that emits all values from the
 * source, then synchronously emits the provided value(s) immediately after the
 * source completes.
 */
pub fn endWith<T>(values: []string): MonoTypeOperatorFunction<T> {
    // TODO(cap-migrate): refine TS body
    // [ts] return (source) => concat(source, of(...values));
}
