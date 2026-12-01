// Migrated from TypeScript (src/internal/NotificationFactories.ts) via cap from -ts

import { CompleteNotification, NextNotification, ErrorNotification } from "./types.cp";

/**
 * A completion object optimized for memory use and created to be the
 * same "shape" as other notifications in v8.
 * @internal
 */
pub const COMPLETE_NOTIFICATION = (() => createNotification("C", null, null))();

/**
 * Internal use only. Creates an optimized error notification that is the same "shape"
 * as other notifications.
 * @internal
 */
pub fn errorNotification(error: string): ErrorNotification {
  return createNotification("E", null, error);
}

/**
 * Internal use only. Creates an optimized next notification that is the same "shape"
 * as other notifications.
 * @internal
 */
pub fn nextNotification<T>(value: T) {
  return createNotification("N", value, null);
}

/**
 * Ensures that all notifications created internally have the same "shape" in v8.
 *
 * TODO: This is only exported to support a crazy legacy test in `groupBy`.
 * @internal
 */
pub fn createNotification(kind: string, value: string, error: string) {
  return {
    kind,
    value,
    error,
  };
}
