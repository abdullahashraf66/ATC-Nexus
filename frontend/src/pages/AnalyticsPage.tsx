import React, { useEffect, useState } from 'react';
import { BarChart3, GitBranch, Play } from 'lucide-react';
import { api } from '../api';

export const AnalyticsPage: React.FC = () => {
  const [analytics, setAnalytics] = useState<any>(null);
  const [delayFlight, setDelayFlight] = useState('FL-1');
  const [delayMin, setDelayMin] = useState(50);
  const [busy, setBusy] = useState(false);

  const load = () => {
    api.getAnalytics().then(setAnalytics).catch(() => {});
  };

  useEffect(() => {
    load();
  }, []);

  const runDelaySim = async () => {
    setBusy(true);
    try {
      await api.simulateDelays(delayFlight, delayMin);
      load();
    } finally {
      setBusy(false);
    }
  };

  if (!analytics) {
    return <div className="glass-panel rounded-2xl p-6 text-xs text-[#A6B0AB]">Loading analytics...</div>;
  }

  const rwy = analytics.runwayScheduling || {};
  const del = analytics.cascadingDelays || {};

  return (
    <div className="space-y-4">
      {/* Top KPI Cards */}
      <div className="grid grid-cols-1 md:grid-cols-4 gap-4">
        <div className="glass-panel rounded-2xl p-4">
          <div className="text-xs text-[#A6B0AB]">Conflicts Resolved (Auto)</div>
          <div className="text-2xl font-mono font-semibold text-[#42C783] mt-1">
            {analytics.conflictsResolvedTotal}
          </div>
        </div>
        <div className="glass-panel rounded-2xl p-4">
          <div className="text-xs text-[#A6B0AB]">Runway Incursions Blocked</div>
          <div className="text-2xl font-mono font-semibold text-[#E66B66] mt-1">
            {analytics.runwayIncursionsPrevented}
          </div>
        </div>
        <div className="glass-panel rounded-2xl p-4">
          <div className="text-xs text-[#A6B0AB]">Runway Delay: FIFO → Priority Queue</div>
          <div className="text-lg font-mono font-semibold mt-1">
            <span className="text-[#E6AA50]">{Math.round(rwy.fifoTotalDelaySec || 0)}s</span> →{' '}
            <span className="text-[#42C783]">{Math.round(rwy.optimizedTotalDelaySec || 0)}s</span>
          </div>
        </div>
        <div className="glass-panel rounded-2xl p-4">
          <div className="text-xs text-[#A6B0AB]">Emergency Wait Reduced</div>
          <div className="text-2xl font-mono font-semibold text-[#36B7AD] mt-1">
            {rwy.emergencyWaitReducedSec || 0}s
          </div>
        </div>
      </div>

      {/* Cascading Delay Prediction & Recovery (Signature Feature) */}
      <div className="glass-panel rounded-2xl p-5 space-y-4">
        <div className="flex flex-wrap items-center justify-between gap-3">
          <div>
            <h2 className="text-base font-semibold flex items-center gap-2">
              <GitBranch className="w-5 h-5 text-[#E6AA50]" /> Cascading Delay Prediction & Recovery (Topological Sort)
            </h2>
            <p className="text-xs text-[#A6B0AB] mt-0.5">{del.summary}</p>
          </div>
          <div className="flex items-center gap-2">
            <select
              value={delayFlight}
              onChange={(e) => setDelayFlight(e.target.value)}
              className="px-3 py-2 rounded-xl bg-black/40 border border-white/10 text-xs"
            >
              {(del.flights || []).map((f: any) => (
                <option key={f.flightId} value={f.flightId}>
                  {f.flightId} ({f.callsign}: {f.origin}→{f.destination})
                </option>
              ))}
            </select>
            <input
              type="number"
              min={10}
              max={150}
              value={delayMin}
              onChange={(e) => setDelayMin(Number(e.target.value))}
              className="w-20 px-2.5 py-2 rounded-xl bg-black/40 border border-white/10 text-xs font-mono"
            />
            <span className="text-xs text-[#A6B0AB]">min</span>
            <button
              disabled={busy}
              onClick={runDelaySim}
              className="flex items-center gap-1.5 px-3.5 py-2 rounded-xl text-xs font-medium bg-[#E6AA50]/20 border border-[#E6AA50]/45 hover:bg-[#E6AA50]/30 transition"
            >
              <Play className="w-3.5 h-3.5 text-[#E6AA50]" /> Simulate Disruption
            </button>
          </div>
        </div>

        {/* Before vs After Summary Banner */}
        <div className="grid grid-cols-1 sm:grid-cols-3 gap-3 text-xs font-mono">
          <div className="bg-black/25 rounded-xl p-3 border border-white/5">
            <div className="text-[#A6B0AB]">Topological Order (Kahn's BFS)</div>
            <div className="text-[#36B7AD] mt-1">{(del.topologicalOrder || []).join(' → ')}</div>
          </div>
          <div className="bg-black/25 rounded-xl p-3 border border-white/5">
            <div className="text-[#A6B0AB]">Total Network Delay (Before Recovery)</div>
            <div className="text-lg font-semibold text-[#E66B66] mt-0.5">
              {Math.round(del.totalDelayBeforeRecoveryMin || 0)} min
            </div>
          </div>
          <div className="bg-black/25 rounded-xl p-3 border border-white/5">
            <div className="text-[#A6B0AB]">Total Network Delay (After Recovery)</div>
            <div className="text-lg font-semibold text-[#42C783] mt-0.5">
              {Math.round(del.totalDelayAfterRecoveryMin || 0)} min
            </div>
          </div>
        </div>

        <div className="overflow-x-auto">
          <table className="w-full text-left text-xs font-mono">
            <thead className="text-[#A6B0AB] border-b border-white/10">
              <tr>
                <th className="py-2 px-2">Flight</th>
                <th className="py-2 px-2">Tail</th>
                <th className="py-2 px-2">Leg</th>
                <th className="py-2 px-2">Depends On →</th>
                <th className="py-2 px-2">Unrecovered Delay</th>
                <th className="py-2 px-2">Recovered Delay</th>
                <th className="py-2 px-2">Recovery Action</th>
              </tr>
            </thead>
            <tbody className="divide-y divide-white/[0.06]">
              {(del.flights || []).map((f: any) => (
                <tr key={f.flightId}>
                  <td className="py-2.5 px-2 font-semibold">{f.flightId} ({f.callsign})</td>
                  <td className="py-2.5 px-2 text-[#A6B0AB]">{f.aircraftTail}</td>
                  <td className="py-2.5 px-2">{f.origin} → {f.destination}</td>
                  <td className="py-2.5 px-2 text-[#A6B0AB]">{(f.dependentFlightIds || []).join(', ') || '—'}</td>
                  <td className="py-2.5 px-2 text-[#E66B66]">{Math.round(f.predictedArrivalDelayMin)} min</td>
                  <td className="py-2.5 px-2 text-[#42C783]">{Math.round(f.recoveredArrivalDelayMin)} min</td>
                  <td className="py-2.5 px-2 font-sans text-[#F0F0EC]/90">{f.recoveryAction}</td>
                </tr>
              ))}
            </tbody>
          </table>
        </div>
      </div>

      {/* Runway Scheduling Slots */}
      <div className="glass-panel rounded-2xl p-5 space-y-3">
        <h3 className="text-sm font-semibold flex items-center gap-2">
          <BarChart3 className="w-4 h-4 text-[#36B7AD]" /> Priority Queue Runway Slot Assignment (ISB Benchmark)
        </h3>
        <div className="grid grid-cols-1 sm:grid-cols-5 gap-2 text-xs font-mono">
          {(rwy.assignedSlots || []).map((s: any, i: number) => (
            <div key={i} className="bg-black/25 rounded-xl p-3 border border-white/5">
              <div className="font-semibold flex items-center justify-between">
                <span>{s.callsign}</span>
                {s.isEmergency && <span className="text-[10px] text-[#E66B66]">EMRG</span>}
              </div>
              <div className="text-[#36B7AD] text-[11px] mt-1">{s.runwayId}</div>
              <div className="text-[#A6B0AB] text-[11px]">Wait: {Math.round(s.delaySec)}s</div>
            </div>
          ))}
        </div>
      </div>
    </div>
  );
};
