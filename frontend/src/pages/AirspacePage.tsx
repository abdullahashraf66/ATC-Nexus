import React, { useEffect, useState } from 'react';
import { Layers, Scale, ShieldAlert } from 'lucide-react';
import type { Sector } from '../types';
import { api } from '../api';

interface Props {
  sectors: Sector[];
  onRefresh: () => void;
}

export const AirspacePage: React.FC<Props> = ({ sectors, onRefresh }) => {
  const [balanceResult, setBalanceResult] = useState<any>(null);
  const [busy, setBusy] = useState(false);

  useEffect(() => {
    api.getSectors().then((r) => setBalanceResult(r.lastLoadBalance)).catch(() => {});
  }, []);

  const handleBalance = async () => {
    setBusy(true);
    try {
      const res = await api.balanceAirspace();
      setBalanceResult(res);
      onRefresh();
    } finally {
      setBusy(false);
    }
  };

  return (
    <div className="space-y-4">
      <div className="glass-panel rounded-2xl p-5 flex flex-wrap items-center justify-between gap-3">
        <h2 className="text-lg font-semibold flex items-center gap-2">
          <Layers className="w-5 h-5 text-[#36B7AD]" /> Airspace Sectors & Load Balancer
        </h2>
        <button
          disabled={busy}
          onClick={handleBalance}
          className="flex items-center gap-2 px-4 py-2 rounded-xl text-xs font-medium bg-[#36B7AD]/20 border border-[#36B7AD]/40 hover:bg-[#36B7AD]/30 transition"
        >
          <Scale className="w-4 h-4 text-[#36B7AD]" />
          {busy ? 'Balancing...' : 'Run Airspace Load Balancer'}
        </button>
      </div>

      {balanceResult && balanceResult.summary && (
        <div className="glass-panel rounded-2xl p-4 border border-[#36B7AD]/30 text-xs space-y-2">
          <div className="font-semibold text-[#36B7AD]">Last Load Balancing Result: {balanceResult.summary}</div>
          {balanceResult.loadBefore && Object.keys(balanceResult.loadBefore).length > 0 && (
            <div className="grid grid-cols-2 sm:grid-cols-5 gap-2 pt-1 font-mono">
              {Object.keys(balanceResult.loadBefore).map((secId) => (
                <div key={secId} className="bg-black/25 rounded-lg p-2 border border-white/5">
                  <div className="text-[#A6B0AB] text-[10px]">{secId}</div>
                  <div>
                    Before: <span className="text-[#E6AA50]">{balanceResult.loadBefore[secId]}</span> → After:{' '}
                    <span className="text-[#42C783]">{balanceResult.loadAfter?.[secId] ?? balanceResult.loadBefore[secId]}</span>
                  </div>
                </div>
              ))}
            </div>
          )}
        </div>
      )}

      <div className="grid grid-cols-1 md:grid-cols-2 xl:grid-cols-3 gap-4">
        {sectors.map((sec) => {
          const pct = Math.min(100, Math.round(sec.loadRatio * 100));
          return (
            <div
              key={sec.id}
              className={`glass-panel rounded-2xl p-4 space-y-3 border ${
                sec.restricted
                  ? 'border-[#E66B66]/45'
                  : sec.overloaded
                  ? 'border-[#E6AA50]/45'
                  : 'border-white/10'
              }`}
            >
              <div className="flex items-center justify-between">
                <div>
                  <div className="font-mono font-semibold text-sm">{sec.id}</div>
                  <div className="text-xs text-[#A6B0AB]">{sec.name}</div>
                </div>
                {sec.overloaded && (
                  <span className="text-[10px] px-2 py-0.5 rounded-full bg-[#E6AA50]/20 text-[#E6AA50] font-medium">
                    OVERLOADED
                  </span>
                )}
                {sec.restricted && (
                  <span className="text-[10px] px-2 py-0.5 rounded-full bg-[#E66B66]/20 text-[#E66B66] font-medium flex items-center gap-1">
                    <ShieldAlert className="w-3 h-3" /> RESTRICTED
                  </span>
                )}
              </div>

              <div>
                <div className="flex justify-between text-xs mb-1">
                  <span className="text-[#A6B0AB]">Controller: {sec.controllerName}</span>
                  <span className="font-mono">
                    {sec.currentAircraftCount} / {sec.capacity} ({pct}%)
                  </span>
                </div>
                <div className="h-2 rounded-full bg-white/10 overflow-hidden">
                  <div
                    className={`h-full rounded-full transition-all ${
                      sec.overloaded ? 'bg-[#E66B66]' : pct > 75 ? 'bg-[#E6AA50]' : 'bg-[#42C783]'
                    }`}
                    style={{ width: `${pct}%` }}
                  />
                </div>
              </div>

              <div className="flex justify-between text-[11px] text-[#A6B0AB] font-mono">
                <span>Lat {sec.minLat.toFixed(1)}–{sec.maxLat.toFixed(1)}°</span>
                <span>Lon {sec.minLon.toFixed(1)}–{sec.maxLon.toFixed(1)}°</span>
              </div>
            </div>
          );
        })}
      </div>
    </div>
  );
};
