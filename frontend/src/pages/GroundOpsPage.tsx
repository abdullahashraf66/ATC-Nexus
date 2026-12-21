import React, { useEffect, useState } from 'react';
import { Truck, ShieldAlert, CheckCircle2, XCircle, Flame } from 'lucide-react';
import { api } from '../api';

interface Props {
  onRefresh: () => void;
}

export const GroundOpsPage: React.FC<Props> = ({ onRefresh }) => {
  const [ground, setGround] = useState<any>({ vehicles: [], clearanceDecisions: [], taxiwayNodes: [] });
  const [busy, setBusy] = useState(false);

  const load = () => {
    api.getGround().then(setGround).catch(() => {});
  };

  useEffect(() => {
    load();
  }, []);

  const runFireBrigadeDemo = async () => {
    setBusy(true);
    try {
      await api.testRunwayIncursion();
      load();
      onRefresh();
    } finally {
      setBusy(false);
    }
  };

  const dispatchVehicle = async (vehicleId: string, targetNode: string) => {
    setBusy(true);
    try {
      await api.dispatchGroundVehicle(vehicleId, targetNode);
      load();
      onRefresh();
    } finally {
      setBusy(false);
    }
  };

  return (
    <div className="space-y-4">
      {/* Runway Surface Conflict Guard Header */}
      <div className="glass-panel rounded-2xl p-5 border border-[#E66B66]/35 flex flex-wrap items-center justify-between gap-4">
        <h2 className="text-lg font-semibold flex items-center gap-2">
          <ShieldAlert className="w-5 h-5 text-[#E66B66]" /> Runway Surface Conflict Guard & Ground Movement
        </h2>
        <button
          disabled={busy}
          onClick={runFireBrigadeDemo}
          className="flex items-center gap-2 px-4 py-2.5 rounded-xl text-xs font-semibold bg-[#E66B66]/20 border border-[#E66B66]/50 text-[#F0F0EC] hover:bg-[#E66B66]/30 transition"
        >
          <Flame className="w-4 h-4 text-[#E66B66]" />
          {busy ? 'Testing...' : 'Test Runway Conflict: Landing vs Fire Brigade Crossing'}
        </button>
      </div>

      {/* Ground Vehicles */}
      <div className="grid grid-cols-1 md:grid-cols-2 gap-4">
        {(ground.vehicles || []).map((v: any) => (
          <div key={v.id} className="glass-panel rounded-2xl p-4 space-y-3">
            <div className="flex items-center justify-between">
              <div className="flex items-center gap-2.5">
                <div className="w-9 h-9 rounded-xl bg-white/10 flex items-center justify-center">
                  <Truck className="w-4 h-4 text-[#E6AA50]" />
                </div>
                <div>
                  <div className="font-mono font-semibold text-sm">{v.callsign}</div>
                  <div className="text-xs text-[#A6B0AB]">{v.type} · {v.airportCode} · At {v.currentNode}</div>
                </div>
              </div>
              <span
                className={`text-[11px] font-mono px-2.5 py-0.5 rounded-full ${
                  v.status === 'HOLDING_SHORT' || v.status === 'BLOCKED'
                    ? 'bg-[#E66B66]/20 text-[#E66B66]'
                    : v.status === 'CROSSING'
                    ? 'bg-[#E6AA50]/20 text-[#E6AA50]'
                    : 'bg-[#42C783]/20 text-[#42C783]'
                }`}
              >
                {v.status}
              </span>
            </div>

            <div className="text-xs text-[#F0F0EC]/90 bg-black/25 rounded-xl p-2.5 border border-white/5">
              {v.lastClearanceMessage}
            </div>

            {v.assignedTaxiRoute && v.assignedTaxiRoute.length > 0 && (
              <div className="text-[11px] font-mono text-[#36B7AD]">
                Taxi Route: {v.assignedTaxiRoute.join(' → ')}
              </div>
            )}

            <div className="flex gap-2">
              <button
                disabled={busy}
                onClick={() => dispatchVehicle(v.id, 'SOUTH-APRON')}
                className="px-3 py-1.5 rounded-lg text-xs bg-[#E6AA50]/15 border border-[#E6AA50]/35 hover:bg-[#E6AA50]/25 transition"
              >
                Request Crossing → SOUTH-APRON
              </button>
              <button
                disabled={busy}
                onClick={() => dispatchVehicle(v.id, 'STAND-A1')}
                className="px-3 py-1.5 rounded-lg text-xs bg-white/10 border border-white/15 hover:bg-white/15 transition"
              >
                Route → STAND-A1
              </button>
            </div>
          </div>
        ))}
      </div>

      {/* Airport Emergency Ground Staff (ARFF / Medical / Ops Safety) */}
      <div className="glass-panel rounded-2xl p-5 space-y-3">
        <div className="flex items-center justify-between">
          <h3 className="text-sm font-semibold">Airport Emergency Ground Staff (ARFF / Medical / Ops)</h3>
          <span className="text-[11px] font-mono text-[#A6B0AB]">
            {(ground.emergencyTeams || []).filter((t: any) => t.status !== 'AVAILABLE').length} Dispatched / {(ground.emergencyTeams || []).length} Total Teams
          </span>
        </div>
        <div className="grid grid-cols-1 md:grid-cols-3 gap-2.5">
          {(ground.emergencyTeams || []).slice(0, 12).map((t: any) => (
            <div key={t.teamId} className="bg-black/25 rounded-xl p-3 border border-white/10 text-xs space-y-1">
              <div className="flex items-center justify-between">
                <span className="font-mono font-semibold text-[#F0F0EC]">{t.teamId}</span>
                <span className={`text-[10px] font-mono px-2 py-0.5 rounded-full ${
                  t.status === 'AVAILABLE'
                    ? 'bg-[#42C783]/20 text-[#42C783]'
                    : 'bg-[#F43F5E]/20 text-[#F43F5E]'
                }`}>
                  {t.status}
                </span>
              </div>
              <div className="text-[11px] text-[#A6B0AB] font-mono">
                {t.airportCode} · {t.role} ({t.personnelCount} staff)
              </div>
              {t.assignedCallsign ? (
                <div className="text-[11px] text-[#E6AA50] font-mono">
                  Assigned: {t.assignedCallsign} ({t.emergencyType})
                </div>
              ) : (
                <div className="text-[11px] text-[#A6B0AB]/80 truncate">{t.equipmentSummary}</div>
              )}
            </div>
          ))}
        </div>
      </div>

      {/* Clearance Decision Audit Log */}
      <div className="glass-panel rounded-2xl p-5 space-y-3">
        <h3 className="text-sm font-semibold">Runway Clearance Decisions (Conflict Guard Log)</h3>
        {(ground.clearanceDecisions || []).length === 0 ? (
          <div className="text-xs text-[#A6B0AB]">
            No clearance decisions recorded yet. Run a runway crossing test above to inspect conflict-guard verification.
          </div>
        ) : (
          <div className="space-y-2">
            {(ground.clearanceDecisions || []).slice().reverse().map((d: any, i: number) => (
              <div
                key={i}
                className={`p-3.5 rounded-xl border text-xs flex items-start gap-3 ${
                  d.granted
                    ? 'bg-[#42C783]/10 border-[#42C783]/30'
                    : 'bg-[#E66B66]/10 border-[#E66B66]/35'
                }`}
              >
                {d.granted ? (
                  <CheckCircle2 className="w-4 h-4 text-[#42C783] shrink-0 mt-0.5" />
                ) : (
                  <XCircle className="w-4 h-4 text-[#E66B66] shrink-0 mt-0.5" />
                )}
                <div className="space-y-0.5">
                  <div className="font-semibold font-mono">
                    [{d.granted ? 'CLEARED' : 'BLOCKED'}] {d.actorLabel} on {d.runwayId} ({d.activity})
                  </div>
                  <div className="text-[#F0F0EC]/90">{d.reason}</div>
                  {!d.granted && (
                    <div className="text-[#36B7AD] font-mono">
                      Safe Alternative Window: T+{Math.round(d.suggestedSafeStartSec)}s – T+{Math.round(d.suggestedSafeEndSec)}s
                    </div>
                  )}
                </div>
              </div>
            ))}
          </div>
        )}
      </div>
    </div>
  );
};
