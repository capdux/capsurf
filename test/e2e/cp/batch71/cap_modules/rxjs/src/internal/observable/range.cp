// Migrated from TypeScript (src/internal/observable/range.ts) via cap from -ts

import { SchedulerLike } from "../types.cp";
import { Observable } from "../Observable.cp";
import { EMPTY } from "./empty.cp";

// TODO(cap-migrate): refine TS function
// [ts] pub fn range(start: f64, count: f64? = null): Observable<f64>

/**
 * @deprecated The `scheduler` parameter will be removed in v8. Use `range(start, count).pipe(observeOn(scheduler))` instead. Details: Details: https://rxjs.dev/deprecations/scheduler-argument
 */
// TODO(cap-migrate): refine TS function
// [ts] pub fn range(start: f64, count: f64?, scheduler: SchedulerLike): Observable<f64>

/**
 * Creates an Observable that emits a sequence of numbers within a specified
 * range.
 *
 * <span class="informal">Emits a sequence of numbers in a range.</span>
 *
 * ![](range.png)
 *
 * `range` operator emits a range of sequential integers, in order, where you
 * select the `start` of the range and its `length`. By default, uses no
 * {@link SchedulerLike} and just delivers the notifications synchronously, but may use
 * an optional {@link SchedulerLike} to regulate those deliveries.
 *
 * ## Example
 *
 * Produce a range of numbers
 *
 * ```ts
 * import { range } from 'rxjs';
 *
 * const numbers = range(1, 3);
 *
 * numbers.subscribe({
 *   next: value => console.log(value),
 *   complete: () => console.log('Complete!')
 * });
 *
 * // Logs:
 * // 1
 * // 2
 * // 3
 * // 'Complete!'
 * ```
 *
 * @see {@link timer}
 * @see {@link interval}
 *
 * @param start The value of the first integer in the sequence.
 * @param count The number of sequential integers to generate.
 * @param scheduler A {@link SchedulerLike} to use for scheduling the emissions
 * of the notifications.
 * @return An Observable of numbers that emits a finite range of sequential integers.
 */
pub fn range(start: f64, count: f64? = null, scheduler: SchedulerLike? = null): Observable<f64> {
    // TODO(cap-migrate): refine TS body
    // [ts] if (count == null) {
    // If one argument was passed, it's the count, not the start.
    // [ts] count = start;
    // [ts] start = 0;
    // [ts] }
    // [ts] if (count <= 0) {
    // No count? We're going nowhere. Return EMPTY.
    // [ts] return EMPTY;
    // [ts] }
    // Where the range should stop.
    // [ts] const end = count + start;
    // [ts] return Observable.init(
    // [ts] scheduler ? // The deprecated scheduled path.
    // [ts] (subscriber) => {
    // [ts] let n = start;
    // [ts] return scheduler.schedule(() => {
    // [ts] if (n < end) {
    // [ts] subscriber.next(n++);
    // [ts] _.schedule();
    // [ts] } else {
    // [ts] subscriber.complete();
    // [ts] }
    // [ts] });
    // [ts] } : // Standard synchronous range.
    // [ts] (subscriber) => {
    // [ts] let n = start;
    // [ts] while (n < end && !subscriber.closed) {
    // [ts] subscriber.next(n++);
    // [ts] }
    // [ts] subscriber.complete();
    // [ts] }
    // [ts] );
}
