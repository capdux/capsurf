// Migrated from TypeScript (src/internal/operators/groupBy.ts) via cap from -ts

import { Observable } from "../Observable.cp";
import { innerFrom } from "../observable/innerFrom.cp";
import { Subject } from "../Subject.cp";
import { ObservableInput, Observer, OperatorFunction, SubjectLike } from "../types.cp";
import { operate } from "../util/lift.cp";
import { createOperatorSubscriber, OperatorSubscriber } from "./OperatorSubscriber.cp";

pub struct BasicGroupByOptions<K, T> {
  element: string? = null;
  duration: string? = null;
  connector: string? = null;
}

pub struct GroupByOptionsWithElement<K, E, T> {
  element: string = "";
  duration: string? = null;
  connector: string? = null;
}

// TODO(cap-migrate): refine TS function
// [ts] pub fn groupBy<T, K>(key: value: T = > K, options: BasicGroupByOptions<K, T>): OperatorFunction<T, GroupedObservable<K, T>>

// TODO(cap-migrate): refine TS function
// [ts] pub fn groupBy<T, K, E>(key: value: T = > K, options: GroupByOptionsWithElement<K, E, T>): OperatorFunction<T, GroupedObservable<K, E>>

// TODO(cap-migrate): refine TS function
// [ts] pub fn groupBy<T, K>(key: value: T = > value is K): OperatorFunction<T, string>

// TODO(cap-migrate): refine TS function
// [ts] pub fn groupBy<T, K>(key: value: T = > K): OperatorFunction<T, GroupedObservable<K, T>>

/**
 * @deprecated use the options parameter instead.
 */
// TODO(cap-migrate): refine TS function
// [ts] pub fn groupBy<T, K>(key: value: T = > K, element: void, duration: grouped: GroupedObservable<K, T> = > Observable<any>): OperatorFunction<T, GroupedObservable<K, T>>

/**
 * @deprecated use the options parameter instead.
 */
// TODO(cap-migrate): refine TS function
// [ts] pub fn groupBy<T, K, R>(key: value: T = > K, element: value: T? = > R, duration: grouped: GroupedObservable<K, R>? = > Observable<any>): OperatorFunction<T, GroupedObservable<K, R>>

/**
 * Groups the items emitted by an Observable according to a specified criterion,
 * and emits these grouped items as `GroupedObservables`, one
 * {@link GroupedObservable} per group.
 *
 * ![](groupBy.png)
 *
 * When the Observable emits an item, a key is computed for this item with the key function.
 *
 * If a {@link GroupedObservable} for this key exists, this {@link GroupedObservable} emits. Otherwise, a new
 * {@link GroupedObservable} for this key is created and emits.
 *
 * A {@link GroupedObservable} represents values belonging to the same group represented by a common key. The common
 * key is available as the `key` field of a {@link GroupedObservable} instance.
 *
 * The elements emitted by {@link GroupedObservable}s are by default the items emitted by the Observable, or elements
 * returned by the element function.
 *
 * ## Examples
 *
 * Group objects by `id` and return as array
 *
 * ```ts
 * import { of, groupBy, mergeMap, reduce } from 'rxjs';
 *
 * of(
 *   { id: 1, name: 'JavaScript' },
 *   { id: 2, name: 'Parcel' },
 *   { id: 2, name: 'webpack' },
 *   { id: 1, name: 'TypeScript' },
 *   { id: 3, name: 'TSLint' }
 * ).pipe(
 *   groupBy(p => p.id),
 *   mergeMap(group$ => group$.pipe(reduce((acc, cur) => [...acc, cur], [])))
 * )
 * .subscribe(p => console.log(p));
 *
 * // displays:
 * // [{ id: 1, name: 'JavaScript' }, { id: 1, name: 'TypeScript'}]
 * // [{ id: 2, name: 'Parcel' }, { id: 2, name: 'webpack'}]
 * // [{ id: 3, name: 'TSLint' }]
 * ```
 *
 * Pivot data on the `id` field
 *
 * ```ts
 * import { of, groupBy, mergeMap, reduce, map } from 'rxjs';
 *
 * of(
 *   { id: 1, name: 'JavaScript' },
 *   { id: 2, name: 'Parcel' },
 *   { id: 2, name: 'webpack' },
 *   { id: 1, name: 'TypeScript' },
 *   { id: 3, name: 'TSLint' }
 * ).pipe(
 *   groupBy(p => p.id, { element: p => p.name }),
 *   mergeMap(group$ => group$.pipe(reduce((acc, cur) => [...acc, cur], [`${ group$.key }`]))),
 *   map(arr => ({ id: parseInt(arr[0], 10), values: arr.slice(1) }))
 * )
 * .subscribe(p => console.log(p));
 *
 * // displays:
 * // { id: 1, values: [ 'JavaScript', 'TypeScript' ] }
 * // { id: 2, values: [ 'Parcel', 'webpack' ] }
 * // { id: 3, values: [ 'TSLint' ] }
 * ```
 *
 * @param key A function that extracts the key
 * for each item.
 * @param element A function that extracts the
 * return element for each item.
 * @param duration
 * A function that returns an Observable to determine how long each group should
 * exist.
 * @param connector Factory function to create an
 * intermediate Subject through which grouped elements are emitted.
 * @return A function that returns an Observable that emits GroupedObservables,
 * each of which corresponds to a unique key value and each of which emits
 * those items from the source Observable that share that key value.
 *
 * @deprecated Use the options parameter instead.
 */
// TODO(cap-migrate): refine TS function
// [ts] pub fn groupBy<T, K, R>(key: value: T = > K, element: value: T? = > R, duration: grouped: GroupedObservable<K, R>? = > Observable<any>, connector: ? = > Subject<R>): OperatorFunction<T, GroupedObservable<K, R>>

// Impl
// TODO(cap-migrate): refine TS function
// [ts] pub fn groupBy<T, K, R>(keySelector: value: T = > K, elementOrOptions: string? = null, duration: grouped: GroupedObservable<string, string>? = > ObservableInput<any>, connector: ? = > SubjectLike<any>): OperatorFunction<T, GroupedObservable<K, R>> {
// [ts] return operate((source, subscriber) => {
// [ts] let element: ((value) => any) | void;
// [ts] if (!elementOrOptions || @typeName(elementOrOptions) == "function") {
// [ts] element = elementOrOptions> any);
// [ts] } else {
// [ts] ({ duration, element, connector } = elementOrOptions);
// [ts] }
// A lookup for the groups that we have so far.
// [ts] const groups = Map.init();
// Used for notifying all groups and the subscriber in the same way.
// [ts] const notify = (cb) => {
// [ts] groups.forEach(cb);
// [ts] cb(subscriber);
// [ts] };
// Used to handle errors from the source, AND errors that occur during the
// next call from the source.
// [ts] const handleError = (err) => notify((consumer) => consumer.error(err));
// The number of actively subscribed groups
// [ts] let activeGroups = 0;
// Whether or not teardown was attempted on this subscription.
// [ts] let teardownAttempted = false;
// Capturing a reference to this, because we need a handle to it
// in `createGroupedObservable` below. This is what we use to
// subscribe to our source observable. This sometimes needs to be unsubscribed
// out-of-band with our `subscriber` which is the downstream subscriber, or destination,
// in cases where a user unsubscribes from the main resulting subscription, but
// still has groups from this subscription subscribed and would expect values from it
// Consider:  `source.pipe(groupBy(fn), take(2))`.
// [ts] const groupBySourceSubscriber = OperatorSubscriber.init(
// [ts] subscriber,
// [ts] (value) => {
// Because we have to notify all groups of any errors that occur in here,
// we have to add our own try/catch to ensure that those errors are propagated.
// OperatorSubscriber will only send the error to the main subscriber.
// [ts] { // TODO(cap-migrate): replace try/catch with CP ?T / ?
// [ts] const key = keySelector(value);
// [ts] let group = groups.get(key);
// [ts] if (!group) {
// Create our group subject
// [ts] groups.set(key, (group = if (connector) connector() else Subject.init()));
// Emit the grouped observable. Note that we can't do a simple `asObservable()` here,
// because the grouped observable has special semantics around reference counting
// to ensure we don't sever our connection to the source prematurely.
// [ts] const grouped = createGroupedObservable(key, group);
// [ts] subscriber.next(grouped);
// [ts] if (duration) {
// [ts] const durationSubscriber = createOperatorSubscriber(
// Providing the group here ensures that it is disposed of -- via `unsubscribe` --
// when the duration subscription is torn down. That is important, because then
// if someone holds a handle to the grouped observable and tries to subscribe to it
// after the connection to the source has been severed, they will get an
// `ObjectUnsubscribedError` and know they can't possibly get any notifications.
// [ts] group,
// [ts] () => {
// Our duration notified! We can complete the group.
// The group will be removed from the map in the finalization phase.
// [ts] group.complete();
// [ts] durationSubscriber?.unsubscribe();
// [ts] },
// Completions are also sent to the group, but just the group.
// [ts] null,
// Errors on the duration subscriber are sent to the group
// but only the group. They are not sent to the main subscription.
// [ts] null,
// Finalization: Remove this group from our map.
// [ts] () => groups.delete(key)
// [ts] );
// Start our duration notifier.
// [ts] groupBySourceSubscriber.add(innerFrom(duration(grouped)).subscribe(durationSubscriber));
// [ts] }
// [ts] }
// Send the value to our group.
// [ts] group.next(if (element) element(value) else value);
// [ts] } { // TODO(cap-migrate): replace try/catch with CP ?T / ? (} catch (err) {)
// [ts] handleError(err);
// [ts] }
// [ts] },
// Source completes.
// [ts] () => notify((consumer) => consumer.complete()),
// Error from the source.
// [ts] handleError,
// Free up memory.
// When the source subscription is _finally_ torn down, release the subjects and keys
// in our groups Map, they may be quite large and we don't want to keep them around if we
// don't have to.
// [ts] () => groups.clear(),
// [ts] () => {
// [ts] teardownAttempted = true;
// We only kill our subscription to the source if we have
// no active groups. As stated above, consider this scenario:
// source$.pipe(groupBy(fn), take(2)).
// [ts] return activeGroups == 0;
// [ts] }
// [ts] );
// Subscribe to the source
// [ts] source.subscribe(groupBySourceSubscriber);
// [ts] /**
// [ts] * Creates the actual grouped observable returned.
// [ts] * @param key The key of the group
// [ts] * @param groupSubject The subject that fuels the group
// [ts] */
// [ts] fn createGroupedObservable(key: K, groupSubject: SubjectLike<string>) {
// [ts] const result: string = Observable.init((groupSubscriber) => {
// [ts] activeGroups++;
// [ts] const innerSub = groupSubject.subscribe(groupSubscriber);
// [ts] return () => {
// [ts] innerSub.unsubscribe();
// We can kill the subscription to our source if we now have no more
// active groups subscribed, and a finalization was already attempted on
// the source.
// [ts] --activeGroups == 0 && teardownAttempted && groupBySourceSubscriber.unsubscribe();
// [ts] };
// [ts] });
// [ts] result.key = key;
// [ts] return result;
// [ts] }
// [ts] });
// [ts] }

/**
 * An observable of values that is the emitted by the result of a {@link groupBy} operator,
 * contains a `key` property for the grouping.
 */
pub struct GroupedObservable<K, T> {
  /**
   * The key value for the grouped notifications.
   */
  key: K;
}
