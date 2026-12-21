import React, { useState } from 'react';
import { Building2, Wrench, Power, AlertTriangle, CheckCircle2 } from 'lucide-react';
import type { Airport } from '../types';
import { api } from '../api';
import { ConfirmModal } from '../components/ConfirmModal';

interface Props {
  airports: Airport[];
  onRefresh: () => void;
}

function getStatusBadge(status: string) {
  if (status === 'OPERATIONAL') {
    return { label: 'OPERATIONAL', cls: 'bg-[#42C783]/20 text-[#42C783] border-[#42C783]/35' };
  }
  if (status === 'PARTIALLY_OPERATIONAL') {
    return { label: 'PARTIALLY OPERATIONAL', cls: 'bg-[#E6AA50]/20 text-[#E6AA50] border-[#E6AA50]/40' };
  }
  if (status === 'CLOSED_NO_RUNWAYS') {
    return { label: 'NO OPERATIONAL RUNWAYS', cls: 'bg-[#E66B66]/20 text-[#E66B66] border-[#E66B66]/45' };
  }
  return { label: 'MANUALLY CLOSED', cls: 'bg-[#F43F5E]/20 text-[#F43F5E] border-[#F43F5E]/45' };
}

export const AirportsPage: React.FC<Props> = ({ airports, onRefresh }) => {
  const [busy, setBusy] = useState<string | null>(null);
  const [pendingClose, setPendingClose] = useState<Airport | null>(null);
  const [pendingLastRunway, setPendingLastRunway] = useState<{ ap: Airport; rwyId: string } | null>(null);
  const [feedback, setFeedback] = useState<{ type: 'ok' | 'err'; text: string } | null>(null);

  const executeToggleAirport = async (ap: Airport) => {
    if (busy !== null) return;
    setBusy(ap.code);
    setFeedback(null);
    try {
      const targetOpen = ap.manuallyClosed ? true : false;
      await api.setAirportStatus(ap.code, targetOpen, targetOpen ? '' : 'Manually closed by ATC operator');
      setFeedback({
        type: 'ok',
        text: targetOpen
          ? `${ap.code} manual closure lifted.`
          : `${ap.code} manually closed; inbound flights evaluated for diversion.`,
      });
      onRefresh();
    } catch (e) {
      setFeedback({ type: 'err', text: e instanceof Error ? e.message : 'Airport update failed' });
    } finally {
      setBusy(null);
    }
  };

  const executeToggleMaint = async (ap: Airport, rwyId: string, underMaint: boolean) => {
    if (busy !== null) return;
    setBusy(rwyId);
    setFeedback(null);
    try {
      await api.setRunwayMaintenance(rwyId, underMaint);
      setFeedback({
        type: 'ok',
        text: underMaint
          ? `Runway ${rwyId} placed under maintenance (${ap.code} availability updated).`
          : `Runway ${rwyId} reopened (${ap.code} availability updated).`,
      });
      onRefresh();
    } catch (e) {
      setFeedback({ type: 'err', text: e instanceof Error ? e.message : 'Runway update failed' });
    } finally {
      setBusy(null);
    }
  };

  const handleMaintClick = (ap: Airport, rwyId: string, currentlyUnderMaint: boolean) => {
    // If closing the LAST operational runway at this airport, ask confirmation first!
    if (!currentlyUnderMaint && ap.availableRunways === 1 && !ap.manuallyClosed) {
      setPendingLastRunway({ ap, rwyId });
      return;
    }
    executeToggleMaint(ap, rwyId, !currentlyUnderMaint);
  };

  return (
    <div className="space-y-4">
      <div className="glass-panel rounded-2xl p-4 flex flex-wrap items-center justify-between gap-2">
        <h2 className="text-lg font-semibold">Multi-Airport Network & Runway Maintenance</h2>
        {feedback && (
          <div className={`text-xs px-3 py-1.5 rounded-xl border flex items-center gap-1.5 ${
            feedback.type === 'ok'
              ? 'bg-[#42C783]/15 border-[#42C783]/35 text-[#42C783]'
              : 'bg-[#E66B66]/15 border-[#E66B66]/40 text-[#E66B66]'
          }`}>
            {feedback.type === 'ok' ? <CheckCircle2 className="w-3.5 h-3.5" /> : <AlertTriangle className="w-3.5 h-3.5" />}
            <span>{feedback.text}</span>
          </div>
        )}
      </div>

      <div className="grid grid-cols-1 md:grid-cols-2 gap-4">
        {airports.map((ap) => {
          const badge = getStatusBadge(ap.operationalStatus || (ap.open ? 'OPERATIONAL' : 'CLOSED_MANUAL'));
          return (
            <div key={ap.code} className="glass-panel rounded-2xl p-5 space-y-3">
              <div className="flex items-start justify-between gap-2">
                <div className="flex items-center gap-3">
                  <div className={`w-10 h-10 rounded-xl flex items-center justify-center font-mono font-bold text-sm ${
                    ap.open ? 'bg-[#36B7AD]/20 text-[#36B7AD]' : 'bg-[#E66B66]/20 text-[#E66B66]'
                  }`}>
                    {ap.code}
                  </div>
                  <div>
                    <div className="font-semibold text-sm flex flex-wrap items-center gap-2">
                      <Building2 className="w-3.5 h-3.5 text-[#A6B0AB]" /> {ap.name}
                      <span className={`text-[10px] font-mono px-2 py-0.5 rounded-full border ${badge.cls}`}>
                        {badge.label}
                      </span>
                      {ap.isProtectedEmergencyHub && (
                        <span className="text-[10px] font-mono px-2 py-0.5 rounded-full border bg-[#36B7AD]/20 text-[#36B7AD] border-[#36B7AD]/45">
                          PROTECTED_EMERGENCY_HUB
                        </span>
                      )}
                    </div>
                    <div className="text-xs text-[#A6B0AB]">
                      {ap.city} · ARFF Cat {ap.emergencyServiceLevel} · Capacity {ap.capacity}
                    </div>
                  </div>
                </div>

                <button
                  disabled={busy !== null}
                  onClick={() => (!ap.manuallyClosed ? setPendingClose(ap) : executeToggleAirport(ap))}
                  className={`flex items-center gap-1.5 px-3 py-1.5 rounded-xl text-xs font-medium border transition shrink-0 disabled:opacity-50 ${
                    !ap.manuallyClosed
                      ? 'bg-[#E66B66]/15 border-[#E66B66]/40 text-[#E66B66] hover:bg-[#E66B66]/25'
                      : 'bg-[#42C783]/15 border-[#42C783]/40 text-[#42C783] hover:bg-[#42C783]/25'
                  }`}
                >
                  <Power className="w-3.5 h-3.5" /> {ap.manuallyClosed ? 'Reopen Airport' : 'Close Airport'}
                </button>
              </div>

              {!ap.open && ap.unavailabilityReason && (
                <div className="text-xs px-3 py-2 rounded-xl bg-[#E66B66]/12 border border-[#E66B66]/30 text-[#E66B66] flex items-center gap-2">
                  <AlertTriangle className="w-4 h-4 shrink-0" />
                  <span>{ap.unavailabilityReason}</span>
                </div>
              )}

              <div className="grid grid-cols-5 gap-2 text-center text-xs bg-black/25 rounded-xl p-2.5 border border-white/5">
                <div>
                  <div className="text-[#A6B0AB]">Inbound</div>
                  <div className="font-mono text-sm font-semibold text-[#42C783]">{ap.activeInboundCount}</div>
                </div>
                <div>
                  <div className="text-[#A6B0AB]">Outbound</div>
                  <div className="font-mono text-sm font-semibold text-[#36B7AD]">{ap.activeOutboundCount}</div>
                </div>
                <div>
                  <div className="text-[#A6B0AB]">Scheduled</div>
                  <div className="font-mono text-sm font-semibold text-[#E6AA50]">{ap.scheduledOutboundCount ?? 0}</div>
                </div>
                <div>
                  <div className="text-[#A6B0AB]">Landed</div>
                  <div className="font-mono text-sm font-semibold">{ap.totalArrivals}</div>
                </div>
                <div>
                  <div className="text-[#A6B0AB]">Runways</div>
                  <div className="font-mono text-sm font-semibold">{ap.availableRunways}/{ap.runways.length}</div>
                </div>
              </div>

              <div className="space-y-2">
                {ap.runways.map((rwy) => (
                  <div
                    key={rwy.id}
                    className="glass-card flex items-center justify-between px-3 py-2.5 rounded-xl text-xs"
                  >
                    <div>
                      <div className="font-mono font-semibold text-[#F0F0EC] flex items-center gap-2">
                        <span>RWY {rwy.name}</span>
                        <span className="text-[#A6B0AB] font-normal">({rwy.lengthMeters}m)</span>
                        <span className={`text-[10px] px-1.5 py-0.5 rounded ${
                          rwy.operational
                            ? 'bg-[#42C783]/20 text-[#42C783]'
                            : 'bg-[#E6AA50]/20 text-[#E6AA50]'
                        }`}>
                          {rwy.operational ? 'OPEN' : rwy.closedByNotam ? 'NOTAM CLOSED' : 'MAINTENANCE'}
                        </span>
                      </div>
                      <div className="text-[11px] text-[#A6B0AB]">
                        {rwy.operational
                          ? `${rwy.occupancies.length} reserved occupancy interval(s)`
                          : rwy.closedByNotam
                          ? 'Unavailable due to active NOTAM restriction'
                          : 'Unavailable — excluded from runway scheduler'}
                      </div>
                    </div>
                    <button
                      disabled={busy !== null}
                      onClick={() => handleMaintClick(ap, rwy.id, rwy.underMaintenance)}
                      className={`flex items-center gap-1 px-2.5 py-1.5 rounded-lg border text-[11px] transition disabled:opacity-50 ${
                        rwy.underMaintenance
                          ? 'bg-[#42C783]/15 border-[#42C783]/35 text-[#42C783] hover:bg-[#42C783]/25'
                          : 'bg-[#E6AA50]/15 border-[#E6AA50]/35 text-[#E6AA50] hover:bg-[#E6AA50]/25'
                      }`}
                    >
                      <Wrench className="w-3 h-3" /> {rwy.underMaintenance ? 'Reopen Runway' : 'Close for Maint'}
                    </button>
                  </div>
                ))}
              </div>
            </div>
          );
        })}
      </div>

      <ConfirmModal
        open={pendingClose !== null}
        title={`Manually Close Airport ${pendingClose?.code || ''}?`}
        message={`Manually closing ${pendingClose?.name || ''} will mark it CLOSED_MANUAL and automatically divert all ${pendingClose?.activeInboundCount || 0} active inbound flight(s). Reopening a runway will NOT override manual closure until you explicitly reopen the airport.`}
        confirmLabel="Close Airport & Divert Traffic"
        onCancel={() => setPendingClose(null)}
        onConfirm={() => {
          const ap = pendingClose;
          setPendingClose(null);
          if (ap) executeToggleAirport(ap);
        }}
      />

      <ConfirmModal
        open={pendingLastRunway !== null}
        title={`Close Last Operational Runway (${pendingLastRunway?.rwyId || ''})?`}
        message={`This is the last usable runway at ${pendingLastRunway?.ap.code || ''}. Placing it under maintenance will automatically set ${pendingLastRunway?.ap.code || ''} to NO OPERATIONAL RUNWAYS and divert ${pendingLastRunway?.ap.activeInboundCount || 0} inbound flight(s).`}
        confirmLabel="Close Runway & Auto-Divert"
        onCancel={() => setPendingLastRunway(null)}
        onConfirm={() => {
          const item = pendingLastRunway;
          setPendingLastRunway(null);
          if (item) executeToggleMaint(item.ap, item.rwyId, true);
        }}
      />
    </div>
  );
};
