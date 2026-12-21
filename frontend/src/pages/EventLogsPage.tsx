import React, { useCallback, useEffect, useState } from 'react';
import { ScrollText, BrainCircuit, History, Database, Trash2, RefreshCw } from 'lucide-react';
import { api } from '../api';
import { ConfirmModal } from '../components/ConfirmModal';

export const EventLogsPage: React.FC = () => {
  const [sessions, setSessions] = useState<any[]>([]);
  const [currentSessionId, setCurrentSessionId] = useState<string>('');
  const [selectedSessionId, setSelectedSessionId] = useState<string>('');

  const [events, setEvents] = useState<any[]>([]);
  const [decisions, setDecisions] = useState<any[]>([]);
  const [frames, setFrames] = useState<any[]>([]);

  const [tab, setTab] = useState<'decisions' | 'events' | 'replay' | 'sessions'>('decisions');
  const [filter, setFilter] = useState('ALL');
  const [frameIdx, setFrameIdx] = useState(0);
  const [pendingDeleteSession, setPendingDeleteSession] = useState<string | null>(null);
  const [statusMsg, setStatusMsg] = useState<string | null>(null);

  const loadSessionData = useCallback(async (sid: string, activeSid: string) => {
    try {
      if (!sid || sid === activeSid) {
        const [evRes, repRes] = await Promise.all([api.getEvents(), api.getReplay()]);
        setEvents((evRes.events || []).slice().reverse());
        setDecisions((evRes.decisions || []).slice().reverse());
        const f = repRes.frames || [];
        setFrames(f);
        setFrameIdx(Math.max(0, f.length - 1));
      } else {
        const [evRes, repRes] = await Promise.all([
          api.getSessionEvents(sid),
          api.getSessionReplay(sid),
        ]);
        setEvents((evRes.events || []).slice().reverse());
        setDecisions((evRes.decisions || []).slice().reverse());
        const f = repRes.frames || [];
        setFrames(f);
        setFrameIdx(Math.max(0, f.length - 1));
      }
    } catch {
      // ignore transient network errors
    }
  }, []);

  const loadSessions = useCallback(async () => {
    try {
      const res = await api.getSessions();
      const list = res.sessions || [];
      setSessions(list);
      setCurrentSessionId(res.currentSessionId || '');
      const targetSid = selectedSessionId || res.currentSessionId || (list[0]?.sessionId ?? '');
      setSelectedSessionId(targetSid);
      await loadSessionData(targetSid, res.currentSessionId || '');
    } catch {
      await loadSessionData('', '');
    }
  }, [selectedSessionId, loadSessionData]);

  useEffect(() => {
    loadSessions();
  }, []);

  const handleSelectSession = async (sid: string) => {
    setSelectedSessionId(sid);
    await loadSessionData(sid, currentSessionId);
  };

  const confirmDeleteSession = async () => {
    if (!pendingDeleteSession) return;
    const sid = pendingDeleteSession;
    setPendingDeleteSession(null);
    try {
      await api.deleteSession(sid);
      setStatusMsg(`Deleted historical session ${sid} from SQLite.`);
      if (selectedSessionId === sid) {
        setSelectedSessionId(currentSessionId);
      }
      await loadSessions();
    } catch (e) {
      setStatusMsg(e instanceof Error ? e.message : 'Failed to delete session');
    }
  };

  const filteredEvents = events.filter((e) => filter === 'ALL' || e.category === filter);
  const currentFrame = frames[frameIdx] || null;

  return (
    <div className="space-y-4">
      {/* Top Bar: Tabs + Session Selector + Refresh */}
      <div className="glass-panel rounded-2xl p-4 flex flex-wrap items-center justify-between gap-3">
        <div className="flex flex-wrap gap-2">
          <button
            onClick={() => setTab('decisions')}
            className={`flex items-center gap-1.5 px-3.5 py-2 rounded-xl text-xs font-medium transition ${
              tab === 'decisions' ? 'nav-active-pill text-[#F0F0EC]' : 'bg-white/5 text-[#A6B0AB] hover:text-white'
            }`}
          >
            <BrainCircuit className="w-4 h-4" /> Decisions ({decisions.length})
          </button>
          <button
            onClick={() => setTab('events')}
            className={`flex items-center gap-1.5 px-3.5 py-2 rounded-xl text-xs font-medium transition ${
              tab === 'events' ? 'nav-active-pill text-[#F0F0EC]' : 'bg-white/5 text-[#A6B0AB] hover:text-white'
            }`}
          >
            <ScrollText className="w-4 h-4" /> Event Log ({events.length})
          </button>
          <button
            onClick={() => setTab('replay')}
            className={`flex items-center gap-1.5 px-3.5 py-2 rounded-xl text-xs font-medium transition ${
              tab === 'replay' ? 'nav-active-pill text-[#F0F0EC]' : 'bg-white/5 text-[#A6B0AB] hover:text-white'
            }`}
          >
            <History className="w-4 h-4" /> Black Box Replay ({frames.length})
          </button>
          <button
            onClick={() => setTab('sessions')}
            className={`flex items-center gap-1.5 px-3.5 py-2 rounded-xl text-xs font-medium transition ${
              tab === 'sessions' ? 'nav-active-pill text-[#F0F0EC]' : 'bg-white/5 text-[#A6B0AB] hover:text-white'
            }`}
          >
            <Database className="w-4 h-4" /> Sessions ({sessions.length})
          </button>
        </div>

        <div className="flex items-center gap-2">
          {sessions.length > 0 && (
            <select
              value={selectedSessionId}
              onChange={(e) => handleSelectSession(e.target.value)}
              className="px-3 py-1.5 rounded-xl bg-black/40 border border-white/15 text-xs font-mono text-[#F0F0EC]"
              title="Select active or historical simulation session"
            >
              {sessions.map((s) => (
                <option key={s.sessionId} value={s.sessionId}>
                  {s.sessionId === currentSessionId ? '● ACTIVE: ' : ''}
                  {s.sessionId} ({Math.round(s.simDurationSec)}s)
                </option>
              ))}
            </select>
          )}

          {tab === 'events' && (
            <select
              value={filter}
              onChange={(e) => setFilter(e.target.value)}
              className="px-3 py-1.5 rounded-xl bg-black/40 border border-white/15 text-xs"
            >
              <option value="ALL">All Categories</option>
              <option value="CONFLICT">CONFLICT</option>
              <option value="RUNWAY">RUNWAY</option>
              <option value="NOTAM">NOTAM</option>
              <option value="EMERGENCY">EMERGENCY</option>
              <option value="SECTOR">SECTOR</option>
              <option value="WEATHER">WEATHER</option>
              <option value="SCENARIO">SCENARIO</option>
            </select>
          )}

          <button
            onClick={loadSessions}
            title="Refresh from SQLite"
            className="p-2 rounded-xl bg-white/5 border border-white/10 hover:bg-white/10 transition"
          >
            <RefreshCw className="w-3.5 h-3.5 text-[#36B7AD]" />
          </button>
        </div>
      </div>

      {statusMsg && (
        <div className="glass-panel rounded-xl px-4 py-2.5 text-xs text-[#42C783] border border-[#42C783]/30">
          {statusMsg}
        </div>
      )}

      {tab === 'decisions' && (
        <div className="space-y-3">
          {decisions.length === 0 ? (
            <div className="glass-panel rounded-2xl p-6 text-xs text-[#A6B0AB]">
              No automated decisions recorded in this session yet. Run any scenario (A–G) or reroute a flight to inspect structured decision explanations.
            </div>
          ) : (
            decisions.map((d) => (
              <div key={d.id} className="glass-panel rounded-2xl p-4 space-y-1.5 text-xs">
                <div className="flex items-center justify-between">
                  <span className="font-mono font-semibold text-[#E6AA50]">{d.id} · {d.affectedEntity}</span>
                  <span className="font-mono text-[#36B7AD]">{d.algorithmUsed}</span>
                </div>
                <div><span className="text-[#A6B0AB]">Problem:</span> {d.problemDetected}</div>
                <div><span className="text-[#A6B0AB]">Decision:</span> <span className="font-medium">{d.decisionTaken}</span></div>
                <div><span className="text-[#A6B0AB]">Reason:</span> {d.reason}</div>
                <div><span className="text-[#A6B0AB]">Alternatives:</span> {d.alternativesConsidered}</div>
                <div className="text-[#42C783]"><span className="text-[#A6B0AB]">Result:</span> {d.result}</div>
              </div>
            ))
          )}
        </div>
      )}

      {tab === 'events' && (
        <div className="glass-panel rounded-2xl p-4 max-h-[580px] overflow-y-auto space-y-2 font-mono text-xs">
          {filteredEvents.length === 0 ? (
            <div className="text-[#A6B0AB] py-4 text-center">No events match the selected filter.</div>
          ) : (
            filteredEvents.map((e) => (
              <div key={e.id} className="flex items-start gap-3 p-2.5 rounded-xl bg-black/25 border border-white/5">
                <span className="text-[#A6B0AB] shrink-0">T+{Math.round(e.simTimeSec)}s</span>
                <span className={`px-1.5 py-0.5 rounded text-[10px] shrink-0 ${
                  e.severity === 'CRITICAL' ? 'bg-[#E66B66]/20 text-[#E66B66]' :
                  e.severity === 'WARNING' ? 'bg-[#E6AA50]/20 text-[#E6AA50]' : 'bg-[#36B7AD]/20 text-[#36B7AD]'
                }`}>{e.category}</span>
                <span className="text-[#F0F0EC]/90">{e.message}</span>
              </div>
            ))
          )}
        </div>
      )}

      {tab === 'replay' && (
        <div className="glass-panel rounded-2xl p-5 space-y-4">
          {currentFrame ? (
            <>
              <div className="flex flex-wrap items-center justify-between gap-2 text-xs font-mono">
                <span>
                  Session <span className="text-[#36B7AD]">{selectedSessionId}</span> · Frame {frameIdx + 1} / {frames.length} (T+{Math.round(currentFrame.simTimeSec)}s)
                </span>
                <span>Active Flights: {currentFrame.activeFlights} · Conflicts: {currentFrame.conflictCount}</span>
              </div>
              <input
                type="range"
                min={0}
                max={Math.max(0, frames.length - 1)}
                value={frameIdx}
                onChange={(e) => setFrameIdx(Number(e.target.value))}
                className="w-full accent-[#E6AA50]"
              />
              <div className="grid grid-cols-2 sm:grid-cols-4 gap-2 max-h-[380px] overflow-y-auto font-mono text-[11px]">
                {(currentFrame.aircraft || []).slice(0, 24).map((a: any) => (
                  <div key={a.id} className="glass-card p-2.5 rounded-xl">
                    <div className="font-semibold text-[#F0F0EC]">{a.callsign}</div>
                    <div className="text-[#A6B0AB]">{Number(a.lat).toFixed(2)}°N, {Number(a.lon).toFixed(2)}°E</div>
                    <div className="text-[#36B7AD]">FL{Math.round(Number(a.altitudeFt) / 100)} · {a.status}</div>
                  </div>
                ))}
              </div>
            </>
          ) : (
            <div className="text-xs text-[#A6B0AB]">Waiting for simulation snapshots (recorded every 5 seconds into SQLite)...</div>
          )}
        </div>
      )}

      {tab === 'sessions' && (
        <div className="glass-panel rounded-2xl p-5 space-y-3">
          <div className="text-sm font-semibold">Persisted Simulation Sessions</div>
          <div className="overflow-x-auto">
            <table className="w-full text-left text-xs font-mono">
              <thead className="text-[#A6B0AB] border-b border-white/10">
                <tr>
                  <th className="py-2 px-2">Session ID</th>
                  <th className="py-2 px-2">Status</th>
                  <th className="py-2 px-2">Started (UTC)</th>
                  <th className="py-2 px-2">Seed / Fleet</th>
                  <th className="py-2 px-2">Duration</th>
                  <th className="py-2 px-2">Events</th>
                  <th className="py-2 px-2 text-right">Actions</th>
                </tr>
              </thead>
              <tbody className="divide-y divide-white/[0.06]">
                {sessions.map((s) => {
                  const isActive = s.sessionId === currentSessionId;
                  return (
                    <tr key={s.sessionId} className={selectedSessionId === s.sessionId ? 'bg-white/[0.05]' : ''}>
                      <td className="py-2.5 px-2 font-semibold text-[#36B7AD]">{s.sessionId}</td>
                      <td className="py-2.5 px-2">
                        <span className={`px-2 py-0.5 rounded-full text-[10px] ${
                          isActive ? 'bg-[#42C783]/20 text-[#42C783]' : 'bg-white/10 text-[#A6B0AB]'
                        }`}>
                          {isActive ? 'ACTIVE' : s.status}
                        </span>
                      </td>
                      <td className="py-2.5 px-2 text-[#A6B0AB]">{s.startedAt}</td>
                      <td className="py-2.5 px-2">seed {s.randomSeed} · {s.initialAircraft} ac</td>
                      <td className="py-2.5 px-2">{Math.round(s.simDurationSec)}s</td>
                      <td className="py-2.5 px-2">{s.totalEvents}</td>
                      <td className="py-2.5 px-2 text-right">
                        <div className="inline-flex gap-1.5">
                          <button
                            onClick={() => {
                              handleSelectSession(s.sessionId);
                              setTab('replay');
                            }}
                            className="px-2.5 py-1 rounded-lg bg-[#36B7AD]/15 border border-[#36B7AD]/35 text-[#36B7AD] hover:bg-[#36B7AD]/25"
                          >
                            Inspect
                          </button>
                          {!isActive && (
                            <button
                              onClick={() => setPendingDeleteSession(s.sessionId)}
                              title="Delete historical session"
                              className="p-1.5 rounded-lg bg-[#E66B66]/15 border border-[#E66B66]/35 text-[#E66B66] hover:bg-[#E66B66]/25"
                            >
                              <Trash2 className="w-3.5 h-3.5" />
                            </button>
                          )}
                        </div>
                      </td>
                    </tr>
                  );
                })}
              </tbody>
            </table>
          </div>
        </div>
      )}

      <ConfirmModal
        open={pendingDeleteSession !== null}
        title="Delete Historical Session?"
        message={`This will permanently remove session ${pendingDeleteSession || ''} and all of its recorded events, decisions, and Black Box replay frames from SQLite.`}
        confirmLabel="Delete Session"
        onCancel={() => setPendingDeleteSession(null)}
        onConfirm={confirmDeleteSession}
      />
    </div>
  );
};
