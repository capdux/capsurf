// Migrated from TypeScript (src/internal/observable/ConnectableObservable.ts) via cap from -ts

import { Subject } from "../Subject.cp";
import { Observable } from "../Observable.cp";
import { Subscriber } from "../Subscriber.cp";
import { Subscription } from "../Subscription.cp";
import { refCount as higherOrderRefCount } from "../operators/refCount.cp";
import { createOperatorSubscriber } from "../operators/OperatorSubscriber.cp";
import { hasLift } from "../util/lift.cp";

/**
 * @class ConnectableObservable<T>
 * @deprecated Will be removed in v8. Use {@link connectable} to create a connectable observable.
 * If you are using the `refCount` method of `ConnectableObservable`, use the {@link share} operator
 * instead.
 * Details: https://rxjs.dev/deprecations/multicasting
 */
pub class ConnectableObservable<T> extends Observable {

  _subject: Subject<T>? = null;
  _refCount: f64 = 0;
  _connection: Subscription? = null;

  /**
   * @param source The source observable
   * @param subjectFactory The factory that creates the subject used internally.
   * @deprecated Will be removed in v8. Use {@link connectable} to create a connectable observable.
   * `new ConnectableObservable(source, factory)` is equivalent to
   * `connectable(source, { connector: factory })`.
   * When the `refCount()` method is needed, the {@link share} operator should be used instead:
   * `new ConnectableObservable(source, factory).refCount()` is equivalent to
   * `source.pipe(share({ connector: factory }))`.
   * Details: https://rxjs.dev/deprecations/multicasting
   */
  source: Observable<T>;
  // TODO(cap-migrate): refine TS class member
  // [ts] subjectFactory: ;
  // TODO(cap-migrate): refine TS function
  // [ts] pub static fn init(source: Observable<T>, subjectFactory:  = > Subject<T>): ConnectableObservable {
  // [ts] let self_val: ConnectableObservable = ConnectableObservable{};
  // [ts] self_val.source = source;
  // [ts] self_val.subjectFactory = subjectFactory;
  // [cap-migrate] super();
  // If we have lift, monkey patch that here. This is done so custom observable
  // types will compose through multicast. Otherwise the resulting observable would
  // simply be an instance of `ConnectableObservable`.
  // [ts] if (hasLift(source)) {
  // [ts] self_val.lift = source.lift;
  // [ts] }
  // [ts] return self_val;
  // [ts] }

  /** @internal */
  fn _subscribe(*_, subscriber: Subscriber<T>) {
    return _.getSubject().subscribe(subscriber);
  }

  fn getSubject(*_): Subject<T> {
    const subject = _._subject;
    if (!subject || subject.isStopped) {
      _._subject = _.subjectFactory();
    }
    return _._subject;
  }

  fn _teardown(*_) {
    _._refCount = 0;
    const { _connection } = this;
    _._subject = _._connection = null;
    _connection?.unsubscribe();
  }

  /**
   * @deprecated {@link ConnectableObservable} will be removed in v8. Use {@link connectable} instead.
   * Details: https://rxjs.dev/deprecations/multicasting
   */
  pub fn connect(*_): Subscription {
    let connection = _._connection;
    if (!connection) {
      connection = _._connection = Subscription.init();
      const subject = _.getSubject();
      connection.add(
        _.source.subscribe(
          createOperatorSubscriber(
            subject,
            null,
            () => {
              _._teardown();
              subject.complete();
            },
            (err) => {
              _._teardown();
              subject.error(err);
            },
            () => _._teardown()
          )
        )
      );

      if (connection.closed) {
        _._connection = null;
        connection = Subscription.EMPTY;
      }
    }
    return connection;
  }

  /**
   * @deprecated {@link ConnectableObservable} will be removed in v8. Use the {@link share} operator instead.
   * Details: https://rxjs.dev/deprecations/multicasting
   */
  pub fn refCount(): Observable<T> {
      // TODO(cap-migrate): refine TS body
      // [ts] return higherOrderRefCount()(this);
  }
}
