import React, { useState } from 'react';
import { Cpu, Play } from 'lucide-react';
import { api } from '../api';

const NODES = ['ISB', 'LHE', 'KHI', 'PEW', 'MUX', 'SKT', 'UET', 'DXB'];

export const DsaLabPage: React.FC = () => {
  const [origin, setOrigin] = useState('ISB');
  const [dest, setDest] = useState('DXB');
  const [routeComp, setRouteComp] = useState<any>(null);

  const [startNode, setStartNode] = useState('ISB');
  const [travAlgo, setTravAlgo] = useState<'BFS' | 'DFS'>('BFS');
  const [travResult, setTravResult] = useState<any>(null);

  const runRoutes = async () => {
    const res = await api.runDsaRoute(origin, dest);
    setRouteComp(res);
  };

  const runTraversal = async () => {
    const res = await api.runDsaTraversal(startNode, travAlgo);
    setTravResult(res);
  };

  return (
    <div className="space-y-4">
      <div className="glass-panel rounded-2xl p-5">
        <h2 className="text-lg font-semibold flex items-center gap-2">
          <Cpu className="w-5 h-5 text-[#36B7AD]" /> DSA Laboratory
        </h2>
      </div>

      {/* Dijkstra vs A* Comparison */}
      <div className="glass-panel rounded-2xl p-5 space-y-4">
        <div className="flex flex-wrap items-center justify-between gap-3">
          <h3 className="text-sm font-semibold">1. Shortest Route Comparison: Dijkstra vs A* Search</h3>
          <div className="flex items-center gap-2">
            <select value={origin} onChange={(e) => setOrigin(e.target.value)} className="px-3 py-1.5 rounded-xl bg-black/40 border border-white/10 text-xs font-mono">
              {NODES.map((n) => <option key={n} value={n}>Origin: {n}</option>)}
            </select>
            <select value={dest} onChange={(e) => setDest(e.target.value)} className="px-3 py-1.5 rounded-xl bg-black/40 border border-white/10 text-xs font-mono">
              {NODES.map((n) => <option key={n} value={n}>Dest: {n}</option>)}
            </select>
            <button onClick={runRoutes} className="flex items-center gap-1.5 px-3.5 py-1.5 rounded-xl text-xs font-medium bg-[#36B7AD]/20 border border-[#36B7AD]/45 hover:bg-[#36B7AD]/30 transition">
              <Play className="w-3.5 h-3.5" /> Run Comparison
            </button>
          </div>
        </div>

        {routeComp && (
          <div className="grid grid-cols-1 md:grid-cols-2 gap-4 text-xs font-mono">
            {[routeComp.dijkstra, routeComp.astar].map((r: any) => (
              <div key={r.algorithm} className="bg-black/25 rounded-xl p-4 border border-white/10 space-y-2">
                <div className="flex items-center justify-between">
                  <span className="text-sm font-semibold text-[#36B7AD]">{r.algorithm}</span>
                  <span className="text-[#42C783]">{r.executionTimeMs.toFixed(4)} ms</span>
                </div>
                <div>Path: <span className="text-[#F0F0EC]">{(r.waypoints || []).join(' → ') || 'None'}</span></div>
                <div className="grid grid-cols-3 gap-2 pt-1 text-[11px]">
                  <div className="bg-white/5 p-2 rounded-lg">Dist: {Math.round(r.totalDistanceKm)} km</div>
                  <div className="bg-white/5 p-2 rounded-lg">Cost: {Math.round(r.totalCost)}</div>
                  <div className="bg-white/5 p-2 rounded-lg">Expanded: {r.nodesExpanded}</div>
                </div>
              </div>
            ))}
          </div>
        )}
      </div>

      {/* BFS vs DFS Traversal */}
      <div className="glass-panel rounded-2xl p-5 space-y-4">
        <div className="flex flex-wrap items-center justify-between gap-3">
          <h3 className="text-sm font-semibold">2. Airspace Connectivity Traversal: BFS & DFS</h3>
          <div className="flex items-center gap-2">
            <select value={startNode} onChange={(e) => setStartNode(e.target.value)} className="px-3 py-1.5 rounded-xl bg-black/40 border border-white/10 text-xs font-mono">
              {NODES.map((n) => <option key={n} value={n}>Start: {n}</option>)}
            </select>
            <select value={travAlgo} onChange={(e) => setTravAlgo(e.target.value as any)} className="px-3 py-1.5 rounded-xl bg-black/40 border border-white/10 text-xs font-mono">
              <option value="BFS">BFS (Queue)</option>
              <option value="DFS">DFS (Stack)</option>
            </select>
            <button onClick={runTraversal} className="flex items-center gap-1.5 px-3.5 py-1.5 rounded-xl text-xs font-medium bg-[#E6AA50]/20 border border-[#E6AA50]/45 hover:bg-[#E6AA50]/30 transition">
              <Play className="w-3.5 h-3.5" /> Run {travAlgo}
            </button>
          </div>
        </div>

        {travResult && (
          <div className="bg-black/25 rounded-xl p-4 border border-white/10 text-xs font-mono space-y-2">
            <div className="flex justify-between text-[#E6AA50]">
              <span>{travResult.algorithm} from {travResult.startNode}</span>
              <span>{travResult.nodesVisited} nodes · {travResult.edgesExplored} edges · {travResult.executionTimeMs.toFixed(4)} ms</span>
            </div>
            <div className="text-[#F0F0EC] leading-relaxed">
              {(travResult.visitedOrder || []).join(' → ')}
            </div>
          </div>
        )}
      </div>
    </div>
  );
};
