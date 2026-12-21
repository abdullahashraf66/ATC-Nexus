import { useCallback, useEffect, useRef, useState } from 'react';
import { api } from './api';
import type { DashboardPayload, GeoPoint } from './types';

export interface PositionSnapshot {
  prevPositions: Map<string, GeoPoint>;
  currPositions: Map<string, GeoPoint>;
  receivedAtMs: number;
  intervalMs: number;
}

export function useSimulation(pollMs = 500) {
  const [data, setData] = useState<DashboardPayload | null>(null);
  const [error, setError] = useState<string | null>(null);
  const [connected, setConnected] = useState(false);
  const [avgApiMs, setAvgApiMs] = useState(0);

  const inFlightRef = useRef(false);
  const latestSeqRef = useRef(0);
  const lastSimTimeRef = useRef<number>(-1);
  const isRunningRef = useRef<boolean>(true);
  const pollMsRef = useRef<number>(pollMs);
  pollMsRef.current = pollMs;

  const snapshotRef = useRef<PositionSnapshot>({
    prevPositions: new Map(),
    currPositions: new Map(),
    receivedAtMs: performance.now(),
    intervalMs: pollMs,
  });

  const refresh = useCallback(async (forceAccept = false) => {
    // Prevent overlapping polling requests
    if (inFlightRef.current && !forceAccept) return;
    if (!forceAccept && typeof document !== 'undefined' && document.hidden) return;

    inFlightRef.current = true;
    const seq = ++latestSeqRef.current;
    const startMs = performance.now();

    try {
      const payload = await api.getDashboard();
      // Ignore out-of-order responses from slower earlier requests
      if (seq < latestSeqRef.current) return;

      // Ignore stale responses that move simulation time backwards (unless an explicit reset occurred)
      const isReset = payload.simTimeSec < 2.0 && lastSimTimeRef.current > 4.0;
      if (!forceAccept && !isReset && lastSimTimeRef.current > 0 && payload.simTimeSec < lastSimTimeRef.current) {
        return;
      }

      const elapsedMs = performance.now() - startMs;
      isRunningRef.current = payload.running;

      const now = performance.now();
      const prevSnap = snapshotRef.current;
      const nextCurr = new Map<string, GeoPoint>();
      for (const f of payload.flights) {
        nextCurr.set(f.id, f.position);
      }

      snapshotRef.current = {
        prevPositions: isReset ? nextCurr : prevSnap.currPositions.size > 0 ? prevSnap.currPositions : nextCurr,
        currPositions: nextCurr,
        receivedAtMs: now,
        intervalMs: Math.max(200, Math.min(2000, now - prevSnap.receivedAtMs || pollMsRef.current)),
      };

      lastSimTimeRef.current = payload.simTimeSec;
      setAvgApiMs((prev) => (prev === 0 ? elapsedMs : prev * 0.75 + elapsedMs * 0.25));
      setData(payload);
      setConnected(true);
      setError(null);
    } catch (err) {
      if (seq === latestSeqRef.current) {
        setConnected(false);
        setError(err instanceof Error ? err.message : 'Backend unreachable');
      }
    } finally {
      inFlightRef.current = false;
    }
  }, []);

  useEffect(() => {
    let timerId = 0;
    let cancelled = false;

    const scheduleNext = () => {
      if (cancelled) return;
      const effectiveDelay = isRunningRef.current ? pollMsRef.current : Math.max(pollMsRef.current, 2500);
      timerId = window.setTimeout(async () => {
        await refresh(false);
        scheduleNext();
      }, effectiveDelay);
    };

    refresh(true).then(scheduleNext);

    const onVisibilityChange = () => {
      if (!document.hidden) {
        refresh(false);
      }
    };
    document.addEventListener('visibilitychange', onVisibilityChange);

    return () => {
      cancelled = true;
      window.clearTimeout(timerId);
      document.removeEventListener('visibilitychange', onVisibilityChange);
    };
  }, [refresh, pollMs]);

  return { data, error, connected, avgApiMs, snapshotRef, refresh };
}
