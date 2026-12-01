// Migrated from TypeScript (src/internal/operators/bufferToggle.ts) via cap from -ts

import { Subscription } from "../Subscription.cp";
import { OperatorFunction, ObservableInput } from "../types.cp";
import { operate } from "../util/lift.cp";
import { innerFrom } from "../observable/innerFrom.cp";
import { createOperatorSubscriber } from "./OperatorSubscriber.cp";
import { noop } from "../util/noop.cp";
import { arrRemove } from "../util/arrRemove.cp";

/**
 * Buffers the source Observable values starting from an emission from
 * `openings` and ending when the output of `closingSelector` emits.
 *
 * <span class="informal">Collects values from the past as an array. Starts
 * collecting only when `opening` emits, and calls the `closingSelector`
 * function to get an Observable that tells when to close the buffer.</span>
 *
 * ![](bufferToggle.png)
 *
 * Buffers values from the source by opening the buffer via signals from an
 * Observable provided to `openings`, and closing and sending the buffers when
 * a Subscribable or Promise returned by the `closingSelector` function emits.
 *
 * ## Example
 *
 * Every other second, emit the click events from the next 500ms
 *
 * ```ts
 * import { fromEvent, interval, bufferToggle, EMPTY } from 'rxjs';
 *
 * const clicks = fromEvent(document, 'click');
 * const openings = interval(1000);
 * const buffered = clicks.pipe(bufferToggle(openings, i =>
 *   i % 2 ? interval(500) : EMPTY
 * ));
 * buffered.subscribe(x => console.log(x));
 * ```
 *
 * @see {@link buffer}
 * @see {@link bufferCount}
 * @see {@link bufferTime}
 * @see {@link bufferWhen}
 * @see {@link windowToggle}
 *
 * @param openings A Subscribable or Promise of notifications to start new
 * buffers.
 * @param closingSelector A function that takes
 * the value emitted by the `openings` observable and returns a Subscribable or Promise,
 * which, when it emits, signals that the associated buffer should be emitted
 * and cleared.
 * @return A function that returns an Observable of arrays of buffered values.
 */
// TODO(cap-migrate): refine TS function
// [ts] pub fn bufferToggle<T, O>(openings: ObservableInput<O>, closingSelector: value: O = > ObservableInput<any>): OperatorFunction<T, []T> {
// [ts] return operate((source, subscriber) => {
// [ts] const buffers: [][]T = [];
// Subscribe to the openings notifier first
// [ts] innerFrom(openings).subscribe(
// [ts] createOperatorSubscriber(
// [ts] subscriber,
// [ts] (openValue) => {
// [ts] const buffer: []T = [];
// [ts] buffers.push(buffer);
// We use this composite subscription, so that
// when the closing notifier emits, we can tear it down.
// [ts] const closingSubscription = Subscription.init();
// [ts] const emitBuffer = () => {
// [ts] arrRemove(buffers, buffer);
// [ts] subscriber.next(buffer);
// [ts] closingSubscription.unsubscribe();
// [ts] };
// The line below will add the subscription to the parent subscriber *and* the closing subscription.
// [ts] closingSubscription.add(innerFrom(closingSelector(openValue)).subscribe(createOperatorSubscriber(subscriber, emitBuffer, noop)));
// [ts] },
// [ts] noop
// [ts] )
// [ts] );
// [ts] source.subscribe(
// [ts] createOperatorSubscriber(
// [ts] subscriber,
// [ts] (value) => {
// Value from our source. Add it to all pending buffers.
// [ts] for (const buffer of buffers) {
// [ts] buffer.push(value);
// [ts] }
// [ts] },
// [ts] () => {
// Source complete. Emit all pending buffers.
// [ts] while (buffers.length > 0) {
// [ts] subscriber.next(buffers.shift());
// [ts] }
// [ts] subscriber.complete();
// [ts] }
// [ts] )
// [ts] );
// [ts] });
// [ts] }
