import React, { useEffect, useMemo, useRef, useState } from 'react';
import { Plus, Minus, Crosshair, Activity, Filter } from 'lucide-react';
import type { Aircraft, Airport, GeoPoint, Sector, Waypoint, WeatherZone } from '../types';
import type { PositionSnapshot } from '../useSimulation';

interface RadarCanvasProps {
  flights: Aircraft[];
  airports: Airport[];
  sectors: Sector[];
  weather: WeatherZone[];
  waypoints: Waypoint[];
  selectedAircraftId: string | null;
  running: boolean;
  speedMultiplier: number;
  actualTickHz: number;
  avgApiMs: number;
  connected: boolean;
  snapshotRef: React.MutableRefObject<PositionSnapshot>;
  onSelectAircraft: (ac: Aircraft | null) => void;
}

const DEFAULT_CENTER_LAT = 33.5605; // ISB hub radar center
const DEFAULT_CENTER_LON = 72.8526;

// Consistent backend-status colour mapping (matches radar legend)
export function getAircraftColor(ac: Aircraft): string {
  if (ac.emergency !== 'NONE' || ac.status === 'EMERGENCY') return '#F43F5E'; // Emergency (Crimson)
  if (ac.hasConflict) return '#E66B66';                                      // Conflict Warning (Red)
  if (ac.status === 'DIVERTED') return '#A78BFA';                            // Diverted (Violet)
  if (ac.status === 'HOLDING') return '#E6AA50';                             // Holding (Amber)
  if (ac.status === 'APPROACH' || ac.status === 'DESCENDING' || ac.status === 'LANDING') {
    return '#36B7AD';                                                        // Approach / Landing (Teal)
  }
  return '#42C783';                                                          // Normal En-route / Climbing (Green)
}

export const RadarCanvas: React.FC<RadarCanvasProps> = React.memo(({
  flights,
  airports,
  sectors,
  weather,
  waypoints,
  selectedAircraftId,
  running,
  speedMultiplier,
  actualTickHz,
  avgApiMs,
  connected,
  snapshotRef,
  onSelectAircraft,
}) => {
  const [zoom, setZoom] = useState(1.0);
  const [panOffset, setPanOffset] = useState({ lat: 0, lon: 0 });
  const [dragging, setDragging] = useState(false);

  const svgRef = useRef<SVGSVGElement | null>(null);
  const dragStartRef = useRef<{ x: number; y: number; lat: number; lon: number; pointerId: number } | null>(null);
  const dragMovedRef = useRef(false);
  const panRafRef = useRef<number>(0);
  const pendingWheelDeltaRef = useRef<{ dLat: number; dLon: number }>({ dLat: 0, dLon: 0 });
  const pendingDragPanRef = useRef<{ lat: number; lon: number } | null>(null);

  // Explicit overlay & declutter controls (no "All Routes" or extra route overlays)
  const [showSectors, setShowSectors] = useState(true);
  const [showWeather, setShowWeather] = useState(true);
  const [showNotams, setShowNotams] = useState(true);
  const [labelMode, setLabelMode] = useState<'auto' | 'minimal' | 'all'>('auto');
  const [statusFilter, setStatusFilter] = useState<string>('ALL');
  const [showPerf, setShowPerf] = useState(false);
  const showPerfRef = useRef(false);
  showPerfRef.current = showPerf;

  // Live FPS counter (only triggers React updates when Diagnostics panel is open)
  const [fps, setFps] = useState(0);

  // Direct SVG DOM node refs for zero-rerender native-Hz interpolation
  const aircraftGroupRefs = useRef<Map<string, SVGGElement>>(new Map());
  const lastPaintedPosRef = useRef<Map<string, { x: number; y: number }>>(new Map());
  const selectedSolidRef = useRef<SVGPolylineElement | null>(null);
  const selectedSolidTailRef = useRef<string>('');
  const selectedDottedRef = useRef<SVGPolylineElement | null>(null);
  const selectedDottedHeadRef = useRef<string>('');
  const emergencyRouteRefs = useRef<Map<string, { el: SVGPolylineElement; tail: string }>>(new Map());

  const width = 760;
  const height = 560;
  const cx = width / 2;
  const cy = height / 2;
  const degPerPx = 0.0052 / zoom;
  const degPerPxRef = useRef(degPerPx);
  degPerPxRef.current = degPerPx;

  const centerLat = DEFAULT_CENTER_LAT + panOffset.lat;
  const centerLon = DEFAULT_CENTER_LON + panOffset.lon;

  const renderCtxRef = useRef({
    centerLat,
    centerLon,
    degPerPx,
    selectedAircraftId,
  });
  renderCtxRef.current = { centerLat, centerLon, degPerPx, selectedAircraftId };

  useEffect(() => {
    lastPaintedPosRef.current.clear();
  }, [zoom, centerLat, centerLon]);

  // Non-passive wheel listener with rAF coalescing: trackpad/mouse wheel ALWAYS pans, NEVER zooms
  useEffect(() => {
    const svg = svgRef.current;
    if (!svg) return;

    const flushWheelPan = () => {
      panRafRef.current = 0;
      const { dLat, dLon } = pendingWheelDeltaRef.current;
      if (dLat === 0 && dLon === 0) return;
      pendingWheelDeltaRef.current = { dLat: 0, dLon: 0 };
      setPanOffset((prev) => ({
        lat: prev.lat + dLat,
        lon: prev.lon + dLon,
      }));
    };

    const onWheel = (e: WheelEvent) => {
      e.preventDefault();
      const scale = degPerPxRef.current;
      pendingWheelDeltaRef.current.dLat -= e.deltaY * scale * 0.85;
      pendingWheelDeltaRef.current.dLon += e.deltaX * scale * 0.85;
      if (!panRafRef.current) {
        panRafRef.current = window.requestAnimationFrame(flushWheelPan);
      }
    };

    svg.addEventListener('wheel', onWheel, { passive: false });
    return () => {
      svg.removeEventListener('wheel', onWheel);
      if (panRafRef.current) {
        window.cancelAnimationFrame(panRafRef.current);
        panRafRef.current = 0;
      }
    };
  }, []);

  // Native display refresh-rate (60/120/144Hz) aircraft & live route interpolation via direct SVG DOM updates
  useEffect(() => {
    if (!running) {
      setFps(0);
      return;
    }

    let rafId = 0;
    let frameCount = 0;
    let lastFpsCheck = performance.now();

    const tick = (now: number) => {
      if (!document.hidden) {
        const snap = snapshotRef.current;
        const t = Math.min(1, Math.max(0, (now - snap.receivedAtMs) / snap.intervalMs));
        const { centerLat: cLat, centerLon: cLon, degPerPx: dpp, selectedAircraftId: selId } = renderCtxRef.current;

        aircraftGroupRefs.current.forEach((groupEl, id) => {
          const curr = snap.currPositions.get(id);
          if (!curr) return;
          const prev = snap.prevPositions.get(id);
          let lat = curr.lat;
          let lon = curr.lon;
          if (prev && t < 0.999) {
            const dLat = curr.lat - prev.lat;
            const dLon = curr.lon - prev.lon;
            if (Math.abs(dLat) <= 0.45 && Math.abs(dLon) <= 0.45) {
              lat = prev.lat + dLat * t;
              lon = prev.lon + dLon * t;
            }
          }
          const x = cx + (lon - cLon) / dpp;
          const y = cy - (lat - cLat) / dpp;
          const prevPainted = lastPaintedPosRef.current.get(id);
          if (prevPainted && Math.abs(x - prevPainted.x) < 0.25 && Math.abs(y - prevPainted.y) < 0.25) {
            return;
          }
          lastPaintedPosRef.current.set(id, { x, y });
          const xStr = x.toFixed(2);
          const yStr = y.toFixed(2);
          groupEl.setAttribute('transform', `translate(${xStr}, ${yStr})`);

          if (id === selId) {
            if (selectedSolidRef.current && selectedSolidTailRef.current) {
              selectedSolidRef.current.setAttribute('points', `${xStr},${yStr} ${selectedSolidTailRef.current}`);
            }
            if (selectedDottedRef.current && selectedDottedHeadRef.current) {
              selectedDottedRef.current.setAttribute('points', `${selectedDottedHeadRef.current} ${xStr},${yStr}`);
            }
          }

          const emEntry = emergencyRouteRefs.current.get(id);
          if (emEntry && emEntry.tail) {
            emEntry.el.setAttribute('points', `${xStr},${yStr} ${emEntry.tail}`);
          }
        });

        frameCount++;
        if (now - lastFpsCheck >= 1000) {
          if (showPerfRef.current) {
            setFps(Math.round((frameCount * 1000) / (now - lastFpsCheck)));
          }
          frameCount = 0;
          lastFpsCheck = now;
        }
      }
      rafId = window.requestAnimationFrame(tick);
    };

    rafId = window.requestAnimationFrame(tick);
    return () => window.cancelAnimationFrame(rafId);
  }, [running, snapshotRef, cx, cy]);

  const project = (lat: number, lon: number) => ({
    x: cx + (lon - centerLon) / degPerPx,
    y: cy - (lat - centerLat) / degPerPx,
  });

  // Compute current interpolated position for initial render alignment on each poll/pan/zoom
  const getInterpolatedPos = (ac: Aircraft): GeoPoint => {
    const snap = snapshotRef.current;
    const prev = snap.prevPositions.get(ac.id);
    const curr = snap.currPositions.get(ac.id) || ac.position;
    if (!prev || !running) return curr;
    const t = Math.min(1, Math.max(0, (performance.now() - snap.receivedAtMs) / snap.intervalMs));
    if (t >= 0.999) return curr;
    const dLat = curr.lat - prev.lat;
    const dLon = curr.lon - prev.lon;
    if (Math.abs(dLat) > 0.45 || Math.abs(dLon) > 0.45) {
      return curr;
    }
    return {
      lat: prev.lat + dLat * t,
      lon: prev.lon + dLon * t,
    };
  };

  // Apply user filter while keeping selected aircraft always visible
  const filteredFlights = useMemo(() => {
    return flights.filter((f) => {
      if (f.status === 'LANDED' || f.status === 'CANCELLED') return false;
      if (f.id === selectedAircraftId) return true;
      if (statusFilter === 'ALL') return true;
      if (statusFilter === 'ALERTS') return f.hasConflict || f.emergency !== 'NONE' || f.status === 'EMERGENCY';
      if (statusFilter === 'APPROACH') return f.status === 'APPROACH' || f.status === 'DESCENDING' || f.status === 'LANDING';
      if (statusFilter === 'HOLDING') return f.status === 'HOLDING';
      if (statusFilter === 'DIVERTED') return f.status === 'DIVERTED';
      return f.origin === statusFilter || f.destination === statusFilter;
    });
  }, [flights, statusFilter, selectedAircraftId]);

  // Project visible aircraft and run lightweight screen-space label collision avoidance
  const visibleFlights = useMemo(() => {
    const items = filteredFlights
      .map((f) => {
        const pos = getInterpolatedPos(f);
        const pt = project(pos.lat, pos.lon);
        return { f, pos, pt };
      })
      .filter(({ pt, f }) =>
        f.id === selectedAircraftId || (pt.x >= -24 && pt.x <= width + 24 && pt.y >= -24 && pt.y <= height + 24)
      );

    items.sort((a, b) => {
      const score = (x: Aircraft) =>
        (x.id === selectedAircraftId ? 100 : 0) +
        (x.emergency !== 'NONE' ? 50 : 0) +
        (x.hasConflict ? 30 : 0);
      return score(b.f) - score(a.f);
    });

    const placedBoxes: { x: number; y: number; w: number; h: number }[] = [];
    return items.map((item) => {
      const isPriority =
        item.f.id === selectedAircraftId ||
        item.f.emergency !== 'NONE' ||
        item.f.hasConflict;

      let showTag = false;
      if (labelMode === 'all') {
        showTag = true;
      } else if (labelMode === 'minimal') {
        showTag = isPriority;
      } else {
        if (isPriority) {
          showTag = true;
        } else if (zoom >= 0.65 && placedBoxes.length < 18) {
          const box = { x: item.pt.x + 10, y: item.pt.y - 20, w: 68, h: 42 };
          const overlaps = placedBoxes.some(
            (b) => !(box.x + box.w < b.x || box.x > b.x + b.w || box.y + box.h < b.y || box.y > b.y + b.h)
          );
          if (!overlaps) {
            showTag = true;
            placedBoxes.push(box);
          }
        }
      }
      if (showTag && isPriority) {
        placedBoxes.push({ x: item.pt.x + 10, y: item.pt.y - 20, w: 68, h: 42 });
      }
      return { ...item, showTag };
    });
  }, [filteredFlights, zoom, centerLat, centerLon, labelMode, selectedAircraftId, running]);

  // Single source of truth: always resolve selected aircraft strictly by unique aircraft ID
  const selectedItem = selectedAircraftId
    ? visibleFlights.find((v) => v.f.id === selectedAircraftId) || null
    : null;
  const selectedFlight = selectedAircraftId
    ? selectedItem?.f || flights.find((f) => f.id === selectedAircraftId) || null
    : null;

  // Click-and-drag pan with pointer capture and movement threshold so clicking aircraft is never broken
  const handlePointerDown = (e: React.PointerEvent<SVGSVGElement>) => {
    if ((e.target as HTMLElement).closest('[data-aircraft-hit="true"]')) return;
    dragMovedRef.current = false;
    setDragging(true);
    dragStartRef.current = {
      x: e.clientX,
      y: e.clientY,
      lat: panOffset.lat,
      lon: panOffset.lon,
      pointerId: e.pointerId,
    };
    e.currentTarget.setPointerCapture(e.pointerId);
  };

  const handlePointerMove = (e: React.PointerEvent<SVGSVGElement>) => {
    if (!dragging || !dragStartRef.current) return;
    const dx = e.clientX - dragStartRef.current.x;
    const dy = e.clientY - dragStartRef.current.y;
    if (Math.abs(dx) > 4 || Math.abs(dy) > 4) {
      dragMovedRef.current = true;
    }
    pendingDragPanRef.current = {
      lat: dragStartRef.current.lat + dy * degPerPx,
      lon: dragStartRef.current.lon - dx * degPerPx,
    };
    if (!panRafRef.current) {
      panRafRef.current = window.requestAnimationFrame(() => {
        panRafRef.current = 0;
        if (pendingDragPanRef.current) {
          setPanOffset(pendingDragPanRef.current);
          pendingDragPanRef.current = null;
        }
      });
    }
  };

  const handlePointerUp = (e: React.PointerEvent<SVGSVGElement>) => {
    if (dragStartRef.current && e.currentTarget.hasPointerCapture(dragStartRef.current.pointerId)) {
      e.currentTarget.releasePointerCapture(dragStartRef.current.pointerId);
    }
    setDragging(false);
    dragStartRef.current = null;
  };

  const resetView = () => {
    setZoom(1.0);
    setPanOffset({ lat: 0, lon: 0 });
  };

  // Memoize Layer 1 (Static Radar Backdrop) so 2 Hz flight updates never reconcile static geometry
  const staticBackdropLayer = useMemo(() => (
    <svg
      viewBox={`0 0 ${width} ${height}`}
      aria-hidden="true"
      className="absolute inset-0 w-full h-full pointer-events-none select-none"
      style={{ contain: 'strict' }}
    >
      {/* Subtle Geographic Contour Polylines */}
      <path
        d="M 110 80 Q 175 130 155 215 T 130 370 Q 185 450 290 480 T 520 455 Q 620 405 645 280 T 580 110 Q 480 55 360 75 T 110 80"
        fill="none"
        stroke="rgba(166,176,171,0.08)"
        strokeWidth="1.2"
      />

      {/* Sector Boundaries */}
      {showSectors &&
        sectors.map((sec) => {
          const tl = project(sec.maxLat, sec.minLon);
          const br = project(sec.minLat, sec.maxLon);
          const w = br.x - tl.x;
          const h = br.y - tl.y;
          if (w <= 0 || h <= 0) return null;
          return (
            <g key={sec.id}>
              <rect
                x={tl.x}
                y={tl.y}
                width={w}
                height={h}
                fill={sec.restricted ? 'rgba(230,107,102,0.08)' : sec.overloaded ? 'rgba(230,170,80,0.05)' : 'none'}
                stroke={sec.restricted ? 'rgba(230,107,102,0.35)' : 'rgba(54,183,173,0.14)'}
                strokeDasharray="4 4"
                strokeWidth="1"
              />
              {zoom < 0.75 && (
                <text x={tl.x + 6} y={tl.y + 14} fill="rgba(166,176,171,0.45)" fontSize="9" fontFamily="JetBrains Mono">
                  {sec.id} ({sec.currentAircraftCount}/{sec.capacity})
                </text>
              )}
            </g>
          );
        })}

      {/* Weather Hazard Zones */}
      {showWeather &&
        weather
          .filter((w) => w.active)
          .map((w) => {
            const p = project(w.center.lat, w.center.lon);
            const rPx = Math.max(16, (w.radiusKm / 111.32) / degPerPx);
            return (
              <g key={w.id}>
                <circle
                  cx={p.x}
                  cy={p.y}
                  r={rPx}
                  fill={w.type === 'THUNDERSTORM' ? 'rgba(230,170,80,0.11)' : 'rgba(54,183,173,0.08)'}
                  stroke={w.type === 'THUNDERSTORM' ? 'rgba(230,170,80,0.4)' : 'rgba(54,183,173,0.32)'}
                  strokeDasharray="3 3"
                />
                <text x={p.x} y={p.y - rPx - 4} textAnchor="middle" fill="#E6AA50" fontSize="9" opacity="0.8">
                  {w.type}
                </text>
              </g>
            );
          })}

      {/* NOTAM Restricted Waypoints */}
      {showNotams &&
        waypoints
          .filter((wp) => wp.restricted)
          .map((wp) => {
            const p = project(wp.position.lat, wp.position.lon);
            return (
              <g key={wp.id}>
                <circle cx={p.x} cy={p.y} r="22" fill="rgba(230,107,102,0.16)" stroke="#E66B66" strokeDasharray="4 2" />
                <text x={p.x} y={p.y + 32} textAnchor="middle" fill="#E66B66" fontSize="9" fontFamily="JetBrains Mono">
                  NOTAM: {wp.id}
                </text>
              </g>
            );
          })}

      {/* Concentric Radar Range Rings & Crosshairs */}
      {[72, 138, 204, 244].map((r, idx) => (
        <circle
          key={r}
          cx={cx}
          cy={cy}
          r={r}
          fill="none"
          stroke={idx === 3 ? 'rgba(240,240,236,0.16)' : 'rgba(240,240,236,0.08)'}
          strokeWidth="1"
        />
      ))}
      {[0, 30, 60, 90, 120, 150].map((deg) => {
        const rad = (deg * Math.PI) / 180;
        return (
          <line
            key={deg}
            x1={cx + Math.cos(rad) * 244}
            y1={cy + Math.sin(rad) * 244}
            x2={cx - Math.cos(rad) * 244}
            y2={cy - Math.sin(rad) * 244}
            stroke="rgba(240,240,236,0.07)"
            strokeDasharray="3 4"
          />
        );
      })}

      <text x={cx} y={cy - 254} textAnchor="middle" fill="#A6B0AB" fontSize="12" fontWeight="500">N</text>
      <text x={cx} y={cy + 264} textAnchor="middle" fill="#A6B0AB" fontSize="12" fontWeight="500">S</text>
      <text x={cx + 258} y={cy + 4} textAnchor="middle" fill="#A6B0AB" fontSize="12" fontWeight="500">E</text>
      <text x={cx - 258} y={cy + 4} textAnchor="middle" fill="#A6B0AB" fontSize="12" fontWeight="500">W</text>

      {/* Center Beacon (pure SVG paths — avoids slow <foreignObject> rasterization) */}
      <circle cx={cx} cy={cy} r="18" fill="rgba(16,23,21,0.9)" stroke="rgba(240,240,236,0.24)" strokeWidth="1.2" />
      <g transform={`translate(${cx}, ${cy})`} fill="none" stroke="#A6B0AB" strokeWidth="1.2" strokeLinecap="round">
        <circle r="1.8" fill="#A6B0AB" stroke="none" />
        <path d="M -4.2 -3.2 A 5.2 5.2 0 0 0 -4.2 3.2 M 4.2 -3.2 A 5.2 5.2 0 0 1 4.2 3.2" />
        <path d="M -7 -5.3 A 8.8 8.8 0 0 0 -7 5.3 M 7 -5.3 A 8.8 8.8 0 0 1 7 5.3" opacity="0.7" />
      </g>

      {/* Airport Markers */}
      {airports.map((ap) => {
        const p = project(ap.position.lat, ap.position.lon);
        if (p.x < 10 || p.x > width - 10 || p.y < 10 || p.y > height - 10) return null;
        const isClosed = !ap.open;
        const isPartial = ap.operationalStatus === 'PARTIALLY_OPERATIONAL';
        const fill = isClosed ? '#E66B66' : isPartial ? '#E6AA50' : '#36B7AD';
        return (
          <g key={ap.code}>
            <rect x={p.x - 4.5} y={p.y - 4.5} width="9" height="9" rx="2" fill={fill} opacity="0.92" />
            {isClosed && (
              <circle cx={p.x} cy={p.y} r="9" fill="none" stroke="#E66B66" strokeWidth="1.2" strokeDasharray="2 2" />
            )}
            <text x={p.x + 8} y={p.y + 3} fill={isClosed ? '#E66B66' : '#C4CEC9'} fontSize="10" fontFamily="JetBrains Mono" fontWeight="600">
              {ap.code}
              {isClosed ? ' [UNAVAIL]' : isPartial ? ' [1 RWY]' : ''}
            </text>
          </g>
        );
      })}
    </svg>
  ), [showSectors, showWeather, showNotams, sectors, weather, waypoints, airports, zoom, centerLat, centerLon, degPerPx, cx, cy]);

  // Memoize Layer 2 (Lightweight 3-sliver solid SVG wedge — single GPU texture, zero gradient shader cost)
  const sweepLayer = useMemo(() => (
    <div
      aria-hidden="true"
      className="absolute inset-0 pointer-events-none flex items-center justify-center overflow-hidden"
      style={{ contain: 'strict' }}
    >
      <svg
        viewBox="-244 -244 488 488"
        className={`aspect-square h-[87.14%] max-w-full ${running ? 'radar-sweep' : ''}`}
      >
        <path d="M 0 0 L -210 -120 A 244 244 0 0 1 -194 -148 Z" fill="rgba(230,170,80,0.05)" />
        <path d="M 0 0 L -194 -148 A 244 244 0 0 1 -180 -164 Z" fill="rgba(230,170,80,0.10)" />
        <path d="M 0 0 L -180 -164 A 244 244 0 0 1 -170 -174 Z" fill="rgba(230,170,80,0.17)" />
        <line x1="0" y1="0" x2="-170" y2="-174" stroke="rgba(230,170,80,0.28)" strokeWidth="1.2" />
      </svg>
    </div>
  ), [running]);

  return (
    <div className="relative radar-surface rounded-2xl overflow-hidden flex flex-col h-full min-h-[540px]">
      {/* Top Overlay & Declutter Toolbar */}
      <div className="absolute top-3 left-3 right-3 z-10 flex flex-wrap items-center justify-between gap-1.5 pointer-events-none">
        <div className="flex flex-wrap items-center gap-1.5 pointer-events-auto">
          <button
            onClick={() => { setZoom(1.0); setPanOffset({ lat: 0, lon: 0 }); }}
            className={`px-2.5 py-1 rounded-lg text-[11px] border transition ${
              zoom >= 0.85 && panOffset.lat === 0 && panOffset.lon === 0
                ? 'bg-[#36B7AD]/20 border-[#36B7AD]/45 text-[#F0F0EC]'
                : 'bg-black/40 border-white/10 text-[#A6B0AB] hover:text-white'
            }`}
          >
            ISB Sector
          </button>
          <button
            onClick={() => { setZoom(0.28); setPanOffset({ lat: -3.0, lon: -4.0 }); }}
            className={`px-2.5 py-1 rounded-lg text-[11px] border transition ${
              zoom < 0.85
                ? 'bg-[#36B7AD]/20 border-[#36B7AD]/45 text-[#F0F0EC]'
                : 'bg-black/40 border-white/10 text-[#A6B0AB] hover:text-white'
            }`}
          >
            Full Network
          </button>

          {[
            { label: 'Sectors', active: showSectors, toggle: () => setShowSectors(!showSectors) },
            { label: 'Weather', active: showWeather, toggle: () => setShowWeather(!showWeather) },
            { label: 'NOTAMs', active: showNotams, toggle: () => setShowNotams(!showNotams) },
          ].map((btn) => (
            <button
              key={btn.label}
              onClick={btn.toggle}
              className={`px-2 py-1 rounded-lg text-[11px] border transition ${
                btn.active
                  ? 'bg-white/12 border-white/25 text-[#F0F0EC]'
                  : 'bg-black/40 border-white/10 text-[#A6B0AB] hover:text-white'
              }`}
            >
              {btn.label}
            </button>
          ))}

          <button
            onClick={() => setLabelMode((m) => (m === 'auto' ? 'minimal' : m === 'minimal' ? 'all' : 'auto'))}
            className="px-2 py-1 rounded-lg text-[11px] border bg-black/40 border-white/15 text-[#F0F0EC] hover:bg-white/10 transition"
            title="Cycle aircraft label density"
          >
            Labels: {labelMode}
          </button>
        </div>

        <div className="flex items-center gap-1.5 pointer-events-auto">
          <div className="flex items-center gap-1 px-2 py-1 rounded-lg bg-black/50 border border-white/15">
            <Filter className="w-3 h-3 text-[#A6B0AB]" />
            <select
              value={statusFilter}
              onChange={(e) => setStatusFilter(e.target.value)}
              className="bg-transparent text-[11px] text-[#F0F0EC] focus:outline-none"
            >
              <option value="ALL" className="bg-[#101715]">All Traffic ({flights.length})</option>
              <option value="ALERTS" className="bg-[#101715]">Conflicts & Emergencies</option>
              <option value="APPROACH" className="bg-[#101715]">Approach / Landing</option>
              <option value="HOLDING" className="bg-[#101715]">Holding</option>
              <option value="DIVERTED" className="bg-[#101715]">Diverted</option>
              {airports.map((ap) => (
                <option key={ap.code} value={ap.code} className="bg-[#101715]">
                  Airport: {ap.code}
                </option>
              ))}
            </select>
          </div>

          <button
            onClick={() => setShowPerf(!showPerf)}
            title="Toggle Performance Diagnostics"
            className={`p-1.5 rounded-lg border transition ${
              showPerf
                ? 'bg-[#36B7AD]/25 border-[#36B7AD]/50 text-[#36B7AD]'
                : 'bg-black/40 border-white/10 text-[#A6B0AB] hover:text-white'
            }`}
          >
            <Activity className="w-3.5 h-3.5" />
          </button>
        </div>
      </div>

      {/* Optional Performance Diagnostics Panel */}
      {showPerf && (
        <div className="absolute top-12 right-3 z-20 glass-modal rounded-xl p-3 text-[11px] font-mono space-y-1 min-w-[205px]">
          <div className="text-[#36B7AD] font-semibold pb-0.5 border-b border-white/10">Radar Diagnostics</div>
          <div className="flex justify-between"><span className="text-[#A6B0AB]">Sim Speed:</span><span>{speedMultiplier}x</span></div>
          <div className="flex justify-between"><span className="text-[#A6B0AB]">C++ Tick Rate:</span><span>{actualTickHz.toFixed(1)} Hz</span></div>
          <div className="flex justify-between"><span className="text-[#A6B0AB]">Render FPS:</span><span className="text-[#42C783]">{running ? `${fps} FPS` : 'PAUSED (0)'}</span></div>
          <div className="flex justify-between"><span className="text-[#A6B0AB]">Avg API Latency:</span><span>{avgApiMs.toFixed(1)} ms</span></div>
          <div className="flex justify-between"><span className="text-[#A6B0AB]">Rendered Fleet:</span><span>{visibleFlights.length} / {flights.length}</span></div>
          <div className="flex justify-between"><span className="text-[#A6B0AB]">Backend:</span><span className={connected ? 'text-[#42C783]' : 'text-[#E66B66]'}>{connected ? 'Connected' : 'Offline'}</span></div>
        </div>
      )}

      {/* Layer 1: Static Radar Grid, Sectors, Weather, NOTAMs & Airports (GPU-cached) */}
      {staticBackdropLayer}

      {/* Layer 2: Pure CSS GPU-Composited Radar Sweep Wedge (0ms main-thread & 0 SVG repaint) */}
      {sweepLayer}

      {/* Layer 3: Lightweight Interactive Aircraft & Routes SVG (trackpad/wheel pans, drag pans, ONLY + / - buttons zoom) */}
      <svg
        ref={svgRef}
        viewBox={`0 0 ${width} ${height}`}
        style={{ touchAction: 'none' }}
        onPointerDown={handlePointerDown}
        onPointerMove={handlePointerMove}
        onPointerUp={handlePointerUp}
        onPointerCancel={handlePointerUp}
        onClick={(e) => {
          if (dragMovedRef.current) {
            dragMovedRef.current = false;
            return;
          }
          if (!(e.target as HTMLElement).closest('[data-aircraft-hit="true"]')) {
            onSelectAircraft(null);
          }
        }}
        className={`relative z-[1] w-full h-full select-none ${dragging ? 'cursor-grabbing' : 'cursor-grab'}`}
      >

        {/* ACTIVE EMERGENCY ROUTES: SOLID RED LINE for any emergency aircraft (zero duplicates) */}
        {visibleFlights
          .filter(({ f }) => f.emergency !== 'NONE' || f.status === 'EMERGENCY')
          .map(({ f, pos }) => {
            const livePt = project(pos.lat, pos.lon);
            const routePts = f.routePoints || [];
            const nextIdx = Math.max(0, Math.min(f.currentWaypointIndex ?? 1, routePts.length));
            const remaining = routePts.slice(nextIdx).map((rp) => project(rp.lat, rp.lon));
            const redTailStr = remaining.map((p) => `${p.x.toFixed(2)},${p.y.toFixed(2)}`).join(' ');
            const redPointsStr =
              remaining.length >= 1
                ? `${livePt.x.toFixed(2)},${livePt.y.toFixed(2)} ${redTailStr}`
                : '';
            const destPt = remaining.length > 0 ? remaining[remaining.length - 1] : null;
            return (
              <g key={`emergency-route-${f.id}`}>
                {redPointsStr && (
                  <polyline
                    ref={(el) => {
                      if (el) emergencyRouteRefs.current.set(f.id, { el, tail: redTailStr });
                      else emergencyRouteRefs.current.delete(f.id);
                    }}
                    points={redPointsStr}
                    fill="none"
                    stroke="#EF4444"
                    strokeWidth="2.8"
                    strokeLinecap="round"
                    strokeLinejoin="round"
                  />
                )}
                {destPt && (
                  <>
                    <circle cx={destPt.x} cy={destPt.y} r="6" fill="rgba(239,68,68,0.28)" stroke="#EF4444" strokeWidth="1.6" />
                    <text
                      x={destPt.x + 9}
                      y={destPt.y - 7}
                      fill="#EF4444"
                      fontSize="10"
                      fontFamily="JetBrains Mono"
                      fontWeight="700"
                    >
                      EMRG DEST: {f.destination}
                    </text>
                  </>
                )}
              </g>
            );
          })}

        {/* STRICT SELECTED AIRCRAFT ROUTE: 1 DOTTED TRAVELLED + 1 SOLID REMAINING (+ preserved previous route if rerouted/diverted) */}
        {selectedFlight && (() => {
          const isEmerg = selectedFlight.emergency !== 'NONE' || selectedFlight.status === 'EMERGENCY';
          const livePos = selectedItem ? selectedItem.pos : selectedFlight.position;
          const livePt = project(livePos.lat, livePos.lon);

          // Preserved previous route (when rerouted or diverted)
          const prevRoutePts = (selectedFlight.previousRoutePoints || []).map((rp) => project(rp.lat, rp.lon));
          const prevPointsStr = prevRoutePts.length >= 2 ? prevRoutePts.map((p) => `${p.x},${p.y}`).join(' ') : '';

          // 1. Already travelled route (from authoritative travelledPath up to current live position)
          const travelledPts = (selectedFlight.travelledPath || []).map((rp) => project(rp.lat, rp.lon));
          const dottedHeadStr = travelledPts.map((p) => `${p.x.toFixed(2)},${p.y.toFixed(2)}`).join(' ');
          selectedDottedHeadRef.current = dottedHeadStr;
          const dottedPointsStr =
            travelledPts.length >= 1
              ? `${dottedHeadStr} ${livePt.x.toFixed(2)},${livePt.y.toFixed(2)}`
              : '';

          // 2. Remaining planned route (for non-emergency; emergency solid red line is already drawn above without duplication)
          const routePts = selectedFlight.routePoints || [];
          const nextIdx = Math.max(0, Math.min(selectedFlight.currentWaypointIndex ?? 1, routePts.length));
          const remainingWaypoints = routePts.slice(nextIdx).map((rp) => project(rp.lat, rp.lon));
          const solidTailStr = remainingWaypoints.map((p) => `${p.x.toFixed(2)},${p.y.toFixed(2)}`).join(' ');
          selectedSolidTailRef.current = !isEmerg ? solidTailStr : '';
          const solidPointsStr =
            !isEmerg && remainingWaypoints.length >= 1
              ? `${livePt.x.toFixed(2)},${livePt.y.toFixed(2)} ${solidTailStr}`
              : '';
          const destPt = !isEmerg && remainingWaypoints.length > 0 ? remainingWaypoints[remainingWaypoints.length - 1] : null;

          return (
            <g key={`selected-route-${selectedFlight.id}`} data-selected-route-id={selectedFlight.id}>
              {/* PRESERVED PREVIOUS REMAINING ROUTE (amber/orange dashed, starts from reroute point only) */}
              {prevPointsStr && (
                <polyline
                  points={prevPointsStr}
                  fill="none"
                  stroke="#F59E0B"
                  strokeWidth="2.0"
                  strokeDasharray="6 5"
                  opacity="0.85"
                />
              )}

              {/* LIGHT BLUE DOTTED LINE: Already travelled route */}
              {dottedPointsStr && (
                <polyline
                  ref={selectedDottedRef}
                  points={dottedPointsStr}
                  fill="none"
                  stroke="#7DD3FC"
                  strokeWidth="2.0"
                  strokeDasharray="2 6"
                  strokeLinecap="round"
                  opacity="0.82"
                />
              )}

              {/* SOLID BLUE LINE: Remaining planned route (normal aircraft) */}
              {solidPointsStr && (
                <polyline
                  ref={selectedSolidRef}
                  points={solidPointsStr}
                  fill="none"
                  stroke="#38BDF8"
                  strokeWidth="2.5"
                  strokeLinecap="round"
                  strokeLinejoin="round"
                />
              )}

              {/* Destination marker for the selected normal aircraft */}
              {destPt && (
                <>
                  <circle cx={destPt.x} cy={destPt.y} r="4.5" fill="#38BDF8" stroke="#0B1715" strokeWidth="1.2" />
                  <text
                    x={destPt.x + 8}
                    y={destPt.y - 6}
                    fill="#38BDF8"
                    fontSize="10"
                    fontFamily="JetBrains Mono"
                    fontWeight="600"
                  >
                    DEST: {selectedFlight.destination}
                  </text>
                </>
              )}
            </g>
          );
        })()}

        {/* Aircraft Symbols & Collision-Free Callsign Tags */}
        {visibleFlights.map(({ f, pt, showTag }) => {
          const color = getAircraftColor(f);
          const isSelected = f.id === selectedAircraftId;
          const isEmergency = f.emergency !== 'NONE' || f.status === 'EMERGENCY';
          return (
            <g
              key={f.id}
              ref={(el) => {
                if (el) aircraftGroupRefs.current.set(f.id, el);
                else {
                  aircraftGroupRefs.current.delete(f.id);
                  lastPaintedPosRef.current.delete(f.id);
                }
              }}
              data-aircraft-hit="true"
              transform={`translate(${pt.x.toFixed(2)}, ${pt.y.toFixed(2)})`}
              onClick={(e) => {
                e.stopPropagation();
                onSelectAircraft(f);
              }}
              className="cursor-pointer"
            >
              <circle r="14" fill="transparent" />

              {isSelected && (
                <circle r="15" fill="rgba(251,191,36,0.14)" stroke="#FBBF24" strokeWidth="1.8" />
              )}
              {isEmergency && (
                <circle r="18" fill="rgba(244,63,94,0.18)" stroke="#F43F5E" strokeWidth="1.6" strokeDasharray="4 2" />
              )}
              {f.hasConflict && !isEmergency && (
                <circle r="16" fill="rgba(230,107,102,0.16)" stroke="#E66B66" strokeWidth="1.3" strokeDasharray="3 2" />
              )}

              <g transform={`rotate(${f.headingDeg})`}>
                <path
                  d="M0,-8 L2,-2 L8,1 L8,3 L2,2 L1.5,6 L4,7.5 L4,9 L0,8 L-4,9 L-4,7.5 L-1.5,6 L-2,2 L-8,3 L-8,1 L-2,-2 Z"
                  fill={color}
                />
              </g>

              {showTag && (
                <g transform="translate(12, -20)">
                  <rect
                    width={isEmergency ? '84' : '66'}
                    height={isEmergency ? '50' : '40'}
                    rx="7"
                    fill={isEmergency ? 'rgba(60, 12, 22, 0.92)' : 'rgba(14, 24, 22, 0.86)'}
                    stroke={isSelected ? '#FBBF24' : isEmergency ? '#F43F5E' : 'rgba(255,255,255,0.15)'}
                    strokeWidth={isSelected || isEmergency ? '1.4' : '1'}
                  />
                  <text x="6" y="13" fill="#F0F0EC" fontSize="9.5" fontWeight="600" fontFamily="JetBrains Mono">
                    {f.callsign}
                  </text>
                  <text x="6" y="24" fill="#A6B0AB" fontSize="8.5" fontFamily="JetBrains Mono">
                    FL{String(f.flightLevel).padStart(3, '0')} · {Math.round(f.speedKts)}k
                  </text>
                  {isEmergency ? (
                    <>
                      <text x="6" y="35" fill="#F43F5E" fontSize="8" fontWeight="700" fontFamily="JetBrains Mono">
                        {f.emergencyPriority || 'CRITICAL'} EMRG
                      </text>
                      <text x="6" y="45" fill="#FCA5A5" fontSize="7.5" fontFamily="JetBrains Mono">
                        {f.emergency.replace('_', ' ').slice(0, 13)}
                      </text>
                    </>
                  ) : (
                    <text x="6" y="34" fill="#A6B0AB" fontSize="8.5" fontFamily="JetBrains Mono">
                      {f.origin}→{f.destination}
                    </text>
                  )}
                </g>
              )}
            </g>
          );
        })}
      </svg>

      {/* Bottom-Left Explicit Zoom (+ / -) & Recenter Controls */}
      <div className="absolute bottom-14 left-4 z-10 bg-[#0B1715]/90 border border-white/15 shadow-lg rounded-xl flex flex-col overflow-hidden">
        <button
          onClick={() => setZoom((z) => Math.min(2.8, Number((z * 1.25).toFixed(2))))}
          className="p-2 hover:bg-white/10 transition border-b border-white/10"
          title="Zoom in (+)"
        >
          <Plus className="w-4 h-4 text-[#F0F0EC]" />
        </button>
        <button
          onClick={() => setZoom((z) => Math.max(0.22, Number((z / 1.25).toFixed(2))))}
          className="p-2 hover:bg-white/10 transition border-b border-white/10"
          title="Zoom out (-)"
        >
          <Minus className="w-4 h-4 text-[#F0F0EC]" />
        </button>
        <button
          onClick={resetView}
          className="p-2 hover:bg-white/10 transition"
          title="Recenter on ISB"
        >
          <Crosshair className="w-4 h-4 text-[#36B7AD]" />
        </button>
      </div>

      {/* Status & Route Colour Legend */}
      <div className="absolute bottom-2.5 left-1/2 -translate-x-1/2 z-10 flex flex-wrap items-center justify-center gap-x-3.5 gap-y-1 text-[11px] text-[#C4CEC9] bg-[#0B1715]/92 px-4 py-1.5 rounded-full border border-white/12 max-w-[95%]">
        <span className="flex items-center gap-1.5"><span className="w-2.5 h-2.5 rounded-full bg-[#42C783]" /> En-route</span>
        <span className="flex items-center gap-1.5"><span className="w-2.5 h-2.5 rounded-full bg-[#36B7AD]" /> Approach</span>
        <span className="flex items-center gap-1.5"><span className="w-2.5 h-2.5 rounded-full bg-[#E6AA50]" /> Holding</span>
        <span className="flex items-center gap-1.5"><span className="w-2.5 h-2.5 rounded-full bg-[#A78BFA]" /> Diverted</span>
        <span className="flex items-center gap-1.5"><span className="w-2.5 h-2.5 rounded-full bg-[#E66B66]" /> Conflict</span>
        <span className="flex items-center gap-1.5"><span className="w-2.5 h-2.5 rounded-full bg-[#F43F5E]" /> Emergency</span>
        <span className="flex items-center gap-1.5"><span className="w-4 h-0.5 bg-[#38BDF8]" /> Active Route</span>
        <span className="flex items-center gap-1.5"><span className="w-4 border-t-2 border-dotted border-[#7DD3FC]" /> Travelled</span>
        <span className="flex items-center gap-1.5"><span className="w-4 border-t-2 border-dashed border-[#F59E0B]" /> Prev Remaining</span>
        <span className="flex items-center gap-1.5"><span className="w-4 h-0.5 bg-[#EF4444]" /> Emergency Route</span>
      </div>
    </div>
  );
});
