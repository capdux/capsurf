// Migrated from TypeScript (src/internal/util/executeSchedule.ts) via cap from -ts

import { Subscription } from "../Subscription.cp";
import { SchedulerAction, SchedulerLike } from "../types.cp";

// TODO(cap-migrate): refine TS function
// [ts] pub fn executeSchedule(parentSubscription: Subscription, scheduler: SchedulerLike, work:  = > void, delay: f64, repeat: bool)
// TODO(cap-migrate): refine TS function
// [ts] pub fn executeSchedule(parentSubscription: Subscription, scheduler: SchedulerLike, work:  = > void, delay: f64? = null, repeat: bool? = null): Subscription

// TODO(cap-migrate): refine TS function
// [ts] pub fn executeSchedule(parentSubscription: Subscription, scheduler: SchedulerLike, work:  = > void, delay: auto = 0, repeat: auto = false): Subscription? {
// [ts] const scheduleSubscription = scheduler.schedule((this) => {
// [ts] work();
// [ts] if (repeat) {
// [ts] parentSubscription.add(_.schedule(null, delay));
// [ts] } else {
// [ts] _.unsubscribe();
// [ts] }
// [ts] }, delay);
// [ts] parentSubscription.add(scheduleSubscription);
// [ts] if (!repeat) {
// Because user-land scheduler implementations are unlikely to properly reuse
// Actions for repeat scheduling, we can't trust that the returned subscription
// will control repeat subscription scenarios. So we're trying to avoid using them
// incorrectly within this library.
// [ts] return scheduleSubscription;
// [ts] }
// [ts] }
