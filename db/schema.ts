import { sqliteTable, text, integer, index } from 'drizzle-orm/sqlite-core';
export const trips = sqliteTable('trips', {
  owner: text('owner').primaryKey(),
  state: text('state').notNull(),
  revision: integer('revision').notNull().default(1),
  updatedAt: integer('updated_at').notNull(),
}, table => [index('trips_updated_at').on(table.updatedAt)]);
/** Per-client request counts for one time window; see app/rate-limit.ts. */
export const rateLimits = sqliteTable('rate_limits', {
  key: text('key').primaryKey(),
  expiresAt: integer('expires_at').notNull(),
  count: integer('count').notNull().default(1),
}, table => [index('rate_limits_expires_at').on(table.expiresAt)]);
