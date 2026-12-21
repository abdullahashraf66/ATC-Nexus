import React, { useState } from 'react';
import { CloudLightning, Wind, Eye } from 'lucide-react';
import type { WeatherZone } from '../types';
import { api } from '../api';

interface Props {
  weather: WeatherZone[];
  onRefresh: () => void;
}

export const WeatherPage: React.FC<Props> = ({ weather, onRefresh }) => {
  const [busyId, setBusyId] = useState<string | null>(null);

  const handleToggle = async (w: WeatherZone) => {
    setBusyId(w.id);
    try {
      await api.toggleWeather(w.id, !w.active);
      onRefresh();
    } finally {
      setBusyId(null);
    }
  };

  return (
    <div className="space-y-4">
      <div className="glass-panel rounded-2xl p-5">
        <h2 className="text-lg font-semibold flex items-center gap-2">
          <CloudLightning className="w-5 h-5 text-[#E6AA50]" /> Simulated Aviation Weather Engine
        </h2>
      </div>

      <div className="grid grid-cols-1 md:grid-cols-2 gap-4">
        {weather.map((w) => (
          <div key={w.id} className="glass-panel rounded-2xl p-5 space-y-3">
            <div className="flex items-start justify-between">
              <div>
                <div className="font-semibold text-sm flex flex-wrap items-center gap-2">
                  <span>{w.name}</span>
                  <span className="text-[10px] font-mono px-2 py-0.5 rounded-full bg-white/10 text-[#A6B0AB]">
                    {w.lifecycleStatus || (w.active ? 'ACTIVE' : 'EXPIRED')}
                  </span>
                  {w.active && w.enforcement && (
                    <span className={`text-[10px] font-mono px-2 py-0.5 rounded-full ${
                      w.enforcement === 'PROHIBITED'
                        ? 'bg-[#F43F5E]/20 text-[#F43F5E]'
                        : w.enforcement === 'AVOID'
                        ? 'bg-[#E6AA50]/20 text-[#E6AA50]'
                        : 'bg-[#36B7AD]/20 text-[#36B7AD]'
                    }`}>
                      {w.enforcement}
                    </span>
                  )}
                </div>
                <div className="text-xs text-[#A6B0AB] font-mono">
                  {w.type} · Near {w.nearestAirportCode} · Radius {w.radiusKm} km · {w.dataSource || 'SIMULATED'}
                </div>
                <div className="text-[11px] font-mono text-[#A6B0AB] mt-0.5">
                  Valid: T+{Math.round(w.startTimeSec ?? 0)}s → T+{Math.round(w.endTimeSec ?? 3600)}s
                  {w.active && typeof w.timeRemainingSec === 'number' && (
                    <span className="text-[#36B7AD] ml-2">
                      ({Math.max(0, Math.round(w.timeRemainingSec / 60))} min remaining)
                    </span>
                  )}
                </div>
                {w.operationalEffect && (
                  <div className="text-[11px] text-[#F0F0EC]/80 mt-0.5">{w.operationalEffect}</div>
                )}
              </div>
              <button
                disabled={busyId === w.id}
                onClick={() => handleToggle(w)}
                className={`px-3 py-1.5 rounded-xl text-xs font-medium border transition ${
                  w.active
                    ? 'bg-[#E6AA50]/20 border-[#E6AA50]/45 text-[#E6AA50]'
                    : 'bg-white/5 border-white/15 text-[#A6B0AB]'
                }`}
              >
                {w.active ? 'Active (Disable)' : 'Inactive (Activate)'}
              </button>
            </div>

            <div className="grid grid-cols-3 gap-2 text-xs font-mono">
              <div className="bg-black/25 rounded-xl p-2.5 border border-white/5">
                <div className="text-[#A6B0AB] flex items-center gap-1"><Wind className="w-3 h-3" /> Wind</div>
                <div className="mt-0.5">{w.windSpeedKts} kts @ {w.windDirectionDeg}°</div>
              </div>
              <div className="bg-black/25 rounded-xl p-2.5 border border-white/5">
                <div className="text-[#A6B0AB] flex items-center gap-1"><Eye className="w-3 h-3" /> Visibility</div>
                <div className="mt-0.5">{w.visibilityKm} km</div>
              </div>
              <div className="bg-black/25 rounded-xl p-2.5 border border-white/5">
                <div className="text-[#A6B0AB]">Severity</div>
                <div className="mt-0.5 text-[#E6AA50]">{Math.round(w.severity * 100)}%</div>
              </div>
            </div>
          </div>
        ))}
      </div>
    </div>
  );
};
