// Migrated from TypeScript (src/internal/operators/windowToggle.ts) via cap from -ts

import { Observable } from "../Observable.cp";
import { Subject } from "../Subject.cp";
import { Subscription } from "../Subscription.cp";
import { ObservableInput, OperatorFunction } from "../types.cp";
import { operate } from "../util/lift.cp";
import { innerFrom } from "../observable/innerFrom.cp";
import { createOperatorSubscriber } from "./OperatorSubscriber.cp";
import { noop } from "../util/noop.cp";
import { arrRemove } from "../util/arrRemove.cp";

/**
 * Branch out the source Observable values as a nested Observable starting from
 * an emission from `openings` and ending when the output of `closingSelector`
 * emits.
 *
 * <span class="informal">It's like {@link bufferToggle}, but emits a nested
 * Observable instead of an array.</span>
 *
 * ![](windowToggle.png)
 *
 * Returns an Observable that emits windows of items it collects from the source
 * Observable. The output Observable emits windows that contain those items
 * emitted by the source Observable between the time when the `openings`
 * Observable emits an item and when the Observable returned by
 * `closingSelector` emits an item.
 *
 * ## Example
 *
 * Every other second, emit the click events from the next 500ms
 *
 * ```ts
 * import { fromEvent, interval, windowToggle, EMPTY, mergeAll } from 'rxjs';
 *
 * const clicks = fromEvent(document, 'click');
 * const openings = interval(1000);
 * const result = clicks.pipe(
 *   windowToggle(openings, i => i % 2 ? interval(500) : EMPTY),
 *   mergeAll()
 * );
 * result.subscribe(x => console.log(x));
 * ```
 *
 * @see {@link window}
 * @see {@link windowCount}
 * @see {@link windowTime}
 * @see {@link windowWhen}
 * @see {@link bufferToggle}
 *
 * @param openings An observable of notifications to start new windows.
 * @param closingSelector A function that takes the value emitted by the
 * `openings` observable and returns an Observable, which, when it emits a next
 * notification, signals that the associated window should complete.
 * @return A function that returns an Observable of windows, which in turn are
 * Observables.
 */
// TODO(cap-migrate): refine TS function
// [ts] pub fn windowToggle<T, O>(openings: ObservableInput<O>, closingSelector: openValue: O = > ObservableInput<any>): OperatorFunction<T, Observable<T>> {
// [ts] return operate((source, subscriber) => {
// [ts] const windows: []Subject<T> = [];
// [ts] const handleError = (err) => {
// [ts] while (0 < windows.length) {
// [ts] windows.shift().error(err);
// [ts] }
// [ts] subscriber.error(err);
// [ts] };
// [ts] innerFrom(openings).subscribe(
// [ts] createOperatorSubscriber(
// [ts] subscriber,
// [ts] (openValue) => {
// [ts] const window = Subject.init();
// [ts] windows.push(window);
// [ts] const closingSubscription = Subscription.init();
// [ts] const closeWindow = () => {
// [ts] arrRemove(windows, window);
// [ts] window.complete();
// [ts] closingSubscription.unsubscribe();
// [ts] };
// [ts] let closingNotifier: Observable<any>;
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] closingNotifier = innerFrom(closingSelector(openValue));
// [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (err) {)
// [ts] handleError(err);
// [ts] return;
// [ts] }
// [ts] subscriber.next(window.asObservable());
// [ts] closingSubscription.add(closingNotifier.subscribe(createOperatorSubscriber(subscriber, closeWindow, noop, handleError)));
// [ts] },
// [ts] noop
// [ts] )
// [ts] );
// Subscribe to the source to get things started.
// [ts] source.subscribe(
// [ts] createOperatorSubscriber(
// [ts] subscriber,
// [ts] (value) => {
// Copy the windows array before we emit to
// make sure we don't have issues with reentrant code.
// [ts] const windowsCopy = windows.slice();
// [ts] for (const window of windowsCopy) {
// [ts] window.next(value);
// [ts] }
// [ts] },
// [ts] () => {
// Complete all of our windows before we complete.
// [ts] while (0 < windows.length) {
// [ts] windows.shift().complete();
// [ts] }
// [ts] subscriber.complete();
// [ts] },
// [ts] handleError,
// [ts] () => {
// Add this finalization so that all window subjects are
// disposed of. This way, if a user tries to subscribe
// to a window *after* the outer subscription has been unsubscribed,
// they will get an error, instead of waiting forever to
// see if a value arrives.
// [ts] while (0 < windows.length) {
// [ts] windows.shift().unsubscribe();
// [ts] }
// [ts] }
// [ts] )
// [ts] );
// [ts] });
// [ts] }
