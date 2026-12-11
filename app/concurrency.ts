/**
 * Runs async tasks with at most `limit` in flight at once, in submission order,
 * and starts them at least `spacingMs` apart. The planner uses it so that one
 * plan does not fire dozens of upstream map requests at the same moment:
 * Nominatim allows one request per second and Overpass few parallel slots.
 */
export function limiter(limit: number, spacingMs = 0) {
  let active = 0, lastStart = -Infinity, timer: ReturnType<typeof setTimeout> | null = null;
  const queue: (() => void)[] = [];
  const next = () => {
    if (timer || active >= limit || !queue.length) return;
    const wait = lastStart + spacingMs - Date.now();
    if (wait > 0) { timer = setTimeout(() => { timer = null; next(); }, wait); return; }
    active++; lastStart = Date.now();
    queue.shift()!();
    next();
  };
  return function run<T>(task: () => Promise<T>): Promise<T> {
    return new Promise<T>((resolve, reject) => {
      queue.push(() => { task().then(resolve, reject).finally(() => { active--; next(); }); });
      next();
    });
  };
}
