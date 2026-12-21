import React, { useMemo, useState } from 'react';
import { Search, Route, AlertTriangle, Plus } from 'lucide-react';
import type { Aircraft } from '../types';
import { api } from '../api';

interface Props {
  flights: Aircraft[];
  onRefresh: () => void;
}

export const FlightQueuePage: React.FC<Props> = ({ flights, onRefresh }) => {
  const [query, setQuery] = useState('');
  const [statusFilter, setStatusFilter] = useState('ALL');
  const [sortBy, setSortBy] = useState<'callsign' | 'altitudeFt' | 'speedKts' | 'fuelPercent'>('callsign');
  const [busyId, setBusyId] = useState<string | null>(null);

  const filtered = useMemo(() => {
    return flights
      .filter((f) => {
        if (statusFilter !== 'ALL' && f.status !== statusFilter) return false;
        if (!query) return true;
        const q = query.toLowerCase();
        return (
          f.callsign.toLowerCase().includes(q) ||
          f.origin.toLowerCase().includes(q) ||
          f.destination.toLowerCase().includes(q) ||
          f.currentSectorId.toLowerCase().includes(q)
        );
      })
      .sort((a, b) => {
        if (sortBy === 'callsign') return a.callsign.localeCompare(b.callsign);
        return b[sortBy] - a[sortBy];
      });
  }, [flights, query, statusFilter, sortBy]);

  const handleAddTraffic = async () => {
    setBusyId('add');
    try {
      await api.generateTraffic(20);
      onRefresh();
    } finally {
      setBusyId(null);
    }
  };

  const handleReroute = async (id: string) => {
    setBusyId(id);
    try {
      await api.rerouteFlight(id, 'A*');
      onRefresh();
    } finally {
      setBusyId(null);
    }
  };

  const handleEmergency = async (id: string) => {
    setBusyId(id);
    try {
      await api.declareEmergency(id, 'LOW_FUEL');
      onRefresh();
    } finally {
      setBusyId(null);
    }
  };

  return (
    <div className="glass-panel rounded-2xl p-5 space-y-4">
      <div className="flex flex-wrap items-center justify-between gap-3">
        <h2 className="text-lg font-semibold">Flight Queue ({filtered.length} / {flights.length})</h2>
        <div className="flex flex-wrap items-center gap-2">
          <div className="relative">
            <Search className="w-4 h-4 text-[#A6B0AB] absolute left-3 top-2.5" />
            <input
              value={query}
              onChange={(e) => setQuery(e.target.value)}
              placeholder="Search callsign, airport, sector..."
              className="pl-9 pr-3 py-2 rounded-xl bg-black/30 border border-white/10 text-xs text-[#F0F0EC] focus:outline-none focus:border-[#36B7AD]"
            />
          </div>
          <select
            value={statusFilter}
            onChange={(e) => setStatusFilter(e.target.value)}
            className="px-3 py-2 rounded-xl bg-black/40 border border-white/10 text-xs text-[#F0F0EC]"
          >
            <option value="ALL">All Statuses</option>
            <option value="EN_ROUTE">EN_ROUTE</option>
            <option value="APPROACH">APPROACH</option>
            <option value="CLIMBING">CLIMBING</option>
            <option value="DESCENDING">DESCENDING</option>
            <option value="HOLDING">HOLDING</option>
            <option value="DIVERTED">DIVERTED</option>
            <option value="EMERGENCY">EMERGENCY</option>
          </select>
          <select
            value={sortBy}
            onChange={(e) => setSortBy(e.target.value as any)}
            className="px-3 py-2 rounded-xl bg-black/40 border border-white/10 text-xs text-[#F0F0EC]"
          >
            <option value="callsign">Sort: Callsign</option>
            <option value="altitudeFt">Sort: Altitude</option>
            <option value="speedKts">Sort: Speed</option>
            <option value="fuelPercent">Sort: Fuel</option>
          </select>
          <button
            disabled={busyId === 'add'}
            onClick={handleAddTraffic}
            className="flex items-center gap-1.5 px-3 py-2 rounded-xl text-xs font-medium bg-[#36B7AD]/20 border border-[#36B7AD]/40 hover:bg-[#36B7AD]/30 transition"
          >
            <Plus className="w-3.5 h-3.5" /> +20 Flights
          </button>
        </div>
      </div>

      <div className="overflow-x-auto max-h-[600px]">
        <table className="w-full text-left text-xs">
          <thead className="text-[#A6B0AB] border-b border-white/10 sticky top-0 bg-[#14201E]">
            <tr>
              <th className="py-2.5 px-3">Callsign</th>
              <th className="py-2.5 px-3">Type</th>
              <th className="py-2.5 px-3">Route</th>
              <th className="py-2.5 px-3">Status</th>
              <th className="py-2.5 px-3">Altitude</th>
              <th className="py-2.5 px-3">Speed</th>
              <th className="py-2.5 px-3">Sector</th>
              <th className="py-2.5 px-3">Fuel</th>
              <th className="py-2.5 px-3 text-right">Actions</th>
            </tr>
          </thead>
          <tbody className="divide-y divide-white/[0.06] font-mono">
            {filtered.slice(0, 120).map((f) => (
              <tr key={f.id} className="hover:bg-white/[0.03]">
                <td className="py-2.5 px-3 font-semibold text-[#F0F0EC]">
                  {f.callsign}
                  {f.hasConflict && <span className="ml-1.5 text-[10px] px-1.5 py-0.5 rounded bg-[#E66B66]/20 text-[#E66B66]">CONFLICT</span>}
                </td>
                <td className="py-2.5 px-3 text-[#A6B0AB]">{f.aircraftType}</td>
                <td className="py-2.5 px-3">{f.origin} → {f.destination}</td>
                <td className="py-2.5 px-3">
                  <span
                    className={`px-2 py-0.5 rounded-full text-[11px] ${
                      f.status === 'EMERGENCY' || f.emergency !== 'NONE'
                        ? 'bg-[#E66B66]/20 text-[#E66B66]'
                        : f.status === 'HOLDING'
                        ? 'bg-[#E6AA50]/20 text-[#E6AA50]'
                        : f.status === 'APPROACH'
                        ? 'bg-[#36B7AD]/20 text-[#36B7AD]'
                        : 'bg-[#42C783]/20 text-[#42C783]'
                    }`}
                  >
                    {f.status}
                  </span>
                </td>
                <td className="py-2.5 px-3">FL{f.flightLevel}</td>
                <td className="py-2.5 px-3">{Math.round(f.speedKts)} kts</td>
                <td className="py-2.5 px-3 text-[#A6B0AB]">{f.currentSectorId}</td>
                <td className="py-2.5 px-3">{Math.round(f.fuelPercent)}%</td>
                <td className="py-2.5 px-3 text-right">
                  <div className="inline-flex gap-1.5">
                    <button
                      disabled={busyId === f.id}
                      onClick={() => handleReroute(f.id)}
                      className="p-1.5 rounded-lg bg-white/5 hover:bg-[#36B7AD]/20 text-[#36B7AD]"
                      title="Reroute via A*"
                    >
                      <Route className="w-3.5 h-3.5" />
                    </button>
                    <button
                      disabled={busyId === f.id}
                      onClick={() => handleEmergency(f.id)}
                      className="p-1.5 rounded-lg bg-white/5 hover:bg-[#E66B66]/20 text-[#E66B66]"
                      title="Declare Low Fuel Emergency"
                    >
                      <AlertTriangle className="w-3.5 h-3.5" />
                    </button>
                  </div>
                </td>
              </tr>
            ))}
          </tbody>
        </table>
      </div>
    </div>
  );
};
