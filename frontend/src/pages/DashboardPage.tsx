import React, { useState } from 'react';
import {
  Plane,
  PlaneLanding,
  PlaneTakeoff,
  Clock,
  AlertTriangle,
  Info,
  ArrowRight,
  Zap,
} from 'lucide-react';
import type { Aircraft, DashboardPayload, NavPage, ScenarioRunResult } from '../types';
import type { PositionSnapshot } from '../useSimulation';
import { RadarCanvas } from '../components/RadarCanvas';
import { AircraftDetailPanel } from '../components/AircraftDetailPanel';
import { api } from '../api';

interface DashboardPageProps {
  data: DashboardPayload;
  avgApiMs: number;
  connected: boolean;
  snapshotRef: React.MutableRefObject<PositionSnapshot>;
  onNavigate: (page: NavPage) => void;
  onRefresh: () => void;
}

const SCENARIOS = [
  { id: 'A', label: 'A: Collision' },
  { id: 'B', label: 'B: Runway Guard' },
  { id: 'C', label: 'C: Airport Closure' },
  { id: 'D', label: 'D: NOTAM' },
  { id: 'E', label: 'E: Cascading Delay' },
  { id: 'F', label: 'F: Sector Overload' },
  { id: 'G', label: 'G: Emergency' },
];

export const DashboardPage: React.FC<DashboardPageProps> = ({
  data,
  avgApiMs,
  connected,
  snapshotRef,
  onNavigate,
  onRefresh,
}) => {
  const [selectedId, setSelectedId] = useState<string | null>(null);
  const [scenarioResult, setScenarioResult] = useState<ScenarioRunResult | null>(null);
  const [runningScenario, setRunningScenario] = useState<string | null>(null);

  const selectedAircraft: Aircraft | null =
    data.flights.find((f) => f.id === selectedId) || null;

  const triggerScenario = async (id: string) => {
    setRunningScenario(id);
    try {
      const res = await api.runScenario(id);
      setScenarioResult(res);
      onRefresh();
    } finally {
      setRunningScenario(null);
    }
  };

  return (
    <div className="flex flex-col gap-4 h-full">
      {/* Main 2-Column Workspace matching ATC Nexus reference */}
      <div className="grid grid-cols-1 xl:grid-cols-12 gap-4 flex-1 min-h-[540px]">
        {/* Left/Center: Large Interactive Radar */}
        <div className="xl:col-span-8 flex flex-col gap-3 min-h-[540px]">
          <div className="flex-1 min-h-[520px]">
            <RadarCanvas
              flights={data.flights}
              airports={data.airports}
              sectors={data.sectors}
              weather={data.weather}
              waypoints={data.waypoints}
              selectedAircraftId={selectedId}
              running={data.running}
              speedMultiplier={data.speedMultiplier ?? 1.0}
              actualTickHz={data.actualTickHz ?? 4.0}
              avgApiMs={avgApiMs}
              connected={connected}
              snapshotRef={snapshotRef}
              onSelectAircraft={(ac) => setSelectedId(ac ? ac.id : null)}
            />
          </div>

          {/* Selected Aircraft Detail Drawer */}
          {selectedAircraft && (
            <AircraftDetailPanel
              aircraft={selectedAircraft}
              onClose={() => setSelectedId(null)}
              onActionComplete={onRefresh}
            />
          )}
        </div>

        {/* Right Column: Traffic Overview + Flight Alerts */}
        <div className="xl:col-span-4 flex flex-col gap-4">
          {/* Traffic Overview Card */}
          <div className="glass-panel rounded-2xl p-5">
            <div className="flex items-center gap-2.5 mb-4">
              <Plane className="w-5 h-5 text-[#F0F0EC] -rotate-45" />
              <h2 className="text-[17px] font-semibold text-[#F0F0EC]">Traffic Overview</h2>
            </div>

            <div className="grid grid-cols-2 gap-3">
              {/* Active Flights */}
              <div className="rounded-xl p-4 bg-gradient-to-br from-[#36B7AD]/15 to-white/[0.03] border border-white/10 flex items-center gap-3.5">
                <Plane className="w-7 h-7 text-[#36B7AD] -rotate-45 shrink-0" />
                <div>
                  <div className="text-xs text-[#A6B0AB]">Active Airborne</div>
                  <div className="text-2xl font-semibold font-mono text-[#F0F0EC] mt-0.5">
                    {data.overview.activeFlights}
                  </div>
                  <div className="text-[10px] font-mono text-[#A6B0AB]">
                    Total Fleet: {data.overview.totalAircraft ?? data.overview.activeFlights}
                  </div>
                </div>
              </div>

              {/* Arrivals */}
              <div className="rounded-xl p-4 bg-gradient-to-br from-[#42C783]/15 to-white/[0.03] border border-white/10 flex items-center gap-3.5">
                <PlaneLanding className="w-7 h-7 text-[#42C783] shrink-0" />
                <div>
                  <div className="text-xs text-[#A6B0AB]">Approaching</div>
                  <div className="text-2xl font-semibold font-mono text-[#F0F0EC] mt-0.5">
                    {data.overview.arrivals}
                  </div>
                  <div className="text-[10px] font-mono text-[#A6B0AB]">
                    Inbound: {data.overview.totalInboundAirborne ?? data.overview.activeFlights} · Landed: {data.overview.totalCompletedArrivals ?? 0}
                  </div>
                </div>
              </div>

              {/* Departures */}
              <div className="rounded-xl p-4 bg-gradient-to-br from-[#36B7AD]/12 to-white/[0.03] border border-white/10 flex items-center gap-3.5">
                <PlaneTakeoff className="w-7 h-7 text-[#36B7AD] shrink-0" />
                <div>
                  <div className="text-xs text-[#A6B0AB]">Departing</div>
                  <div className="text-2xl font-semibold font-mono text-[#F0F0EC] mt-0.5">
                    {data.overview.departures}
                  </div>
                  <div className="text-[10px] font-mono text-[#A6B0AB]">
                    Outbound: {data.overview.totalOutboundAirborne ?? data.overview.activeFlights} · Sched: {data.overview.scheduledFlights ?? 0}
                  </div>
                </div>
              </div>

              {/* Holding */}
              <div className="rounded-xl p-4 bg-gradient-to-br from-[#E6AA50]/15 to-white/[0.03] border border-white/10 flex items-center gap-3.5">
                <Clock className="w-7 h-7 text-[#E6AA50] shrink-0" />
                <div>
                  <div className="text-xs text-[#A6B0AB]">Holding</div>
                  <div className="text-2xl font-semibold font-mono text-[#F0F0EC] mt-0.5">
                    {data.overview.holding}
                  </div>
                  <div className="text-[10px] font-mono text-[#A6B0AB]">
                    Diverted: {data.overview.diverted ?? 0}
                  </div>
                </div>
              </div>
            </div>
          </div>

          {/* Flight Alerts Card */}
          <div className="glass-panel rounded-2xl p-5 flex-1 flex flex-col">
            <div className="flex items-center justify-between mb-4">
              <div className="flex items-center gap-2.5">
                <AlertTriangle className="w-5 h-5 text-[#E6AA50]" />
                <h2 className="text-[17px] font-semibold text-[#F0F0EC]">Flight Alerts</h2>
              </div>
              <button
                onClick={() => onNavigate('events')}
                className="text-xs font-medium text-[#E6AA50] hover:underline flex items-center gap-1"
              >
                View All <ArrowRight className="w-3.5 h-3.5" />
              </button>
            </div>

            <div className="space-y-2.5 overflow-y-auto max-h-[270px] pr-1">
              {data.alerts.length === 0 ? (
                <div className="text-xs text-[#A6B0AB] py-6 text-center">
                  No active operational alerts. Airspace nominal.
                </div>
              ) : (
                data.alerts.slice(0, 6).map((alert) => {
                  const isCrit = alert.severity === 'CRITICAL';
                  const isWarn = alert.severity === 'WARNING';
                  return (
                    <div
                      key={alert.id}
                      className="flex items-center gap-3 px-3.5 py-3 rounded-xl bg-black/25 border border-white/[0.08]"
                    >
                      <div
                        className={`w-8 h-8 rounded-lg flex items-center justify-center shrink-0 ${
                          isCrit
                            ? 'bg-[#E66B66]/20 text-[#E66B66]'
                            : isWarn
                            ? 'bg-[#E6AA50]/20 text-[#E6AA50]'
                            : 'bg-[#36B7AD]/20 text-[#36B7AD]'
                        }`}
                      >
                        {isCrit || isWarn ? (
                          <AlertTriangle className="w-4 h-4" />
                        ) : (
                          <Info className="w-4 h-4" />
                        )}
                      </div>
                      <div className="min-w-0">
                        <div className="text-[13px] font-medium text-[#F0F0EC] truncate">
                          {alert.title}
                        </div>
                        <div className="text-[11px] text-[#A6B0AB] truncate">{alert.detail}</div>
                      </div>
                    </div>
                  );
                })
              )}
            </div>
          </div>
        </div>
      </div>

      {/* Operational Scenarios Bar (A-G) */}
      <div className="glass-panel rounded-2xl p-3.5">
        <div className="flex flex-wrap items-center justify-between gap-2">
          <div className="flex items-center gap-2 text-xs font-medium text-[#A6B0AB]">
            <Zap className="w-4 h-4 text-[#E6AA50]" />
            <span>Operational Scenarios:</span>
          </div>
          <div className="flex flex-wrap gap-1.5">
            {SCENARIOS.map((sc) => (
              <button
                key={sc.id}
                disabled={runningScenario !== null}
                onClick={() => triggerScenario(sc.id)}
                className="px-2.5 py-1.5 rounded-lg text-xs font-medium bg-white/[0.06] border border-white/10 hover:border-[#E6AA50]/50 hover:bg-[#E6AA50]/15 transition disabled:opacity-50"
              >
                {runningScenario === sc.id ? 'Running...' : sc.label}
              </button>
            ))}
          </div>
        </div>

        {scenarioResult && (
          <div className="mt-3 p-3 rounded-xl bg-black/30 border border-[#36B7AD]/30 text-xs space-y-1">
            <div className="flex items-center justify-between">
              <span className="font-semibold text-[#36B7AD]">{scenarioResult.title}</span>
              <button
                onClick={() => setScenarioResult(null)}
                className="text-[#A6B0AB] hover:text-white"
              >
                Dismiss
              </button>
            </div>
            {scenarioResult.steps.map((s, i) => (
              <div key={i} className="text-[#F0F0EC]/90 font-mono text-[11px]">
                {s}
              </div>
            ))}
          </div>
        )}
      </div>
    </div>
  );
};
