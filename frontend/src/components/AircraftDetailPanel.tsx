import React, { useEffect, useState } from 'react';
import {
  X,
  Route,
  AlertTriangle,
  Fuel,
  Compass,
  Navigation,
  CheckCircle2,
  Info,
  Loader2,
  ShieldAlert,
  CloudLightning,
  Clock,
} from 'lucide-react';
import type { Aircraft, EmergencyResponse, FuelDiversionCandidate, RerouteResponse } from '../types';
import { api } from '../api';
import { EmergencyModal } from './EmergencyModal';

interface AircraftDetailPanelProps {
  aircraft: Aircraft;
  onClose: () => void;
  onActionComplete: () => void;
}

export const AircraftDetailPanel: React.FC<AircraftDetailPanelProps> = ({
  aircraft,
  onClose,
  onActionComplete,
}) => {
  const [routeMode, setRouteMode] = useState<'alternative' | 'optimal'>('alternative');
  const [targetDest, setTargetDest] = useState<string>('');
  const [busyAction, setBusyAction] = useState<'astar' | 'dijkstra' | 'emergency' | 'fuel' | 'inspect' | null>(null);
  const [rerouteFeedback, setRerouteFeedback] = useState<RerouteResponse | null>(null);
  const [emergencyPlan, setEmergencyPlan] = useState<EmergencyResponse | null>(null);
  const [inspectedCandidates, setInspectedCandidates] = useState<FuelDiversionCandidate[] | null>(null);
  const [errorMsg, setErrorMsg] = useState<string | null>(null);
  const [emergModalOpen, setEmergModalOpen] = useState(false);

  // Clear previous aircraft's command feedback whenever selection switches to another aircraft ID
  useEffect(() => {
    setRerouteFeedback(null);
    setEmergencyPlan(null);
    setInspectedCandidates(null);
    setErrorMsg(null);
    setEmergModalOpen(false);
    setTargetDest('');
  }, [aircraft.id]);

  const handleInspectCandidates = async () => {
    if (busyAction !== null) return;
    setBusyAction('inspect');
    setErrorMsg(null);
    try {
      const res = await api.getDiversionCandidates(aircraft.id);
      setInspectedCandidates(res.candidates || []);
    } catch (e) {
      setErrorMsg(e instanceof Error ? e.message : 'Failed to evaluate diversion candidates');
    } finally {
      setBusyAction(null);
    }
  };

  const handleReroute = async (algo: 'A*' | 'Dijkstra') => {
    if (busyAction !== null) return;
    setBusyAction(algo === 'A*' ? 'astar' : 'dijkstra');
    setErrorMsg(null);
    setEmergencyPlan(null);
    try {
      const res = (await api.rerouteFlight(aircraft.id, algo, routeMode, targetDest, true)) as RerouteResponse;
      setRerouteFeedback(res);
      onActionComplete();
    } catch (e) {
      setErrorMsg(e instanceof Error ? e.message : 'Reroute request failed');
      onActionComplete();
    } finally {
      setBusyAction(null);
    }
  };

  const handleSimulateLowFuel = async () => {
    if (busyAction !== null) return;
    setBusyAction('fuel');
    setErrorMsg(null);
    try {
      await api.setAircraftFuel(aircraft.id, 16);
      onActionComplete();
    } catch (e) {
      setErrorMsg(e instanceof Error ? e.message : 'Fuel simulation failed');
    } finally {
      setBusyAction(null);
    }
  };

  const executeEmergency = async (type: string, description: string) => {
    if (busyAction !== null) return;
    setBusyAction('emergency');
    setErrorMsg(null);
    setRerouteFeedback(null);
    try {
      const res = (await api.declareEmergency(aircraft.id, type, description)) as EmergencyResponse;
      setEmergencyPlan(res);
      setEmergModalOpen(false);
      onActionComplete();
    } catch (e) {
      setErrorMsg(e instanceof Error ? e.message : 'Emergency declaration failed');
      setEmergModalOpen(false);
    } finally {
      setBusyAction(null);
    }
  };

  const isEmergencyActive = aircraft.emergency !== 'NONE' || aircraft.status === 'EMERGENCY';
  const fuelBadgeCls =
    aircraft.fuelStatus === 'Sufficient' || aircraft.fuelStatus === 'Ready to Resume'
      ? 'bg-[#42C783]/20 text-[#42C783]'
      : aircraft.fuelStatus === 'Refuelling'
      ? 'bg-[#36B7AD]/20 text-[#36B7AD]'
      : aircraft.fuelStatus === 'Low Fuel'
      ? 'bg-[#E6AA50]/20 text-[#E6AA50]'
      : 'bg-[#F43F5E]/25 text-[#F43F5E]';

  return (
    <div className={`glass-panel rounded-2xl p-4 space-y-3 border ${
      isEmergencyActive ? 'border-[#F43F5E]/55' : 'border-[#FBBF24]/35'
    }`}>
      {/* Header */}
      <div className="flex items-center justify-between gap-2">
        <div>
          <div className="flex flex-wrap items-center gap-2">
            <span className="text-base font-semibold font-mono text-[#F0F0EC]">{aircraft.callsign}</span>
            <span className="text-[11px] font-mono text-[#A6B0AB]">({aircraft.id})</span>
            <span className="text-xs px-2 py-0.5 rounded-full bg-white/10 text-[#36B7AD]">{aircraft.status}</span>
            <span className={`text-xs px-2 py-0.5 rounded-full font-medium ${fuelBadgeCls}`}>
              {aircraft.fuelStatus || 'Sufficient'}
            </span>
            {aircraft.emergency !== 'NONE' && (
              <span className="text-xs px-2 py-0.5 rounded-full bg-[#F43F5E]/25 text-[#F43F5E] font-semibold">
                {aircraft.emergencyPriority || 'HIGH'} · {aircraft.emergency}
              </span>
            )}
          </div>
          <div className="text-xs text-[#A6B0AB] mt-0.5">
            {aircraft.aircraftType} · Origin: <span className="text-[#F0F0EC] font-mono">{aircraft.origin}</span>
            {aircraft.currentRoutingSource && aircraft.currentRoutingSource !== aircraft.origin && (
              <> · Source: <span className="text-[#38BDF8] font-mono">{aircraft.currentRoutingSource}</span></>
            )}
            {' '}→ Dest: <span className="text-[#F0F0EC] font-mono">{aircraft.destination}</span>
            {aircraft.originalDestination && aircraft.originalDestination !== aircraft.destination && (
              <> (Orig Dest: <span className="text-[#E6AA50] font-mono">{aircraft.originalDestination}</span>)</>
            )}
            {' '}· {aircraft.currentSectorId}
          </div>
        </div>
        <button onClick={onClose} className="p-1.5 rounded-lg hover:bg-white/10 text-[#A6B0AB]">
          <X className="w-4 h-4" />
        </button>
      </div>

      {/* Telemetry & Fuel Cards */}
      <div className="grid grid-cols-2 sm:grid-cols-4 gap-2 text-xs">
        <div className="glass-card rounded-xl p-2.5">
          <div className="text-[#A6B0AB] flex items-center gap-1"><Navigation className="w-3 h-3" /> Altitude</div>
          <div className="font-mono text-sm mt-0.5">FL{aircraft.flightLevel} ({Math.round(aircraft.altitudeFt)} ft)</div>
        </div>
        <div className="glass-card rounded-xl p-2.5">
          <div className="text-[#A6B0AB] flex items-center gap-1"><Compass className="w-3 h-3" /> Speed / Hdg</div>
          <div className="font-mono text-sm mt-0.5">{Math.round(aircraft.speedKts)} kts · {Math.round(aircraft.headingDeg)}°</div>
        </div>
        <div className="glass-card rounded-xl p-2.5">
          <div className="text-[#A6B0AB] flex items-center gap-1"><Fuel className="w-3 h-3" /> Fuel − Req (Res)</div>
          <div className="font-mono text-sm mt-0.5">
            {aircraft.fuelPercent.toFixed(1)}% <span className="text-[11px] text-[#A6B0AB]">− {(aircraft.estimatedFuelRequiredPct || 0).toFixed(1)}% ({(aircraft.safetyReservePercent || 15).toFixed(0)}%)</span>
          </div>
        </div>
        <div className="glass-card rounded-xl p-2.5">
          <div className="text-[#A6B0AB]">Est. Remaining</div>
          <div className={`font-mono text-sm mt-0.5 ${aircraft.routeFuelFeasible === false ? 'text-[#F43F5E]' : 'text-[#42C783]'}`}>
            {(aircraft.estimatedRemainingFuelPct ?? aircraft.fuelPercent).toFixed(1)}% ({aircraft.routeFuelFeasible === false ? 'Below Reserve' : 'Feasible'})
          </div>
        </div>
      </div>

      {/* Route & Hazard Summary */}
      <div className="grid grid-cols-1 md:grid-cols-2 gap-2 text-xs">
        <div className="bg-black/25 rounded-xl p-2.5 border border-white/5 space-y-1">
          <div>
            <span className="text-[#F0F0EC] font-medium">Active Route ({aircraft.lastRoutingAlgorithm || 'A*'}):</span>{' '}
            <span className={`font-mono ${isEmergencyActive ? 'text-[#EF4444]' : 'text-[#38BDF8]'}`}>
              {aircraft.routeWaypoints.join(' → ') || `${aircraft.origin} → ${aircraft.destination}`}
            </span>
          </div>
          {aircraft.previousRouteWaypoints && aircraft.previousRouteWaypoints.length > 0 && (
            <div>
              <span className="text-[#F59E0B] font-medium">Prev Remaining:</span>{' '}
              <span className="font-mono text-[#F59E0B]/90">
                {aircraft.previousRouteWaypoints.join(' → ')}
              </span>
            </div>
          )}
          <div className="text-[11px] text-[#A6B0AB] font-mono">
            Rem Dist: {Math.round(aircraft.activeRouteDistanceKm || 0)} km
            {aircraft.lastNodesExpanded > 0 && ` · Nodes: ${aircraft.lastNodesExpanded} · ${aircraft.lastCalcTimeMs.toFixed(3)} ms`}
          </div>
        </div>

        <div className="bg-black/25 rounded-xl p-2.5 border border-white/5 space-y-1">
          <div className="flex items-center gap-1.5 text-[#F0F0EC] font-medium">
            <CloudLightning className="w-3.5 h-3.5 text-[#E6AA50]" />
            Hazard / NOTAM Status: <span className="font-mono text-[#36B7AD]">{aircraft.hazardState || 'NONE'}</span>
          </div>
          <div className="text-[11px] text-[#A6B0AB]">
            {aircraft.activeHazardName
              ? `${aircraft.activeHazardType || 'INFO'}: ${aircraft.activeHazardName} — ${aircraft.hazardActionTaken}`
              : 'Clear of active PROHIBITED / AVOID hazard zones.'}
          </div>
          {aircraft.refuellingRemainingSec > 0 && (
            <div className="text-[11px] font-mono text-[#36B7AD]">
              Refuelling at {aircraft.destination}: {Math.ceil(aircraft.refuellingRemainingSec)}s remaining...
            </div>
          )}
        </div>
      </div>

      {/* Human-Readable Operational Explanation from Backend */}
      {aircraft.operationalExplanation && (
        <div className="text-xs px-3 py-2 rounded-xl bg-white/[0.04] border border-white/10 text-[#E2E8E4]">
          <span className="font-semibold text-[#36B7AD]">Operational Explanation: </span>
          {aircraft.operationalExplanation}
        </div>
      )}

      {/* Routing Mode + Actions */}
      <div className="flex flex-wrap items-center justify-between gap-2 pt-1">
        <div className="flex flex-wrap items-center gap-1.5">
          <div className="flex rounded-xl overflow-hidden border border-white/15 text-[11px]">
            <button
              onClick={() => setRouteMode('alternative')}
              className={`px-2.5 py-1.5 transition ${
                routeMode === 'alternative' ? 'bg-[#36B7AD]/25 text-[#F0F0EC] font-medium' : 'bg-black/30 text-[#A6B0AB]'
              }`}
              title="Calculate an alternative feasible route"
            >
              Alternative
            </button>
            <button
              onClick={() => setRouteMode('optimal')}
              className={`px-2.5 py-1.5 transition ${
                routeMode === 'optimal' ? 'bg-[#36B7AD]/25 text-[#F0F0EC] font-medium' : 'bg-black/30 text-[#A6B0AB]'
              }`}
              title="Calculate lowest-cost optimal route"
            >
              Optimal
            </button>
          </div>

          <select
            aria-label="Target Diversion Airport"
            value={targetDest}
            onChange={(e) => setTargetDest(e.target.value)}
            className="px-2 py-1.5 rounded-xl bg-black/40 border border-white/15 text-xs font-mono text-[#F0F0EC]"
            title="Optional admin target airport (backend validates & auto-fallbacks if closed/unsuitable)"
          >
            <option value="">Target: Current ({aircraft.destination})</option>
            {['ISB', 'LHE', 'KHI', 'PEW', 'MUX', 'SKT', 'UET', 'DXB'].map((code) => (
              <option key={code} value={code}>
                Divert → {code}
              </option>
            ))}
          </select>

          <button
            disabled={busyAction !== null}
            onClick={() => handleReroute('A*')}
            className="flex items-center gap-1.5 px-3 py-1.5 rounded-xl text-xs font-medium bg-[#36B7AD]/20 border border-[#36B7AD]/45 hover:bg-[#36B7AD]/30 transition disabled:opacity-50"
          >
            {busyAction === 'astar' ? <Loader2 className="w-3.5 h-3.5 animate-spin" /> : <Route className="w-3.5 h-3.5 text-[#36B7AD]" />}
            Reroute (A*)
          </button>
          <button
            disabled={busyAction !== null}
            onClick={() => handleReroute('Dijkstra')}
            className="flex items-center gap-1.5 px-3 py-1.5 rounded-xl text-xs font-medium bg-white/10 border border-white/15 hover:bg-white/15 transition disabled:opacity-50"
          >
            {busyAction === 'dijkstra' ? <Loader2 className="w-3.5 h-3.5 animate-spin" /> : <Route className="w-3.5 h-3.5 text-[#A6B0AB]" />}
            Reroute (Dijkstra)
          </button>
        </div>

        <div className="flex flex-wrap items-center gap-1.5">
          <button
            disabled={busyAction !== null}
            onClick={handleInspectCandidates}
            title="Inspect all evaluated diversion airports and exact fuel math before confirming diversion"
            className="flex items-center gap-1.5 px-3 py-1.5 rounded-xl text-xs font-medium bg-white/10 border border-white/15 hover:bg-white/15 transition disabled:opacity-50"
          >
            {busyAction === 'inspect' ? <Loader2 className="w-3.5 h-3.5 animate-spin" /> : <Info className="w-3.5 h-3.5 text-[#38BDF8]" />}
            Inspect Candidates
          </button>
          <button
            disabled={busyAction !== null}
            onClick={handleSimulateLowFuel}
            title="Set fuel to 16% to evaluate fuel-aware diversion, landing, refuelling, and resume"
            className="flex items-center gap-1.5 px-3 py-1.5 rounded-xl text-xs font-medium bg-[#E6AA50]/20 border border-[#E6AA50]/45 text-[#E6AA50] hover:bg-[#E6AA50]/30 transition disabled:opacity-50"
          >
            {busyAction === 'fuel' ? <Loader2 className="w-3.5 h-3.5 animate-spin" /> : <Fuel className="w-3.5 h-3.5" />}
            Test Low Fuel (16%)
          </button>
          <button
            disabled={busyAction !== null}
            onClick={() => setEmergModalOpen(true)}
            className="flex items-center gap-1.5 px-3 py-1.5 rounded-xl text-xs font-medium bg-[#F43F5E]/20 border border-[#F43F5E]/50 text-[#F0F0EC] hover:bg-[#F43F5E]/30 transition disabled:opacity-50"
          >
            {busyAction === 'emergency' ? <Loader2 className="w-3.5 h-3.5 animate-spin" /> : <AlertTriangle className="w-3.5 h-3.5 text-[#F43F5E]" />}
            Declare Emergency
          </button>
        </div>
      </div>

      {/* Mandatory Pre-Departure Safety Gate Checklist (authoritative backend result) */}
      {aircraft.departureValidation && aircraft.departureValidation.evaluated && (
        <div className={`text-xs p-3 rounded-xl border space-y-2 ${
          aircraft.departureValidation.approved
            ? 'bg-[#42C783]/10 border-[#42C783]/35'
            : 'bg-[#F43F5E]/12 border-[#F43F5E]/45'
        }`}>
          <div className="flex flex-wrap items-center justify-between gap-2 font-mono font-semibold">
            <span>PRE-DEPARTURE SAFETY GATE ({aircraft.origin} → {aircraft.destination})</span>
            <span className={`px-2 py-0.5 rounded-full text-[10px] ${
              aircraft.departureValidation.approved
                ? 'bg-[#42C783]/20 text-[#42C783]'
                : 'bg-[#F43F5E]/25 text-[#F43F5E]'
            }`}>
              {aircraft.departureValidation.decision}
            </span>
          </div>
          <div className="grid grid-cols-3 gap-1.5 font-mono text-[11px]">
            {[
              { label: 'Fuel', pass: aircraft.departureValidation.fuelPass },
              { label: `Origin ${aircraft.origin}`, pass: aircraft.departureValidation.originAirportPass },
              { label: 'Origin Weather', pass: aircraft.departureValidation.originWeatherPass },
              { label: 'Origin NOTAM', pass: aircraft.departureValidation.originNotamPass },
              { label: `Dest ${aircraft.destination}`, pass: aircraft.departureValidation.destinationAirportPass },
              { label: 'Dest Weather', pass: aircraft.departureValidation.destinationWeatherPass },
              { label: 'Dest NOTAM', pass: aircraft.departureValidation.destinationNotamPass },
              { label: 'Route', pass: aircraft.departureValidation.routePass },
              { label: `Alt (${aircraft.departureValidation.selectedAlternateCode || 'N/A'})`, pass: aircraft.departureValidation.alternatePass },
            ].map((item) => (
              <div key={item.label} className="flex items-center justify-between bg-black/25 px-2 py-1 rounded-lg border border-white/5">
                <span className="text-[#A6B0AB] truncate">{item.label}</span>
                <span className={item.pass ? 'text-[#42C783] font-semibold' : 'text-[#F43F5E] font-semibold'}>
                  {item.pass ? 'PASS' : 'FAIL'}
                </span>
              </div>
            ))}
          </div>
          <div className="text-[11px] text-[#F0F0EC]/90">
            <span className="text-[#A6B0AB]">Reason: </span>{aircraft.departureValidation.reason}
          </div>
        </div>
      )}

      {/* Infinite-Loop / Unresolved Safety Guard Banner */}
      {aircraft.requiresAtcReview && (
        <div className="text-xs p-3 rounded-xl border bg-[#F43F5E]/15 border-[#F43F5E]/50 text-[#F43F5E] space-y-1">
          <div className="font-semibold font-mono">REQUIRES_ATC_REVIEW (Reroutes: {aircraft.rerouteCount ?? 0})</div>
          <div className="text-[#F0F0EC]/90">{aircraft.atcReviewReason}</div>
        </div>
      )}

      {/* Designated Holding Assignment Card (only shown when actively holding) */}
      {aircraft.holding && aircraft.holding.active && (
        <div className="text-xs p-3 rounded-xl border bg-[#E6AA50]/10 border-[#E6AA50]/35 space-y-1">
          <div className="font-semibold text-[#E6AA50] flex items-center justify-between">
            <span>Designated Holding Active — Fix {aircraft.holding.holdingFixId}</span>
            <span className="font-mono text-[11px]">
              {aircraft.holding.turnDirection} turns · {aircraft.holding.legDurationSec}s legs · FL{Math.round(aircraft.holding.assignedAltitudeFt / 100)}
            </span>
          </div>
          <div className="text-[#F0F0EC]/90">Reason: {aircraft.holding.reason}</div>
          <div className="text-[#A6B0AB] font-mono text-[11px]">
            Release: {aircraft.holding.releaseCondition} · EFC: T+{Math.round(aircraft.holding.expectedFurtherClearanceSec)}s · Fuel Check: {aircraft.holding.fuelFeasible ? 'Feasible' : 'Divert Required'}
          </div>
        </div>
      )}

      {/* Manual Emergency Reroute Audit Log (Section 7) */}
      {aircraft.emergencyRerouteAuditLog && aircraft.emergencyRerouteAuditLog.length > 0 && (
        <div className="text-[11px] p-3 rounded-xl border bg-black/30 border-white/10 space-y-1.5">
          <div className="font-semibold text-[#F0F0EC] flex items-center justify-between">
            <span>Emergency Diversion Authorization Audit Log</span>
            <span className="font-mono text-[10px] text-[#A6B0AB]">
              Active Emergency Dest: {aircraft.emergencyDiversionDestination || aircraft.destination}
            </span>
          </div>
          {aircraft.emergencyRerouteAuditLog.slice().reverse().slice(0, 4).map((a, idx) => (
            <div
              key={idx}
              className={`p-2 rounded-lg border font-mono ${
                a.decision === 'ACCEPTED'
                  ? 'bg-[#42C783]/10 border-[#42C783]/30'
                  : a.decision === 'NO_OP_ALREADY_ACTIVE'
                  ? 'bg-[#36B7AD]/10 border-[#36B7AD]/30'
                  : 'bg-[#F43F5E]/10 border-[#F43F5E]/35'
              }`}
            >
              <div className="flex flex-wrap items-center justify-between gap-1 font-semibold">
                <span className={a.decision === 'ACCEPTED' ? 'text-[#42C783]' : a.decision === 'REJECTED' ? 'text-[#F43F5E]' : 'text-[#36B7AD]'}>
                  [{a.decision}] {a.previousDestination} → {a.proposedDestination} (Active: {a.newActiveDestination})
                </span>
                <span className="text-[#A6B0AB]">
                  T+{Math.round(a.simTimeSec)}s · {a.adminId} · Fuel {a.remainingFuelPct.toFixed(1)}%
                </span>
              </div>
              <div className="text-[#F0F0EC]/85 mt-0.5 font-sans">{a.reason}</div>
            </div>
          ))}
        </div>
      )}

      {/* Historical Resolved Emergencies (preserved separately from active emergency) */}
      {aircraft.emergencyHistory && aircraft.emergencyHistory.length > 0 && (
        <div className="text-[11px] p-2.5 rounded-xl border bg-white/5 border-white/10 text-[#A6B0AB]">
          <div className="font-semibold text-[#F0F0EC] mb-0.5">Resolved Emergency History</div>
          {aircraft.emergencyHistory.map((h: string, i: number) => (
            <div key={i} className="font-mono">• {h}</div>
          ))}
        </div>
      )}

      {/* Dijkstra / A* Reroute Comparison Card */}
      {rerouteFeedback && (
        <div className={`text-xs p-3 rounded-xl border space-y-1 ${
          rerouteFeedback.fuelDiverted
            ? 'bg-[#F43F5E]/15 border-[#F43F5E]/40'
            : rerouteFeedback.changed
            ? 'bg-[#42C783]/10 border-[#42C783]/35'
            : 'bg-[#36B7AD]/10 border-[#36B7AD]/35'
        }`}>
          <div className="flex flex-wrap items-center justify-between gap-2 font-semibold">
            <span className="flex items-center gap-1.5">
              {rerouteFeedback.changed ? (
                <><CheckCircle2 className="w-4 h-4 text-[#42C783]" /> <span className="text-[#42C783]">{rerouteFeedback.algorithm} ({rerouteFeedback.mode}) Route Activated</span></>
              ) : (
                <><Info className="w-4 h-4 text-[#36B7AD]" /> <span className="text-[#36B7AD]">{rerouteFeedback.algorithm} ({rerouteFeedback.mode}) Result</span></>
              )}
            </span>
            <span className="font-mono text-[11px] text-[#A6B0AB]">
              Source: {rerouteFeedback.routingSource} · Expanded: {rerouteFeedback.nodesExpanded} nodes · {rerouteFeedback.calculationTimeMs.toFixed(3)} ms
            </span>
          </div>
          <div className="text-[#F0F0EC]/90">{rerouteFeedback.reason}</div>
          <div className="font-mono text-[11px] text-[#F59E0B]">
            Previous Remaining: {rerouteFeedback.previousRoute.join(' → ')} ({Math.round(rerouteFeedback.previousDistanceKm)} km)
          </div>
          <div className="font-mono text-[11px] text-[#38BDF8]">
            New Active Route: {rerouteFeedback.newRoute.join(' → ')} ({Math.round(rerouteFeedback.distanceKm)} km)
          </div>
        </div>
      )}

      {/* Structured Emergency Response Explanation Panel */}
      {emergencyPlan && (
        <div className={`text-xs p-3.5 rounded-xl border space-y-1.5 ${
          emergencyPlan.ok
            ? 'bg-[#F43F5E]/15 border-[#F43F5E]/45'
            : 'bg-[#E6AA50]/15 border-[#E6AA50]/50'
        }`}>
          <div className="flex items-center justify-between gap-2">
            <span className="font-semibold text-[#F43F5E] flex items-center gap-1.5">
              <ShieldAlert className="w-4 h-4" /> Emergency Response — {emergencyPlan.callsign} ({emergencyPlan.aircraftId})
            </span>
            <span className="font-mono text-[10px] px-2 py-0.5 rounded bg-[#F43F5E]/25 text-[#F0F0EC]">
              {emergencyPlan.priority} · {emergencyPlan.emergencyType}
            </span>
          </div>

          {emergencyPlan.ok ? (
            <div className="grid grid-cols-1 sm:grid-cols-2 gap-x-4 gap-y-1 text-[11px] pt-0.5">
              <div><span className="text-[#A6B0AB]">Selected Destination:</span> <span className="font-mono text-[#F0F0EC] font-semibold">{emergencyPlan.selectedAirportCode} — {emergencyPlan.selectedAirportName}</span></div>
              <div><span className="text-[#A6B0AB]">Assigned Runway:</span> <span className="font-mono text-[#F0F0EC]">{emergencyPlan.assignedRunwayId} ({emergencyPlan.runwayStatus})</span></div>
              <div><span className="text-[#A6B0AB]">Route Distance / ETA:</span> <span className="font-mono text-[#F0F0EC]">{Math.round(emergencyPlan.routeDistanceKm)} km · ~{Math.round(emergencyPlan.estimatedArrivalMin)} min</span></div>
              <div><span className="text-[#A6B0AB]">Response Status:</span> <span className="font-mono text-[#42C783]">{emergencyPlan.responseStatus}</span></div>
              <div className="sm:col-span-2"><span className="text-[#A6B0AB]">Selection Reason:</span> {emergencyPlan.selectionReason}</div>
              <div className="sm:col-span-2"><span className="text-[#A6B0AB]">Restrictions / Notes:</span> {emergencyPlan.restrictionsNote}</div>
            </div>
          ) : (
            <div className="text-[#E6AA50] space-y-1">
              <div className="font-semibold">WARNING: No Feasible Emergency Diversion Airport Available</div>
              <div>{emergencyPlan.summary}</div>
            </div>
          )}
        </div>
      )}

      {/* Why Was This Aircraft Diverted? + Evaluated Airport Candidate Table */}
      {(aircraft.diversionExplanation || inspectedCandidates || (aircraft.diversionCandidates && aircraft.diversionCandidates.length > 0)) && (() => {
        const list = inspectedCandidates || aircraft.diversionCandidates || [];
        return (
          <div className="text-xs p-3.5 rounded-xl bg-black/30 border border-[#E6AA50]/35 space-y-2">
            <div className="flex items-center justify-between gap-2">
              <span className="font-semibold text-[#E6AA50]">
                {aircraft.isFuelDiversion
                  ? `Why was ${aircraft.callsign} diverted? (${aircraft.originalDestination} → ${aircraft.destination})`
                  : `Evaluated Diversion Airports for ${aircraft.callsign} (Fuel: ${aircraft.fuelPercent.toFixed(1)}%, Reserve: ${(aircraft.safetyReservePercent || 15).toFixed(0)}%)`}
              </span>
              {inspectedCandidates && (
                <button onClick={() => setInspectedCandidates(null)} className="text-[11px] text-[#A6B0AB] hover:text-white">
                  Hide
                </button>
              )}
            </div>
            {aircraft.diversionExplanation && (
              <div className="text-[#F0F0EC]/95 leading-relaxed">{aircraft.diversionExplanation}</div>
            )}
            {list.length > 0 && (
              <div className="overflow-x-auto">
                <table className="w-full text-left text-[11px] font-mono">
                  <thead className="text-[#A6B0AB] border-b border-white/10">
                    <tr>
                      <th className="py-1.5 px-1.5">Airport</th>
                      <th className="py-1.5 px-1.5">Dist</th>
                      <th className="py-1.5 px-1.5">Fuel Req</th>
                      <th className="py-1.5 px-1.5">Rem Fuel</th>
                      <th className="py-1.5 px-1.5">Rwys</th>
                      <th className="py-1.5 px-1.5">Decision / Reason</th>
                    </tr>
                  </thead>
                  <tbody className="divide-y divide-white/[0.06]">
                    {list.slice(0, 6).map((c) => (
                      <tr key={c.airportCode} className={c.selected ? 'bg-[#42C783]/15' : c.isOriginalDestination ? 'bg-[#E6AA50]/10' : ''}>
                        <td className="py-1.5 px-1.5 font-semibold">
                          {c.airportCode}
                          {c.isOriginalDestination && <span className="ml-1 text-[9px] text-[#E6AA50]">(ORIG)</span>}
                          {c.selected && <span className="ml-1 text-[9px] text-[#42C783]">(SELECTED)</span>}
                        </td>
                        <td className="py-1.5 px-1.5">{Math.round(c.distanceKm)} km</td>
                        <td className="py-1.5 px-1.5">{c.estimatedFuelRequiredPct.toFixed(1)}%</td>
                        <td className={`py-1.5 px-1.5 ${c.feasibleWithReserve ? 'text-[#42C783]' : c.reachableEmergency ? 'text-[#E6AA50]' : 'text-[#F43F5E]'}`}>
                          {c.estimatedRemainingFuelPct.toFixed(1)}%
                        </td>
                        <td className="py-1.5 px-1.5">{c.availableRunways}</td>
                        <td className="py-1.5 px-1.5 font-sans text-[#C4CEC9]">{c.statusReason}</td>
                      </tr>
                    ))}
                  </tbody>
                </table>
              </div>
            )}
          </div>
        );
      })()}

      {/* Route Comparison Panel: Previous Route vs New Route + Alternative Exit Candidates (Part 8) */}
      {aircraft.exitCandidates && aircraft.exitCandidates.length > 0 && (
        <div className="text-xs p-3.5 rounded-xl bg-black/30 border border-[#38BDF8]/35 space-y-2">
          <div className="font-semibold text-[#38BDF8]">
            Route Comparison & Exit Optimization ({aircraft.callsign}: {aircraft.origin} → {aircraft.destination})
          </div>

          <div className="grid grid-cols-1 sm:grid-cols-2 gap-2 text-[11px] font-mono">
            <div className="p-2.5 rounded-lg bg-[#F59E0B]/10 border border-[#F59E0B]/30 space-y-0.5">
              <div className="text-[#F59E0B] font-semibold">Previous Remaining Route</div>
              <div className="truncate">{(aircraft.previousRouteWaypoints || []).join(' → ') || 'N/A'}</div>
              <div className="text-[#A6B0AB]">
                Dist: {Math.round(aircraft.previousRemainingDistanceKm || 0)} km · Weather:{' '}
                <span className={aircraft.previousRouteIntersectsWeather ? 'text-[#F43F5E]' : 'text-[#42C783]'}>
                  {aircraft.previousRouteIntersectsWeather ? 'INTERSECTS HAZARD' : 'Clear'}
                </span>
              </div>
            </div>
            <div className="p-2.5 rounded-lg bg-[#38BDF8]/10 border border-[#38BDF8]/30 space-y-0.5">
              <div className="text-[#38BDF8] font-semibold">New Active Route</div>
              <div className="truncate">{(aircraft.routeWaypoints || []).join(' → ')}</div>
              <div className="text-[#A6B0AB]">
                Dist: {Math.round(aircraft.activeRouteDistanceKm || 0)} km · Weather:{' '}
                <span className={aircraft.activeRouteIntersectsWeather ? 'text-[#F43F5E]' : 'text-[#42C783]'}>
                  {aircraft.activeRouteIntersectsWeather ? 'Intersects' : 'CLEAR (0 intersections)'}
                </span>
              </div>
            </div>
          </div>

          <div className="overflow-x-auto">
            <table className="w-full text-left text-[11px] font-mono">
              <thead className="text-[#A6B0AB] border-b border-white/10">
                <tr>
                  <th className="py-1 px-1.5">Exit</th>
                  <th className="py-1 px-1.5">To Exit</th>
                  <th className="py-1 px-1.5">Onward</th>
                  <th className="py-1 px-1.5">Total</th>
                  <th className="py-1 px-1.5">Fuel Req</th>
                  <th className="py-1 px-1.5">Status / Reason</th>
                </tr>
              </thead>
              <tbody className="divide-y divide-white/[0.06]">
                {aircraft.exitCandidates.slice(0, 6).map((e) => (
                  <tr key={e.label} className={e.selected ? 'bg-[#42C783]/15' : ''}>
                    <td className="py-1 px-1.5 font-semibold">
                      {e.label} {e.selected && <span className="text-[9px] text-[#42C783]">(SELECTED)</span>}
                    </td>
                    <td className="py-1 px-1.5">{Math.round(e.dToExitKm)} km</td>
                    <td className="py-1 px-1.5">{Math.round(e.dOnwardKm)} km</td>
                    <td className="py-1 px-1.5 font-semibold text-[#38BDF8]">{Math.round(e.dTotalKm)} km</td>
                    <td className="py-1 px-1.5">{e.fuelRequiredPct.toFixed(1)}%</td>
                    <td className="py-1 px-1.5 font-sans text-[#C4CEC9]">{e.reason}</td>
                  </tr>
                ))}
              </tbody>
            </table>
          </div>
        </div>
      )}

      {/* Per-Aircraft Chronological Event Timeline */}
      {aircraft.timeline && aircraft.timeline.length > 0 && (
        <div className="bg-black/25 rounded-xl p-2.5 border border-white/5 space-y-1">
          <div className="text-[11px] font-semibold text-[#A6B0AB] flex items-center gap-1">
            <Clock className="w-3 h-3" /> Operational Timeline ({aircraft.callsign})
          </div>
          <div className="max-h-24 overflow-y-auto space-y-0.5 font-mono text-[10.5px] text-[#C4CEC9]">
            {aircraft.timeline.slice().reverse().slice(0, 8).map((entry, idx) => (
              <div key={idx}>{entry}</div>
            ))}
          </div>
        </div>
      )}

      {errorMsg && (
        <div className="text-xs p-2.5 rounded-xl bg-[#E66B66]/15 border border-[#E66B66]/40 text-[#E66B66]">
          {errorMsg}
        </div>
      )}

      <EmergencyModal
        open={emergModalOpen}
        aircraft={aircraft}
        busy={busyAction === 'emergency'}
        onCancel={() => setEmergModalOpen(false)}
        onConfirm={executeEmergency}
      />
    </div>
  );
};
