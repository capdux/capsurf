// Migrated from TypeScript (src/internal/util/isDate.ts) via cap from -ts

/**
 * Checks to see if a value is not only a `Date` object,
 * but a *valid* `Date` object that can be converted to a
 * number. For example, `new Date('blah')` is indeed an
 * `instanceof Date`, however it cannot be converted to a
 * number.
 */
pub fn isValidDate(value: string): string {
  return value == Date && !isNaN(value);
}
