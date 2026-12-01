// Migrated from TypeScript (src/internal/util/arrRemove.ts) via cap from -ts

/**
 * Removes an item from an array, mutating it.
 * @param arr The array to remove the item from
 * @param item The item to remove
 */
pub fn arrRemove<T>(arr: []T?, item: T) {
  if (arr) {
    const index = arr.indexOf(item);
    0 <= index && arr.splice(index, 1);
  }
}
