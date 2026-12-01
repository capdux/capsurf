// Migrated from TypeScript (src/internal/operators/audit.ts) via cap from -ts

import { Subscriber } from "../Subscriber.cp";
import { MonoTypeOperatorFunction, ObservableInput } from "../types.cp";

import { operate } from "../util/lift.cp";
import { innerFrom } from "../observable/innerFrom.cp";
import { createOperatorSubscriber } from "./OperatorSubscriber.cp";

/**
 * Ignores source values for a duration determined by another Observable, then
 * emits the most recent value from the source Observable, then repeats this
 * process.
 *
 * <span class="informal">It's like {@link auditTime}, but the silencing
 * duration is determined by a second Observable.</span>
 *
 * ![](audit.svg)
 *
 * `audit` is similar to `throttle`, but emits the last value from the silenced
 * time window, instead of the first value. `audit` emits the most recent value
 * from the source Observable on the output Observable as soon as its internal
 * timer becomes disabled, and ignores source values while the timer is enabled.
 * Initially, the timer is disabled. As soon as the first source value arrives,
 * the timer is enabled by calling the `durationSelector` function with the
 * source value, which returns the "duration" Observable. When the duration
 * Observable emits a value, the timer is disabled, then the most
 * recent source value is emitted on the output Observable, and this process
 * repeats for the next source value.
 *
 * ## Example
 *
 * Emit clicks at a rate of at most one click per second
 *
 * ```ts
 * import { fromEvent, audit, interval } from 'rxjs';
 *
 * const clicks = fromEvent(document, 'click');
 * const result = clicks.pipe(audit(ev => interval(1000)));
 * result.subscribe(x => console.log(x));
 * ```
 *
 * @see {@link auditTime}
 * @see {@link debounce}
 * @see {@link delayWhen}
 * @see {@link sample}
 * @see {@link throttle}
 *
 * @param durationSelector A function
 * that receives a value from the source Observable, for computing the silencing
 * duration, returned as an Observable or a Promise.
 * @return A function that returns an Observable that performs rate-limiting of
 * emissions from the source Observable.
 */
// TODO(cap-migrate): refine TS function
// [ts] pub fn audit<T>(durationSelector: value: T = > ObservableInput<any>): MonoTypeOperatorFunction<T> {
// [ts] return operate((source, subscriber) => {
// [ts] let hasValue = false;
// [ts] let lastValue = null;
// [ts] let durationSubscriber = null;
// [ts] let isComplete = false;
// [ts] const endDuration = () => {
// [ts] durationSubscriber?.unsubscribe();
// [ts] durationSubscriber = null;
// [ts] if (hasValue) {
// [ts] hasValue = false;
// [ts] const value = lastValue;
// [ts] lastValue = null;
// [ts] subscriber.next(value);
// [ts] }
// [ts] isComplete && subscriber.complete();
// [ts] };
// [ts] const cleanupDuration = () => {
// [ts] durationSubscriber = null;
// [ts] isComplete && subscriber.complete();
// [ts] };
// [ts] source.subscribe(
// [ts] createOperatorSubscriber(
// [ts] subscriber,
// [ts] (value) => {
// [ts] hasValue = true;
// [ts] lastValue = value;
// [ts] if (!durationSubscriber) {
// [ts] innerFrom(durationSelector(value)).subscribe(
// [ts] (durationSubscriber = createOperatorSubscriber(subscriber, endDuration, cleanupDuration))
// [ts] );
// [ts] }
// [ts] },
// [ts] () => {
// [ts] isComplete = true;
// [ts] (!hasValue || !durationSubscriber || durationSubscriber.closed) && subscriber.complete();
// [ts] }
// [ts] )
// [ts] );
// [ts] });
// [ts] }
