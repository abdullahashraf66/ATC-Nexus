import React, { useCallback, useEffect, useLayoutEffect, useRef, useState } from 'react';
import {
  Home,
  Plane,
  Building2,
  Layers,
  Cloud,
  AlertTriangle,
  BarChart3,
  FileWarning,
  Truck,
  Cpu,
  ScrollText,
  Settings,
  MoreHorizontal,
  Bell,
  Calendar,
  User,
  Play,
  Pause,
  RotateCcw,
  ArrowRight,
  Info,
} from 'lucide-react';
import type { AlertItem, NavPage } from '../types';
import { ConfirmModal } from './ConfirmModal';

interface MainLayoutProps {
  activePage: NavPage;
  onNavigate: (page: NavPage) => void;
  simTimeSec: number;
  running: boolean;
  speedMultiplier: number;
  connected: boolean;
  alerts: AlertItem[];
  weatherSummary: string;
  onToggleRun: () => void;
  onChangeSpeed: (mult: number) => void;
  onReset: () => void;
  children: React.ReactNode;
}

const NAV_ITEMS: { id: NavPage; label: string; icon: React.ComponentType<{ className?: string }> }[] = [
  { id: 'dashboard', label: 'Dashboard', icon: Home },
  { id: 'flights', label: 'Flight Queue', icon: Plane },
  { id: 'airports', label: 'Airports', icon: Building2 },
  { id: 'airspace', label: 'Airspace', icon: Layers },
  { id: 'weather', label: 'Weather', icon: Cloud },
  { id: 'emergencies', label: 'Emergencies', icon: AlertTriangle },
  { id: 'analytics', label: 'Analytics', icon: BarChart3 },
  { id: 'notams', label: 'NOTAM Management', icon: FileWarning },
  { id: 'ground', label: 'Ground Operations', icon: Truck },
  { id: 'dsa', label: 'DSA Laboratory', icon: Cpu },
  { id: 'events', label: 'Event Logs', icon: ScrollText },
  { id: 'settings', label: 'Settings', icon: Settings },
];

function formatLiveClock(now: Date): string {
  const weekdays = ['Sun', 'Mon', 'Tue', 'Wed', 'Thu', 'Fri', 'Sat'];
  const months = ['Jan', 'Feb', 'Mar', 'Apr', 'May', 'Jun', 'Jul', 'Aug', 'Sep', 'Oct', 'Nov', 'Dec'];
  const dayName = weekdays[now.getDay()];
  const day = String(now.getDate()).padStart(2, '0');
  const month = months[now.getMonth()];
  const year = now.getFullYear();
  const hh = String(now.getHours()).padStart(2, '0');
  const mm = String(now.getMinutes()).padStart(2, '0');
  const ss = String(now.getSeconds()).padStart(2, '0');

  let tz = '';
  try {
    const resolvedTz = Intl.DateTimeFormat().resolvedOptions().timeZone;
    if (resolvedTz === 'Asia/Karachi') {
      tz = 'PKT';
    } else {
      const part = Intl.DateTimeFormat('en-US', { timeZoneName: 'short' })
        .formatToParts(now)
        .find((p) => p.type === 'timeZoneName')?.value;
      tz = part ?? '';
    }
  } catch {
    tz = '';
  }

  return `${dayName}, ${day} ${month} ${year}  |  ${hh}:${mm}:${ss}${tz ? ` ${tz}` : ''}`;
}

const LiveClock: React.FC<{ simTimeSec: number }> = React.memo(({ simTimeSec }) => {
  const [now, setNow] = useState<Date>(() => new Date());

  useEffect(() => {
    const timer = window.setInterval(() => setNow(new Date()), 1000);
    return () => window.clearInterval(timer);
  }, []);

  return (
    <div
      className="glass-pill rounded-full px-4 py-2 flex items-center gap-2.5 text-[13px] font-mono text-[#F0F0EC]"
      title={`Live local time • Simulation elapsed: T+${Math.floor(simTimeSec)}s`}
    >
      <Calendar className="w-4 h-4 text-[#E6AA50]" />
      <span>{formatLiveClock(now)}</span>
    </div>
  );
});

export const MainLayout: React.FC<MainLayoutProps> = ({
  activePage,
  onNavigate,
  simTimeSec,
  running,
  speedMultiplier,
  connected,
  alerts,
  weatherSummary,
  onToggleRun,
  onChangeSpeed,
  onReset,
  children,
}) => {
  const [collapsed, setCollapsed] = useState(false);
  const [notifOpen, setNotifOpen] = useState(false);
  const [confirmResetOpen, setConfirmResetOpen] = useState(false);
  const [speedBusy, setSpeedBusy] = useState(false);

  const navRef = useRef<HTMLElement | null>(null);
  const notifRef = useRef<HTMLDivElement | null>(null);
  const itemRefs = useRef<Partial<Record<NavPage, HTMLButtonElement | null>>>({});
  const [indicator, setIndicator] = useState<{
    top: number;
    height: number;
    ready: boolean;
    animate: boolean;
  }>({ top: 0, height: 40, ready: false, animate: false });

  useEffect(() => {
    if (!notifOpen) return;
    const handlePointerDown = (e: MouseEvent) => {
      if (notifRef.current && !notifRef.current.contains(e.target as Node)) {
        setNotifOpen(false);
      }
    };
    const handleKeyDown = (e: KeyboardEvent) => {
      if (e.key === 'Escape') setNotifOpen(false);
    };
    document.addEventListener('mousedown', handlePointerDown);
    document.addEventListener('keydown', handleKeyDown);
    return () => {
      document.removeEventListener('mousedown', handlePointerDown);
      document.removeEventListener('keydown', handleKeyDown);
    };
  }, [notifOpen]);

  const syncIndicator = useCallback(
    (shouldAnimate: boolean) => {
      const btn = itemRefs.current[activePage];
      if (!btn) return;
      const top = btn.offsetTop;
      const height = btn.offsetHeight;
      setIndicator((prev) => {
        if (prev.ready && prev.top === top && prev.height === height) return prev;
        return {
          top,
          height,
          ready: true,
          animate: shouldAnimate && prev.ready,
        };
      });
    },
    [activePage]
  );

  useLayoutEffect(() => {
    syncIndicator(true);
  }, [syncIndicator]);

  useEffect(() => {
    const onResize = () => syncIndicator(false);
    window.addEventListener('resize', onResize);
    let ro: ResizeObserver | null = null;
    if (typeof ResizeObserver !== 'undefined' && navRef.current) {
      ro = new ResizeObserver(() => syncIndicator(false));
      ro.observe(navRef.current);
    }
    return () => {
      window.removeEventListener('resize', onResize);
      ro?.disconnect();
    };
  }, [syncIndicator]);

  const handleSpeedClick = async (val: number) => {
    if (speedBusy || Math.abs(speedMultiplier - val) < 0.01) return;
    setSpeedBusy(true);
    try {
      await onChangeSpeed(val);
    } finally {
      setSpeedBusy(false);
    }
  };

  return (
    <div className="min-h-screen flex p-3 gap-4 text-[#F0F0EC] relative overflow-x-hidden">
      {/* Collapsible Left Glass Sidebar */}
      <aside
        data-collapsed={collapsed ? 'true' : 'false'}
        className={`glass-panel sidebar-shell rounded-2xl flex flex-col justify-between shrink-0 overflow-hidden ${
          collapsed ? 'w-[74px]' : 'w-[238px]'
        }`}
      >
        <div className="p-3 min-h-0 flex-1 flex flex-col overflow-hidden">
          <div className="h-12 flex items-center mb-3 overflow-hidden shrink-0">
            <div className="w-[48px] shrink-0 flex items-center justify-center">
              <button
                type="button"
                onClick={() => setCollapsed((c) => !c)}
                title={collapsed ? 'Expand sidebar' : 'Collapse sidebar'}
                aria-label={collapsed ? 'Expand sidebar' : 'Collapse sidebar'}
                aria-expanded={!collapsed}
                className="w-9 h-9 rounded-xl flex items-center justify-center text-[#A6B0AB] hover:text-[#F0F0EC] hover:bg-white/10 transition-colors duration-200"
              >
                <MoreHorizontal className="w-5 h-5" />
              </button>
            </div>
            <div
              aria-hidden={collapsed}
              className={`sidebar-label flex items-center gap-2.5 pl-1 pr-2 min-w-0 whitespace-nowrap ${
                collapsed ? 'opacity-0 -translate-x-2 pointer-events-none' : 'opacity-100 translate-x-0'
              }`}
            >
              <div className="w-8 h-8 rounded-lg bg-[#E6AA50]/15 border border-[#E6AA50]/30 flex items-center justify-center shrink-0">
                <Plane className="w-4 h-4 text-[#E6AA50] -rotate-45" />
              </div>
              <div className="leading-tight">
                <div className="text-[15px] font-semibold tracking-tight text-[#F0F0EC]">ATC Nexus</div>
                <div className="text-[11px] text-[#A6B0AB]">Air Traffic Control</div>
              </div>
            </div>
          </div>

          <nav ref={navRef} aria-label="Primary Navigation" className="relative space-y-1 flex-1 overflow-y-auto overflow-x-hidden">
            {/* Shared Sliding Golden Active Pill */}
            <div
              aria-hidden="true"
              data-testid="nav-active-indicator"
              className={`nav-active-pill nav-sliding-indicator pointer-events-none absolute left-0 right-0 rounded-xl ${
                indicator.ready ? 'opacity-100' : 'opacity-0'
              } ${indicator.animate ? 'nav-sliding-indicator-animated' : ''}`}
              style={{
                transform: `translate3d(0, ${indicator.top}px, 0)`,
                height: `${indicator.height}px`,
              }}
            />

            {NAV_ITEMS.map((item) => {
              const Icon = item.icon;
              const isActive = activePage === item.id;
              return (
                <button
                  key={item.id}
                  ref={(el) => {
                    itemRefs.current[item.id] = el;
                  }}
                  type="button"
                  data-nav-id={item.id}
                  aria-current={isActive ? 'page' : undefined}
                  aria-label={item.label}
                  onClick={() => onNavigate(item.id)}
                  title={collapsed ? item.label : undefined}
                  className={`nav-item-btn relative z-10 w-full h-10 flex items-center rounded-xl text-[13.5px] overflow-hidden ${
                    isActive
                      ? 'text-[#F0F0EC] font-medium'
                      : 'text-[#A6B0AB] hover:text-[#F0F0EC] hover:bg-white/[0.06]'
                  }`}
                >
                  <span className="w-[48px] shrink-0 flex items-center justify-center">
                    <Icon
                      className={`nav-item-icon w-[18px] h-[18px] shrink-0 ${
                        isActive ? 'text-[#E6AA50]' : ''
                      }`}
                    />
                  </span>
                  <span
                    aria-hidden={collapsed}
                    className={`sidebar-label whitespace-nowrap pr-3 truncate ${
                      collapsed ? 'opacity-0 -translate-x-2 pointer-events-none' : 'opacity-100 translate-x-0'
                    }`}
                  >
                    {item.label}
                  </span>
                </button>
              );
            })}
          </nav>
        </div>

        <div className="p-3 border-t border-white/10 overflow-hidden shrink-0">
          <div className="flex items-center h-11 overflow-hidden">
            <div className="w-[48px] shrink-0 flex items-center justify-center relative">
              <div className="w-9 h-9 rounded-full bg-white/10 border border-white/15 flex items-center justify-center shrink-0">
                <User className="w-4 h-4 text-[#F0F0EC]" />
              </div>
              <span
                className={`absolute bottom-0.5 right-1.5 w-2.5 h-2.5 rounded-full ring-2 ring-[#16201E] transition-opacity duration-200 ${
                  connected ? 'bg-[#42C783]' : 'bg-[#E66B66]'
                } ${collapsed ? 'opacity-100' : 'opacity-0'}`}
              />
            </div>
            <div
              aria-hidden={collapsed}
              className={`sidebar-label leading-tight min-w-0 whitespace-nowrap ${
                collapsed ? 'opacity-0 -translate-x-2 pointer-events-none' : 'opacity-100 translate-x-0'
              }`}
            >
              <div className="text-sm font-medium text-[#F0F0EC] truncate">ATC Operator</div>
              <div className="flex items-center gap-1.5 text-xs text-[#A6B0AB]">
                <span className={`w-2 h-2 rounded-full ${connected ? 'bg-[#42C783]' : 'bg-[#E66B66]'}`} />
                <span>{connected ? 'Online' : 'Offline'}</span>
              </div>
            </div>
          </div>
        </div>
      </aside>

      {/* Main Content Area */}
      <div className="flex-1 flex flex-col min-w-0 gap-4">
        <header className="flex flex-wrap items-center justify-between gap-3 px-1 pt-1 relative z-20">
          <div>
            <h1 className="text-[24px] font-semibold tracking-tight text-[#F0F0EC] leading-tight">
              Live Air Traffic Control
            </h1>
          </div>

          <div className="flex items-center gap-2.5 flex-wrap">
            <div className="glass-pill rounded-full px-2 py-1 flex items-center gap-1">
              <button
                onClick={onToggleRun}
                title={running ? 'Pause Simulation' : 'Resume Simulation'}
                className="flex items-center gap-1.5 px-2.5 py-1 rounded-full text-xs font-medium hover:bg-white/10 transition"
              >
                {running ? (
                  <>
                    <Pause className="w-3.5 h-3.5 text-[#E6AA50]" />
                    <span>Pause</span>
                  </>
                ) : (
                  <>
                    <Play className="w-3.5 h-3.5 text-[#42C783]" />
                    <span>Resume</span>
                  </>
                )}
              </button>
              <div className="h-4 w-px bg-white/15 mx-0.5" />
              {[0.5, 1, 2, 4, 8].map((spd) => {
                const active = Math.abs(speedMultiplier - spd) < 0.05;
                return (
                  <button
                    key={spd}
                    disabled={speedBusy}
                    onClick={() => handleSpeedClick(spd)}
                    title={`Set simulation speed to ${spd}x`}
                    className={`px-1.5 py-0.5 rounded-full text-[11px] font-mono transition ${
                      active
                        ? 'bg-[#E6AA50]/25 text-[#E6AA50] border border-[#E6AA50]/45 font-semibold'
                        : 'text-[#A6B0AB] hover:text-[#F0F0EC] hover:bg-white/10'
                    }`}
                  >
                    {spd}x
                  </button>
                );
              })}
              <div className="h-4 w-px bg-white/15 mx-0.5" />
              <button
                onClick={() => setConfirmResetOpen(true)}
                title="Reset Simulation (Starts New Session)"
                className="p-1.5 rounded-full text-[#A6B0AB] hover:text-[#F0F0EC] hover:bg-white/10 transition"
              >
                <RotateCcw className="w-3.5 h-3.5" />
              </button>
            </div>

            <LiveClock simTimeSec={simTimeSec} />

            <div className="glass-pill rounded-full px-4 py-2 flex items-center gap-2 text-[13px] text-[#F0F0EC]">
              <Cloud className="w-4 h-4 text-[#A6B0AB]" />
              <span>{weatherSummary}</span>
            </div>

            {/* Interactive Notification Bell Popover */}
            <div ref={notifRef} className="relative">
              <button
                type="button"
                onClick={() => setNotifOpen((open) => !open)}
                title="Operational Notifications"
                aria-label="Operational Notifications"
                aria-expanded={notifOpen}
                aria-haspopup="dialog"
                className={`relative glass-pill w-10 h-10 rounded-full flex items-center justify-center transition-colors duration-200 ${
                  notifOpen
                    ? 'bg-[#E6AA50]/15 border-[#E6AA50]/45'
                    : 'hover:bg-white/10'
                }`}
              >
                <Bell className={`w-4 h-4 transition-colors duration-200 ${notifOpen ? 'text-[#E6AA50]' : 'text-[#F0F0EC]'}`} />
                {alerts.length > 0 && (
                  <span className="absolute top-2 right-2 w-2 h-2 rounded-full bg-[#E6AA50]" />
                )}
              </button>

              <div
                role="dialog"
                aria-label="Live Alerts"
                aria-hidden={!notifOpen}
                className={`notif-popover glass-modal absolute right-0 mt-2 w-80 rounded-2xl p-3.5 space-y-2.5 z-50 ${
                  notifOpen
                    ? 'opacity-100 translate-y-0 scale-100 pointer-events-auto visible'
                    : 'opacity-0 -translate-y-2 scale-[0.97] pointer-events-none invisible'
                }`}
              >
                <div className="flex items-center justify-between text-xs font-semibold">
                  <span>Live Alerts ({alerts.length})</span>
                  <button
                    type="button"
                    tabIndex={notifOpen ? 0 : -1}
                    onClick={() => {
                      setNotifOpen(false);
                      onNavigate('events');
                    }}
                    className="text-[#E6AA50] hover:underline flex items-center gap-1"
                  >
                    Event Logs <ArrowRight className="w-3 h-3" />
                  </button>
                </div>
                <div className="space-y-1.5 max-h-64 overflow-y-auto">
                  {alerts.length === 0 ? (
                    <div className="text-xs text-[#A6B0AB] py-3 text-center">No active alerts.</div>
                  ) : (
                    alerts.slice(0, 6).map((a) => (
                      <div key={a.id} className="p-2 rounded-xl bg-white/[0.05] border border-white/10 flex gap-2 text-xs">
                        {a.severity === 'CRITICAL' ? (
                          <AlertTriangle className="w-4 h-4 text-[#E66B66] shrink-0 mt-0.5" />
                        ) : a.severity === 'WARNING' ? (
                          <AlertTriangle className="w-4 h-4 text-[#E6AA50] shrink-0 mt-0.5" />
                        ) : (
                          <Info className="w-4 h-4 text-[#36B7AD] shrink-0 mt-0.5" />
                        )}
                        <div className="min-w-0">
                          <div className="font-medium truncate">{a.title}</div>
                          <div className="text-[11px] text-[#A6B0AB] truncate">{a.detail}</div>
                        </div>
                      </div>
                    ))
                  )}
                </div>
              </div>
            </div>
          </div>
        </header>

        <main className="flex-1 min-h-0" style={{ contain: 'layout style' }}>{children}</main>
      </div>

      <ConfirmModal
        open={confirmResetOpen}
        title="Reset Simulation?"
        message="This will complete and archive the current simulation session in SQLite, then start a fresh simulation session with the configured deterministic seed."
        confirmLabel="Reset & Start New Session"
        destructive={false}
        onCancel={() => setConfirmResetOpen(false)}
        onConfirm={() => {
          setConfirmResetOpen(false);
          onReset();
        }}
      />
    </div>
  );
};
