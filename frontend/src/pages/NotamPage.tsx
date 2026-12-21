import React, { useEffect, useState } from 'react';
import { FileWarning, Plus } from 'lucide-react';
import type { Notam } from '../types';
import { api } from '../api';

interface Props {
  onRefresh: () => void;
}

export const NotamPage: React.FC<Props> = ({ onRefresh }) => {
  const [notams, setNotams] = useState<Notam[]>([]);
  const [category, setCategory] = useState('TEMPORARY_RESTRICTED_AREA');
  const [enforcement, setEnforcement] = useState<'PROHIBITED' | 'AVOID' | 'CAUTION'>('PROHIBITED');
  const [targetId, setTargetId] = useState('WP_CTR');
  const [description, setDescription] = useState('Temporary airspace restriction');
  const [severity, setSeverity] = useState('HIGH');
  const [busy, setBusy] = useState(false);

  const load = () => {
    api.getNotams().then((r) => setNotams(r.notams || [])).catch(() => {});
  };

  useEffect(() => {
    load();
  }, []);

  const handleCreate = async (e: React.FormEvent) => {
    e.preventDefault();
    setBusy(true);
    try {
      await api.createNotam({ category, enforcement, targetId, description, severity });
      load();
      onRefresh();
    } finally {
      setBusy(false);
    }
  };

  const toggleNotam = async (n: Notam) => {
    await api.setNotamActive(n.id, !n.active);
    load();
    onRefresh();
  };

  return (
    <div className="space-y-4">
      <div className="glass-panel rounded-2xl p-5">
        <h2 className="text-lg font-semibold flex items-center gap-2">
          <FileWarning className="w-5 h-5 text-[#E6AA50]" /> NOTAM Management System
        </h2>

        <form onSubmit={handleCreate} className="grid grid-cols-1 md:grid-cols-6 gap-2.5 mt-4">
          <select
            value={enforcement}
            onChange={(e) => setEnforcement(e.target.value as any)}
            className="px-3 py-2 rounded-xl bg-black/40 border border-white/10 text-xs font-mono"
          >
            <option value="PROHIBITED">PROHIBITED (No Entry)</option>
            <option value="AVOID">AVOID (Severe Hazard)</option>
            <option value="CAUTION">CAUTION (Advisory)</option>
          </select>
          <select
            value={category}
            onChange={(e) => setCategory(e.target.value)}
            className="px-3 py-2 rounded-xl bg-black/40 border border-white/10 text-xs"
          >
            <option value="TEMPORARY_RESTRICTED_AREA">TEMPORARY_RESTRICTED_AREA</option>
            <option value="AIRSPACE_RESTRICTION">AIRSPACE_RESTRICTION</option>
            <option value="RUNWAY_CLOSURE">RUNWAY_CLOSURE</option>
            <option value="RUNWAY_MAINTENANCE">RUNWAY_MAINTENANCE</option>
            <option value="NAVAID_UNAVAILABLE">NAVAID_UNAVAILABLE</option>
          </select>
          <select
            value={targetId}
            onChange={(e) => setTargetId(e.target.value)}
            className="px-3 py-2 rounded-xl bg-black/40 border border-white/10 text-xs font-mono"
          >
            <option value="WP_CTR">WP_CTR (Central Indus)</option>
            <option value="WP_EAST">WP_EAST (Ravi Corridor)</option>
            <option value="WP_THAR">WP_THAR (Thar Bypass)</option>
            <option value="WP_WEST">WP_WEST (Sulaiman Fix)</option>
            <option value="ISB-28L">ISB-28L (Runway)</option>
            <option value="LHE-36L">LHE-36L (Runway)</option>
            <option value="SEC-NORTH">SEC-NORTH (Sector)</option>
          </select>
          <input
            value={description}
            onChange={(e) => setDescription(e.target.value)}
            placeholder="Operational NOTAM description..."
            className="md:col-span-2 px-3 py-2 rounded-xl bg-black/40 border border-white/10 text-xs"
            required
          />
          <button
            disabled={busy}
            type="submit"
            className="flex items-center justify-center gap-1.5 px-4 py-2 rounded-xl text-xs font-medium bg-[#E6AA50]/20 border border-[#E6AA50]/45 hover:bg-[#E6AA50]/30 transition"
          >
            <Plus className="w-4 h-4 text-[#E6AA50]" /> Publish NOTAM
          </button>
        </form>
      </div>

      <div className="space-y-2.5">
        {notams.map((n) => {
          const enfCls =
            n.enforcement === 'PROHIBITED'
              ? 'bg-[#F43F5E]/20 text-[#F43F5E]'
              : n.enforcement === 'AVOID'
              ? 'bg-[#E6AA50]/20 text-[#E6AA50]'
              : 'bg-[#36B7AD]/20 text-[#36B7AD]';
          return (
            <div key={n.id} className="glass-panel rounded-2xl p-4 flex flex-wrap items-center justify-between gap-3">
              <div className="space-y-1">
                <div className="flex flex-wrap items-center gap-2">
                  <span className="font-mono text-xs font-semibold text-[#36B7AD]">{n.id}</span>
                  <span className="text-[10px] font-mono px-2 py-0.5 rounded-full bg-white/10 text-[#F0F0EC]">
                    {n.lifecycleStatus || (n.active ? 'ACTIVE' : 'INACTIVE')}
                  </span>
                  <span className={`text-[10px] font-mono px-2 py-0.5 rounded-full font-semibold ${enfCls}`}>
                    {n.enforcement || 'PROHIBITED'}
                  </span>
                  <span className="text-[11px] px-2 py-0.5 rounded-full bg-white/10 font-mono">{n.targetId}</span>
                  <span className="text-[11px] text-[#A6B0AB]">{n.category}</span>
                </div>
                <div className="text-sm text-[#F0F0EC]">{n.description}</div>
                <div className="text-[11px] font-mono text-[#A6B0AB]">
                  Issuer: {n.issuer || 'PCAA-AIS (SIMULATED)'} · Effective: T+{Math.round(n.startTimeSec)}s → T+{Math.round(n.endTimeSec)}s
                  {n.active && typeof n.timeRemainingSec === 'number' && (
                    <span className="text-[#36B7AD] ml-2">
                      ({Math.max(0, Math.round(n.timeRemainingSec / 60))} min remaining)
                    </span>
                  )}
                </div>
              </div>
              <button
                onClick={() => toggleNotam(n)}
                className={`px-3.5 py-1.5 rounded-xl text-xs font-medium border transition ${
                  n.active
                    ? 'bg-[#E66B66]/20 border-[#E66B66]/45 text-[#E66B66]'
                    : 'bg-[#42C783]/15 border-[#42C783]/40 text-[#42C783]'
                }`}
              >
                {n.active ? 'Active (Deactivate)' : 'Inactive (Activate)'}
              </button>
            </div>
          );
        })}
      </div>
    </div>
  );
};
