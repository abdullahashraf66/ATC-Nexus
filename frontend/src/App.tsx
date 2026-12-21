import React, { useCallback, useEffect, useState } from 'react';
import { MainLayout } from './components/MainLayout';
import { useSimulation } from './useSimulation';
import { api } from './api';
import type { NavPage } from './types';

import { DashboardPage } from './pages/DashboardPage';
import { FlightQueuePage } from './pages/FlightQueuePage';
import { AirportsPage } from './pages/AirportsPage';
import { AirspacePage } from './pages/AirspacePage';
import { WeatherPage } from './pages/WeatherPage';
import { EmergenciesPage } from './pages/EmergenciesPage';
import { AnalyticsPage } from './pages/AnalyticsPage';
import { NotamPage } from './pages/NotamPage';
import { GroundOpsPage } from './pages/GroundOpsPage';
import { DsaLabPage } from './pages/DsaLabPage';
import { EventLogsPage } from './pages/EventLogsPage';
import { SettingsPage } from './pages/SettingsPage';

const VALID_PAGES: readonly NavPage[] = [
  'dashboard',
  'flights',
  'airports',
  'airspace',
  'weather',
  'emergencies',
  'analytics',
  'notams',
  'ground',
  'dsa',
  'events',
  'settings',
];

function getPageFromLocation(): NavPage {
  if (typeof window === 'undefined') return 'dashboard';
  const segment = window.location.pathname.replace(/^\/+|\/+$/g, '').toLowerCase();
  if (!segment || segment === 'dashboard') return 'dashboard';
  return (VALID_PAGES as readonly string[]).includes(segment) ? (segment as NavPage) : 'dashboard';
}

export function App() {
  const [activePage, setActivePage] = useState<NavPage>(getPageFromLocation);
  const pollMs = activePage === 'dashboard' ? 500 : activePage === 'flights' ? 1000 : 2500;
  const { data, error, connected, avgApiMs, snapshotRef, refresh } = useSimulation(pollMs);

  const handleNavigate = useCallback((page: NavPage) => {
    setActivePage(page);
    const targetPath = page === 'dashboard' ? '/' : `/${page}`;
    if (window.location.pathname !== targetPath) {
      window.history.pushState({ page }, '', targetPath);
    }
  }, []);

  useEffect(() => {
    const onPopState = () => setActivePage(getPageFromLocation());
    window.addEventListener('popstate', onPopState);
    return () => window.removeEventListener('popstate', onPopState);
  }, []);

  const isRunning = data?.running ?? false;

  const handleToggleRun = useCallback(async () => {
    if (isRunning) {
      await api.pauseSim();
    } else {
      await api.resumeSim();
    }
    refresh(true);
  }, [isRunning, refresh]);

  const handleChangeSpeed = useCallback(async (mult: number) => {
    await api.setSpeed(mult);
    refresh(true);
  }, [refresh]);

  const handleReset = useCallback(async () => {
    await api.resetSim();
    refresh(true);
  }, [refresh]);

  const isbWeather = data?.weather.find((w) => w.nearestAirportCode === 'ISB');
  const weatherSummary = isbWeather
    ? `${Math.round(isbWeather.temperatureC)}°C | ISB`
    : '18°C | ISB';

  return (
    <MainLayout
      activePage={activePage}
      onNavigate={handleNavigate}
      simTimeSec={data?.simTimeSec ?? 0}
      running={data?.running ?? false}
      speedMultiplier={data?.speedMultiplier ?? 1.0}
      connected={connected}
      alerts={data?.alerts ?? []}
      weatherSummary={weatherSummary}
      onToggleRun={handleToggleRun}
      onChangeSpeed={handleChangeSpeed}
      onReset={handleReset}
    >
      {!data ? (
        <div className="glass-panel rounded-2xl p-8 text-center space-y-2">
          <div className="text-base font-semibold">Connecting to ATC Nexus...</div>
          <div className="text-xs text-[#A6B0AB] font-mono">API: {api.baseUrl}</div>
          {error && <div className="text-xs text-[#E66B66] pt-1">{error}</div>}
        </div>
      ) : (
        <>
          {activePage === 'dashboard' && (
            <DashboardPage
              data={data}
              avgApiMs={avgApiMs}
              connected={connected}
              snapshotRef={snapshotRef}
              onNavigate={handleNavigate}
              onRefresh={() => refresh(true)}
            />
          )}
          {activePage === 'flights' && (
            <FlightQueuePage flights={data.flights} onRefresh={refresh} />
          )}
          {activePage === 'airports' && (
            <AirportsPage airports={data.airports} onRefresh={refresh} />
          )}
          {activePage === 'airspace' && (
            <AirspacePage sectors={data.sectors} onRefresh={refresh} />
          )}
          {activePage === 'weather' && (
            <WeatherPage weather={data.weather} onRefresh={refresh} />
          )}
          {activePage === 'emergencies' && (
            <EmergenciesPage flights={data.flights} onRefresh={refresh} />
          )}
          {activePage === 'analytics' && <AnalyticsPage />}
          {activePage === 'notams' && <NotamPage onRefresh={refresh} />}
          {activePage === 'ground' && <GroundOpsPage onRefresh={refresh} />}
          {activePage === 'dsa' && <DsaLabPage />}
          {activePage === 'events' && <EventLogsPage />}
          {activePage === 'settings' && <SettingsPage onRefresh={refresh} />}
        </>
      )}
    </MainLayout>
  );
}

export default App;
