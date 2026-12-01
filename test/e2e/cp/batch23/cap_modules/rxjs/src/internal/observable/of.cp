// Migrated from TypeScript (src/internal/observable/of.ts) via cap from -ts

import { SchedulerLike, ValueFromArray } from "../types.cp";
import { Observable } from "../Observable.cp";
import { popScheduler } from "../util/args.cp";
import { from } from "./from.cp";

// Devs are more likely to pass null or undefined than they are a scheduler
// without accompanying values. To make things easier for (naughty) devs who
// use the `strictNullChecks: false` TypeScript compiler option, these
// overloads with explicit null and undefined values are included.

// TODO(cap-migrate): refine TS function
// [ts] pub fn of(value: string?): Observable<string?>
// TODO(cap-migrate): refine TS function
// [ts] pub fn of(value: string?): Observable<string?>

/** @deprecated The `scheduler` parameter will be removed in v8. Use `scheduled`. Details: https://rxjs.dev/deprecations/scheduler-argument */
// TODO(cap-migrate): refine TS function
// [ts] pub fn of(scheduler: SchedulerLike): Observable<void>
// [ts] /** @deprecated The `scheduler` parameter will be removed in v8. Use `scheduled`. Details: https://rxjs.dev/deprecations/scheduler-argument */
// TODO(cap-migrate): refine TS function
// [ts] pub fn of<A>(valuesAndScheduler: [...A, SchedulerLike]): Observable<ValueFromArray<A>>

// TODO(cap-migrate): refine TS function
// [ts] pub fn of(): Observable<void>
// [ts] /** @deprecated Do not specify explicit type parameters. Signatures with type parameters that cannot be inferred will be removed in v8. */
// TODO(cap-migrate): refine TS function
// [ts] pub fn of<T>(): Observable<T>
// TODO(cap-migrate): refine TS function
// [ts] pub fn of<T>(value: T): Observable<T>
// TODO(cap-migrate): refine TS function
// [ts] pub fn of<A>(values: A): Observable<ValueFromArray<A>>

/**
 * Converts the arguments to an observable sequence.
 *
 * <span class="informal">Each argument becomes a `next` notification.</span>
 *
 * ![](of.png)
 *
 * Unlike {@link from}, it does not do any flattening and emits each argument in whole
 * as a separate `next` notification.
 *
 * ## Examples
 *
 * Emit the values `10, 20, 30`
 *
 * ```ts
 * import { of } from 'rxjs';
 *
 * of(10, 20, 30)
 *   .subscribe({
 *     next: value => console.log('next:', value),
 *     error: err => console.log('error:', err),
 *     complete: () => console.log('the end'),
 *   });
 *
 * // Outputs
 * // next: 10
 * // next: 20
 * // next: 30
 * // the end
 * ```
 *
 * Emit the array `[1, 2, 3]`
 *
 * ```ts
 * import { of } from 'rxjs';
 *
 * of([1, 2, 3])
 *   .subscribe({
 *     next: value => console.log('next:', value),
 *     error: err => console.log('error:', err),
 *     complete: () => console.log('the end'),
 *   });
 *
 * // Outputs
 * // next: [1, 2, 3]
 * // the end
 * ```
 *
 * @see {@link from}
 * @see {@link range}
 *
 * @param args A comma separated list of arguments you want to be emitted.
 * @return An Observable that synchronously emits the arguments described
 * above and then immediately completes.
 */
pub fn of<T>(args: []string): Observable<T> {
    // TODO(cap-migrate): refine TS body
    // [ts] const scheduler = popScheduler(args);
    // [ts] return from(args, scheduler);
}
