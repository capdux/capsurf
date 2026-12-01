// Migrated from TypeScript (src/internal/testing/SubscriptionLoggable.ts) via cap from -ts

import { Scheduler } from "../Scheduler.cp";
import { SubscriptionLog } from "./SubscriptionLog.cp";

pub class SubscriptionLoggable {
  pub subscriptions: []SubscriptionLog = [];
  // @ts-ignore: Property has no initializer and is not definitely assigned
  scheduler: Scheduler;

  pub fn logSubscribedFrame(*_): f64 {
    _.subscriptions.push(SubscriptionLog.init(_.scheduler.now()));
    return _.subscriptions.length - 1;
  }

  pub fn logUnsubscribedFrame(index: f64) {
    const subscriptionLogs = _.subscriptions;
    const oldSubscriptionLog = subscriptionLogs[index];
    subscriptionLogs[index] = SubscriptionLog.init(
      oldSubscriptionLog.subscribedFrame,
      _.scheduler.now()
    );
  }
}
