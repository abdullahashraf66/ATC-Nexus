import type {
  DashboardPayload,
  DelayAnalysisReport,
  Notam,
  ScenarioRunResult,
} from './types';

// Always read backend URL from environment (never hardcode localhost in production builds)
const API_BASE = (import.meta.env.VITE_API_BASE_URL || 'http://localhost:8080').replace(/\/$/, '');

async function request<T>(path: string, options?: RequestInit): Promise<T> {
  const res = await fetch(`${API_BASE}${path}`, {
    headers: { 'Content-Type': 'application/json' },
    ...options,
  });
  if (!res.ok) {
    const text = await res.text();
    let msg = text || `HTTP ${res.status}`;
    try {
      const parsed = JSON.parse(text);
      if (parsed && (parsed.error || parsed.rejectionReason || parsed.reason)) {
        msg = parsed.error || parsed.rejectionReason || parsed.reason;
      }
    } catch {}
    throw new Error(msg);
  }
  return res.json() as Promise<T>;
}

export const api = {
  baseUrl: API_BASE,
  getHealth: () => request<{ status: string; simulationRunning: boolean; simTimeSec: number }>('/api/health'),
  getDashboard: () => request<DashboardPayload>('/api/dashboard'),
  getSimulationStatus: () => request<any>('/api/simulation/status'),
  getNotams: () => request<{ notams: Notam[]; simulatedNotice: string }>('/api/notams'),
  getEmergencies: () => request<{ activeEmergencies: any[]; responsePlans: any[] }>('/api/emergencies'),
  getGround: () => request<{ vehicles: any[]; clearanceDecisions: any[]; taxiwayNodes: any[] }>('/api/ground'),
  getEvents: () => request<{ events: any[]; decisions: any[] }>('/api/events'),
  getReplay: () => request<{ frames: any[] }>('/api/replay'),
  getSessions: () => request<{ currentSessionId: string; sessions: any[] }>('/api/sessions'),
  getSessionEvents: (sessionId: string) =>
    request<{ sessionId: string; events: any[]; decisions: any[] }>(`/api/sessions/${sessionId}/events`),
  getSessionReplay: (sessionId: string) =>
    request<{ sessionId: string; frames: any[] }>(`/api/sessions/${sessionId}/replay`),
  deleteSession: (sessionId: string) =>
    request<{ ok: boolean; deletedSessionId: string }>(`/api/sessions/${sessionId}`, { method: 'DELETE' }),
  getAnalytics: () => request<any>('/api/analytics'),
  getSectors: () => request<{ sectors: any[]; lastLoadBalance: any }>('/api/airspace/sectors'),

  // Simulation controls
  startSim: () => request('/api/simulation/start', { method: 'POST' }),
  pauseSim: () => request('/api/simulation/pause', { method: 'POST' }),
  resumeSim: () => request('/api/simulation/resume', { method: 'POST' }),
  setSpeed: (speedMultiplier: number) =>
    request('/api/simulation/speed', { method: 'POST', body: JSON.stringify({ speedMultiplier }) }),
  resetSim: (config?: {
    initialAircraftCount?: number;
    randomSeed?: number;
    speedMultiplier?: number;
    minHorizontalSepKm?: number;
    minVerticalSepFt?: number;
  }) => request('/api/simulation/reset', { method: 'POST', body: JSON.stringify(config || {}) }),
  generateTraffic: (count: number) =>
    request('/api/simulation/generate-traffic', { method: 'POST', body: JSON.stringify({ count }) }),

  // Flight & Airport operations
  rerouteFlight: (
    id: string,
    algorithm: 'A*' | 'Dijkstra' = 'A*',
    mode: 'alternative' | 'optimal' = 'alternative',
    targetDestination = '',
    allowAutoFallback = true
  ) =>
    request(`/api/flights/${id}/reroute`, {
      method: 'POST',
      body: JSON.stringify({ algorithm, mode, targetDestination, allowAutoFallback }),
    }),
  setAircraftFuel: (id: string, fuelPercent: number) =>
    request(`/api/flights/${id}/set-fuel`, { method: 'POST', body: JSON.stringify({ fuelPercent }) }),
  getDiversionCandidates: (id: string) =>
    request<{ aircraftId: string; candidates: any[] }>(`/api/flights/${id}/diversion-candidates`),
  declareEmergency: (id: string, type: string, description = '') =>
    request<any>(`/api/flights/${id}/declare-emergency`, {
      method: 'POST',
      body: JSON.stringify({ type, description }),
    }),
  setAirportStatus: (airportCode: string, open: boolean, reason = '') =>
    request('/api/airports/status', { method: 'POST', body: JSON.stringify({ airportCode, open, reason }) }),
  setRunwayMaintenance: (runwayId: string, underMaintenance: boolean) =>
    request('/api/runways/maintenance', { method: 'POST', body: JSON.stringify({ runwayId, underMaintenance }) }),

  // Weather & NOTAMs
  toggleWeather: (zoneId: string, active: boolean) =>
    request('/api/weather/toggle', { method: 'POST', body: JSON.stringify({ zoneId, active }) }),
  createNotam: (payload: { category: string; enforcement: string; targetId: string; description: string; severity: string }) =>
    request('/api/notams', { method: 'POST', body: JSON.stringify(payload) }),
  setNotamActive: (id: string, active: boolean) =>
    request(`/api/notams/${id}/activate`, { method: 'POST', body: JSON.stringify({ active }) }),

  // Airspace, Ground, Delays, Scenarios, DSA Lab
  balanceAirspace: () => request<any>('/api/airspace/balance', { method: 'POST' }),
  dispatchGroundVehicle: (vehicleId: string, targetNode: string) =>
    request<any>('/api/ground/dispatch', { method: 'POST', body: JSON.stringify({ vehicleId, targetNode }) }),
  testRunwayIncursion: () => request<any>('/api/ground/test-incursion', { method: 'POST' }),
  simulateDelays: (flightId: string, delayMin: number) =>
    request<DelayAnalysisReport>('/api/delays/simulate', { method: 'POST', body: JSON.stringify({ flightId, delayMin }) }),
  runScenario: (scenarioId: string) =>
    request<ScenarioRunResult>('/api/scenarios/run', { method: 'POST', body: JSON.stringify({ scenarioId }) }),
  runDsaRoute: (origin: string, destination: string) =>
    request<any>('/api/dsa/route', { method: 'POST', body: JSON.stringify({ origin, destination }) }),
  runDsaTraversal: (startNode: string, algorithm: 'BFS' | 'DFS') =>
    request<any>('/api/dsa/traversal', { method: 'POST', body: JSON.stringify({ startNode, algorithm }) }),
};
