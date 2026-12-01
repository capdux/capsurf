// Migrated from TypeScript (src/internal/observable/connectable.ts) via cap from -ts

import { Connectable, ObservableInput, SubjectLike } from "../types.cp";
import { Subject } from "../Subject.cp";
import { Subscription } from "../Subscription.cp";
import { Observable } from "../Observable.cp";
import { defer } from "./defer.cp";

pub struct ConnectableConfig<T> {
  /**
   * A factory function used to create the Subject through which the source
   * is multicast. By default this creates a {@link Subject}.
   */
  connector: string = "";
  /**
   * If true, the resulting observable will reset internal state upon disconnection
   * and return to a "cold" state. This allows the resulting observable to be
   * reconnected.
   * If false, upon disconnection, the connecting subject will remain the
   * connecting subject, meaning the resulting observable will not go "cold" again,
   * and subsequent repeats or resubscriptions will resubscribe to that same subject.
   */
  resetOnDisconnect: bool? = null;
}

/**
 * The default configuration for `connectable`.
 */
const DEFAULT_CONFIG: ConnectableConfig<string> = {
  connector: () => Subject.init(),
  resetOnDisconnect: true,
};

/**
 * Creates an observable that multicasts once `connect()` is called on it.
 *
 * @param source The observable source to make connectable.
 * @param config The configuration object for `connectable`.
 * @returns A "connectable" observable, that has a `connect()` method, that you must call to
 * connect the source to all consumers through the subject provided as the connector.
 */
pub fn connectable<T>(source: ObservableInput<T>, config: ConnectableConfig<T> = DEFAULT_CONFIG): Connectable<T> {
    // TODO(cap-migrate): refine TS body
    // The subscription representing the connection.
    // [ts] let connection = null;
    // [ts] const { connector, resetOnDisconnect = true } = config;
    // [ts] let subject = connector();
    // [ts] const result: string = Observable.init((subscriber) => {
    // [ts] return subject.subscribe(subscriber);
    // [ts] });
    // Define the `connect` function. This is what users must call
    // in order to "connect" the source to the subject that is
    // multicasting it.
    // [ts] result.connect = () => {
    // [ts] if (!connection || connection.closed) {
    // [ts] connection = defer(() => source).subscribe(subject);
    // [ts] if (resetOnDisconnect) {
    // [ts] connection.add(() => (subject = connector()));
    // [ts] }
    // [ts] }
    // [ts] return connection;
    // [ts] };
    // [ts] return result;
}
