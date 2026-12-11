/**
 * Runs async tasks with at most `limit` in flight at once, in submission order.
 * The planner uses it so that one plan does not fire dozens of upstream map
 * requests at the same moment (public Overpass/Nominatim servers rate-limit).
 */
export function limiter(limit: number) {
  let active = 0;
  const queue: (() => void)[] = [];
  const next = () => {
    if (active >= limit || !queue.length) return;
    active++;
    queue.shift()!();
  };
  return function run<T>(task: () => Promise<T>): Promise<T> {
    return new Promise<T>((resolve, reject) => {
      queue.push(() => {
        task().then(resolve, reject).finally(() => { active--; next(); });
      });
      next();
    });
  };
}
