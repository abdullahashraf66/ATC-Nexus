import React, { useEffect, useState } from 'react';
import { Settings, RotateCcw } from 'lucide-react';
import { api } from '../api';
import { ConfirmModal } from '../components/ConfirmModal';

interface Props {
  onRefresh: () => void;
}

export const SettingsPage: React.FC<Props> = ({ onRefresh }) => {
  const [aircraftCount, setAircraftCount] = useState(120);
  const [seed, setSeed] = useState(42);
  const [speed, setSpeed] = useState(1.0);
  const [horizSep, setHorizSep] = useState(9.26);
  const [vertSep, setVertSep] = useState(1000);
  const [sessionId, setSessionId] = useState('');
  const [confirmOpen, setConfirmOpen] = useState(false);
  const [msg, setMsg] = useState<string | null>(null);

  useEffect(() => {
    api.getSimulationStatus().then((st) => {
      if (st.initialAircraftCount) setAircraftCount(st.initialAircraftCount);
      if (st.randomSeed !== undefined) setSeed(st.randomSeed);
      if (st.speedMultiplier) setSpeed(st.speedMultiplier);
      if (st.minHorizontalSepKm) setHorizSep(st.minHorizontalSepKm);
      if (st.minVerticalSepFt) setVertSep(st.minVerticalSepFt);
      if (st.sessionId) setSessionId(st.sessionId);
    }).catch(() => {});
  }, []);

  const applySpeed = async (val: number) => {
    setSpeed(val);
    await api.setSpeed(val);
    setMsg(`Simulation speed updated to ${val}x.`);
    onRefresh();
  };

  const applyReset = async () => {
    setConfirmOpen(false);
    await api.resetSim({
      initialAircraftCount: aircraftCount,
      randomSeed: seed,
      speedMultiplier: speed,
      minHorizontalSepKm: horizSep,
      minVerticalSepFt: vertSep,
    });
    const st = await api.getSimulationStatus();
    if (st.sessionId) setSessionId(st.sessionId);
    setMsg(`Simulation reset with ${aircraftCount} aircraft (deterministic seed=${seed}, new session=${st.sessionId || ''}).`);
    onRefresh();
  };

  return (
    <div className="space-y-4 max-w-3xl">
      <div className="glass-panel rounded-2xl p-5 space-y-4">
        <div className="flex items-center justify-between">
          <h2 className="text-lg font-semibold flex items-center gap-2">
            <Settings className="w-5 h-5 text-[#36B7AD]" /> Simulation Configuration
          </h2>
          {sessionId && (
            <span className="text-xs font-mono text-[#A6B0AB]">Session: {sessionId}</span>
          )}
        </div>

        <div className="grid grid-cols-1 sm:grid-cols-2 gap-4 text-xs">
          <label className="space-y-1">
            <span className="text-[#A6B0AB]">Initial Aircraft Count (10–250)</span>
            <input
              type="number"
              min={10}
              max={250}
              value={aircraftCount}
              onChange={(e) => setAircraftCount(Number(e.target.value))}
              className="w-full px-3 py-2 rounded-xl bg-black/40 border border-white/10 font-mono"
            />
          </label>
          <label className="space-y-1">
            <span className="text-[#A6B0AB]">Deterministic RNG Seed</span>
            <input
              type="number"
              value={seed}
              onChange={(e) => setSeed(Number(e.target.value))}
              className="w-full px-3 py-2 rounded-xl bg-black/40 border border-white/10 font-mono"
            />
          </label>
          <label className="space-y-1">
            <span className="text-[#A6B0AB]">Min Horizontal Separation (km)</span>
            <input
              type="number"
              step="0.5"
              value={horizSep}
              onChange={(e) => setHorizSep(Number(e.target.value))}
              className="w-full px-3 py-2 rounded-xl bg-black/40 border border-white/10 font-mono"
            />
          </label>
          <label className="space-y-1">
            <span className="text-[#A6B0AB]">Min Vertical Separation (ft)</span>
            <input
              type="number"
              step="100"
              value={vertSep}
              onChange={(e) => setVertSep(Number(e.target.value))}
              className="w-full px-3 py-2 rounded-xl bg-black/40 border border-white/10 font-mono"
            />
          </label>
        </div>

        <div className="space-y-1.5 text-xs">
          <div className="text-[#A6B0AB]">Simulation Speed Multiplier</div>
          <div className="flex gap-2">
            {[0.5, 1, 2, 4, 8].map((s) => (
              <button
                key={s}
                onClick={() => applySpeed(s)}
                className={`px-3 py-1.5 rounded-xl font-mono border transition ${
                  speed === s ? 'nav-active-pill text-[#F0F0EC]' : 'bg-white/5 border-white/10 text-[#A6B0AB]'
                }`}
              >
                {s}x
              </button>
            ))}
          </div>
        </div>

        <button
          onClick={() => setConfirmOpen(true)}
          className="flex items-center gap-2 px-4 py-2.5 rounded-xl text-xs font-medium bg-[#36B7AD]/20 border border-[#36B7AD]/45 hover:bg-[#36B7AD]/30 transition"
        >
          <RotateCcw className="w-4 h-4" /> Apply & Reset Simulation
        </button>

        {msg && <div className="text-xs text-[#42C783]">{msg}</div>}
      </div>

      <ConfirmModal
        open={confirmOpen}
        title="Apply Configuration & Reset Simulation?"
        message="This archives the current simulation session in SQLite and starts a new session using the updated aircraft count, RNG seed, and separation thresholds."
        confirmLabel="Apply & Start New Session"
        destructive={false}
        onCancel={() => setConfirmOpen(false)}
        onConfirm={applyReset}
      />
    </div>
  );
};
