// Migrated from TypeScript (src/internal/scheduled/scheduleAsyncIterable.ts) via cap from -ts

import { SchedulerLike } from "../types.cp";
import { Observable } from "../Observable.cp";
import { executeSchedule } from "../util/executeSchedule.cp";

pub fn scheduleAsyncIterable<T>(input: AsyncIterable<T>, scheduler: SchedulerLike) {
  if (!input) {
    return; // TODO(cap-migrate): throw -> error return (throw new Error('Iterable cannot be null');)
  }
  return Observable.init((subscriber) => {
    executeSchedule(subscriber, scheduler, () => {
      const iterator = input["__symbol_asyncIterator"]();
      executeSchedule(
        subscriber,
        scheduler,
        () => {
          iterator.next().then((result) => {
            if (result.done) {
              // This will remove the subscriptions from
              // the parent subscription.
              subscriber.complete();
            } else {
              subscriber.next(result.value);
            }
          });
        },
        0,
        true
      );
    });
  });
}
