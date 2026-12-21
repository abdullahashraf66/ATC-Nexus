import React, { useEffect, useState } from 'react';
import { AlertTriangle, ShieldCheck } from 'lucide-react';
import type { Aircraft } from '../types';
import { api } from '../api';

interface Props {
  flights: Aircraft[];
  onRefresh: () => void;
}

export const EmergenciesPage: React.FC<Props> = ({ flights, onRefresh }) => {
  const [selectedFlightId, setSelectedFlightId] = useState(flights[0]?.id || 'AC-4');
  const [emergencyType, setEmergencyType] = useState('ENGINE_FAILURE');
  const [plans, setPlans] = useState<any[]>([]);
  const [busy, setBusy] = useState(false);

  const loadPlans = () => {
    api.getEmergencies().then((r) => setPlans(r.responsePlans || [])).catch(() => {});
  };

  useEffect(() => {
    loadPlans();
  }, [flights.length]);

  const handleDeclare = async () => {
    setBusy(true);
    try {
      await api.declareEmergency(selectedFlightId, emergencyType);
      loadPlans();
      onRefresh();
    } finally {
      setBusy(false);
    }
  };

  return (
    <div className="space-y-4">
      <div className="glass-panel rounded-2xl p-5 flex flex-wrap items-end justify-between gap-4">
        <h2 className="text-lg font-semibold flex items-center gap-2">
          <AlertTriangle className="w-5 h-5 text-[#E66B66]" /> Emergency Management & Diversion Engine
        </h2>
        <div className="flex flex-wrap items-center gap-2">
          <select
            value={selectedFlightId}
            onChange={(e) => setSelectedFlightId(e.target.value)}
            className="px-3 py-2 rounded-xl bg-black/40 border border-white/10 text-xs"
          >
            {flights.slice(0, 30).map((f) => (
              <option key={f.id} value={f.id}>
                {f.callsign} ({f.origin} → {f.destination})
              </option>
            ))}
          </select>
          <select
            value={emergencyType}
            onChange={(e) => setEmergencyType(e.target.value)}
            className="px-3 py-2 rounded-xl bg-black/40 border border-white/10 text-xs"
          >
            <option value="ENGINE_FAILURE">ENGINE_FAILURE</option>
            <option value="LOW_FUEL">LOW_FUEL</option>
            <option value="MEDICAL">MEDICAL</option>
            <option value="HYDRAULIC_FAILURE">HYDRAULIC_FAILURE</option>
            <option value="CABIN_EMERGENCY">CABIN_EMERGENCY</option>
            <option value="COMMUNICATION_FAILURE">COMMUNICATION_FAILURE</option>
          </select>
          <button
            disabled={busy}
            onClick={handleDeclare}
            className="px-4 py-2 rounded-xl text-xs font-medium bg-[#E66B66]/20 border border-[#E66B66]/50 text-[#F0F0EC] hover:bg-[#E66B66]/30 transition"
          >
            {busy ? 'Calculating...' : 'Declare Emergency & Divert'}
          </button>
        </div>
      </div>

      {plans.length === 0 ? (
        <div className="glass-panel rounded-2xl p-8 text-center text-xs text-[#A6B0AB]">
          No active emergency diversions yet. Declare an emergency above or run Scenario G from the Dashboard.
        </div>
      ) : (
        plans.slice().reverse().map((plan, idx) => (
          <div key={idx} className="glass-panel rounded-2xl p-5 space-y-3 border border-[#E66B66]/30">
            <div className="flex flex-wrap items-center justify-between gap-2">
              <div className="font-semibold text-sm flex items-center gap-2">
                <ShieldCheck className="w-4 h-4 text-[#42C783]" />
                {plan.callsign} — {plan.emergencyType} → Diverted to{' '}
                <span className="text-[#36B7AD] font-mono">{plan.selectedAirportCode}</span> (RWY {plan.assignedRunwayId})
              </div>
              <span className="text-xs font-mono text-[#E6AA50]">ETA {Math.round(plan.estimatedArrivalMin)} min</span>
            </div>
            <p className="text-xs text-[#A6B0AB]">{plan.summary}</p>

            <div className="overflow-x-auto">
              <table className="w-full text-left text-xs font-mono">
                <thead className="text-[#A6B0AB] border-b border-white/10">
                  <tr>
                    <th className="py-2 px-2">Rank</th>
                    <th className="py-2 px-2">Airport</th>
                    <th className="py-2 px-2">Distance</th>
                    <th className="py-2 px-2">Runways</th>
                    <th className="py-2 px-2">Max Length</th>
                    <th className="py-2 px-2">Weather</th>
                    <th className="py-2 px-2">ARFF</th>
                    <th className="py-2 px-2">Suitability Score</th>
                  </tr>
                </thead>
                <tbody className="divide-y divide-white/[0.06]">
                  {(plan.rankedAirports || []).map((c: any, i: number) => (
                    <tr key={c.airportCode} className={i === 0 ? 'bg-[#42C783]/10' : ''}>
                      <td className="py-2 px-2">#{i + 1}</td>
                      <td className="py-2 px-2 font-semibold">{c.airportCode} — {c.airportName}</td>
                      <td className="py-2 px-2">{Math.round(c.distanceKm)} km</td>
                      <td className="py-2 px-2">{c.availableRunways}</td>
                      <td className="py-2 px-2">{c.maxRunwayLengthM} m</td>
                      <td className="py-2 px-2">{Math.round(c.weatherSeverity * 100)}%</td>
                      <td className="py-2 px-2">Cat {c.emergencyServiceLevel}</td>
                      <td className="py-2 px-2 font-semibold text-[#36B7AD]">{c.suitabilityScore.toFixed(1)}</td>
                    </tr>
                  ))}
                </tbody>
              </table>
            </div>
          </div>
        ))
      )}
    </div>
  );
};
