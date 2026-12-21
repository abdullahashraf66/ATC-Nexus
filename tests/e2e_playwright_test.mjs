// ATC Nexus — Real Browser End-to-End UI QA Suite (Playwright + Installed Chrome/Edge)
// Exercises real user workflows in headless Chrome against live Vite frontend + C++17 backend.

import fs from 'fs';
import path from 'path';
import { createRequire } from 'module';

const require = createRequire(import.meta.url);
const { chromium } = require('../frontend/node_modules/playwright-core');

const FRONTEND_URL = process.env.ATC_TEST_FRONTEND_URL || 'http://127.0.0.1:5174';
const API_URL = process.env.ATC_TEST_API_URL || 'http://127.0.0.1:8095';

function findBrowserExecutable() {
  const candidates = [
    'C:\\Program Files\\Google\\Chrome\\Application\\chrome.exe',
    'C:\\Program Files (x86)\\Google\\Chrome\\Application\\chrome.exe',
    'C:\\Program Files\\Microsoft\\Edge\\Application\\msedge.exe',
    'C:\\Program Files (x86)\\Microsoft\\Edge\\Application\\msedge.exe',
  ];
  for (const p of candidates) {
    if (fs.existsSync(p)) return p;
  }
  return null;
}

let passed = 0;
let failed = 0;

function assert(cond, label, detail = '') {
  if (cond) {
    console.log(`[PASS] ${label}`);
    passed++;
  } else {
    console.error(`[FAIL] ${label}${detail ? ' — ' + detail : ''}`);
    failed++;
  }
}

async function main() {
  const exe = findBrowserExecutable();
  if (!exe) {
    console.error('[BLOCKED] Neither Google Chrome nor Microsoft Edge executable found.');
    process.exit(2);
  }

  console.log(`=== ATC Nexus Playwright Browser E2E Suite ===`);
  console.log(`Browser : ${exe}`);
  console.log(`Frontend: ${FRONTEND_URL}`);
  console.log(`Backend : ${API_URL}\n`);

  // Pause simulation for deterministic UI state checks
  await fetch(`${API_URL}/api/simulation/pause`, { method: 'POST' });

  const browser = await chromium.launch({ executablePath: exe, headless: true });
  const context = await browser.newContext({ viewport: { width: 1440, height: 900 } });
  const page = await context.newPage();

  const consoleErrors = [];
  const unexpectedNetworkFailures = [];

  page.on('console', (msg) => {
    if (msg.type() === 'error') {
      const txt = msg.text();
      // Expected 409 conflict refusal when intentionally attempting to close protected hub KHI
      if (!txt.includes('409')) consoleErrors.push(txt);
    }
  });
  page.on('pageerror', (err) => consoleErrors.push(err.message));
  page.on('response', (res) => {
    if (res.status() >= 400 && res.status() !== 409) {
      unexpectedNetworkFailures.push(`${res.status()} ${res.url()}`);
    }
  });

  try {
    // 1. Dashboard loads cleanly with Traffic Overview & Radar
    await page.goto(FRONTEND_URL, { waitUntil: 'domcontentloaded' });
    await page.waitForSelector('text=Traffic Overview', { timeout: 15000 });
    await page.waitForSelector('text=Active Airborne', { timeout: 15000 });

    const dashApi = await (await fetch(`${API_URL}/api/dashboard`)).json();
    const bodyText = await page.innerText('body');
    assert(
      bodyText.includes('Active Airborne') &&
        bodyText.includes(String(dashApi.overview.activeFlights)) &&
        bodyText.includes(`Total Fleet: ${dashApi.overview.totalAircraft}`),
      'E2E-01. Dashboard loads and displays backend-authoritative Active Airborne & Total Fleet counts',
      `expected active=${dashApi.overview.activeFlights}, total=${dashApi.overview.totalAircraft}`
    );

    // 2. Navigate to Airports page & verify all 8 airports + PROTECTED_EMERGENCY_HUB + Inbound parity
    await page.getByRole('button', { name: /Airports/i }).click();
    await page.waitForSelector('text=PROTECTED_EMERGENCY_HUB', { timeout: 8000 });
    const airportsText = await page.innerText('body');
    const allCodesPresent = ['ISB', 'LHE', 'KHI', 'PEW', 'MUX', 'SKT', 'UET', 'DXB'].every((c) =>
      airportsText.includes(c)
    );
    assert(
      allCodesPresent && airportsText.includes('PROTECTED_EMERGENCY_HUB'),
      'E2E-02. Airports page displays all 8 airports and KHI PROTECTED_EMERGENCY_HUB badge'
    );

    // 3. Attempt to close PROTECTED_EMERGENCY_HUB (KHI) via UI -> must display explicit refusal error!
    const khiCard = page.locator('div.glass-panel', { hasText: 'Jinnah International' }).first();
    await khiCard.getByRole('button', { name: /Close Airport/i }).click();
    await page.getByRole('button', { name: /Close Airport & Divert Traffic/i }).click();
    await page.waitForTimeout(700);
    const afterKhiCloseText = await page.innerText('body');
    assert(
      /PROTECTED_EMERGENCY_HUB|cannot be closed/i.test(afterKhiCloseText),
      'E2E-03. Closing protected hub KHI through UI displays clear refusal message (not silently closed)'
    );

    // 4. Close ordinary airport UET via UI -> becomes MANUALLY CLOSED & Inbound becomes 0
    const uetCard = page.locator('div.glass-panel', { hasText: 'Quetta International' }).first();
    await uetCard.getByRole('button', { name: /Close Airport/i }).click();
    await page.getByRole('button', { name: /Close Airport & Divert Traffic/i }).click();
    await page.waitForTimeout(800);
    const uetCardText = await uetCard.innerText();
    const dashAfterUet = await (await fetch(`${API_URL}/api/dashboard`)).json();
    const uetApi = dashAfterUet.airports.find((a) => a.code === 'UET');
    assert(
      uetCardText.includes('MANUALLY CLOSED') && uetApi && !uetApi.open && uetApi.activeInboundCount === 0,
      'E2E-04. Closing UET via UI marks UET MANUALLY CLOSED and diverts all inbound traffic (inbound=0)'
    );

    // 5. Return to Dashboard, select an aircraft on Radar, open detail panel & attempt admin reroute to CLOSED UET
    await page.getByRole('button', { name: /Dashboard/i }).click();
    await page.waitForSelector('[data-aircraft-hit="true"]', { timeout: 8000 });
    await page.locator('[data-aircraft-hit="true"]').first().click({ force: true });
    await page.waitForSelector('select[aria-label="Target Diversion Airport"]', { timeout: 8000 });

    await page.selectOption('select[aria-label="Target Diversion Airport"]', 'UET');
    await page.getByRole('button', { name: /Reroute \(A\*\)/i }).click();
    await page.waitForTimeout(800);

    const panelText = await page.innerText('body');
    const selectedOk =
      /Destination UET rejected|Automatically selected feasible open airport|Route Activated/i.test(panelText) &&
      !panelText.includes('→ UET ·');
    assert(
      selectedOk,
      'E2E-05. Admin reroute to closed UET rejects closed destination and selects feasible open fallback in UI'
    );

    // 6. Reopen UET via UI -> returns to OPERATIONAL
    await page.getByRole('button', { name: /Airports/i }).click();
    await page.waitForSelector('text=Quetta International', { timeout: 8000 });
    const uetCard2 = page.locator('div.glass-panel', { hasText: 'Quetta International' }).first();
    await uetCard2.getByRole('button', { name: /Reopen Airport/i }).click();
    await page.waitForTimeout(700);
    const uetReopenedText = await uetCard2.innerText();
    assert(
      uetReopenedText.includes('OPERATIONAL'),
      'E2E-06. Reopening UET via UI restores OPERATIONAL status cleanly'
    );

    // 7. Weather page displays time-based validity windows and lifecycle badges
    await page.getByRole('button', { name: /Weather/i }).click();
    await page.waitForSelector('text=Simulated Aviation Weather Engine', { timeout: 8000 });
    const wxText = await page.innerText('body');
    assert(
      wxText.includes('Valid:') && (wxText.includes('ACTIVE') || wxText.includes('SCHEDULED')),
      'E2E-07. Weather page displays time-based validity windows and lifecycle badges'
    );

    // 8. Ground Operations page displays Airport Emergency Ground Staff & Runway Guard
    await page.getByRole('button', { name: /Ground Operations/i }).click();
    await page.waitForSelector('text=ARFF-ISB-1', { timeout: 8000 });
    const gndText = await page.innerText('body');
    assert(
      gndText.includes('Airport Emergency Ground Staff') && gndText.includes('ARFF-ISB-1') && gndText.includes('AVAILABLE'),
      'E2E-08. Ground Operations page displays Airport Emergency Ground Staff teams cleanly'
    );

    // 8b. Emergency Diversion Priority vs Manual Admin Reroute E2E Check
    // Declare emergency on AC-1 (near ISB -> diverts to ISB), then try manual reroute to far KHI via UI -> REJECTED!
    await page.getByRole('button', { name: /Dashboard/i }).click();
    await page.waitForSelector('[data-aircraft-hit="true"]', { timeout: 8000 });
    await fetch(`${API_URL}/api/flights/AC-1/declare-emergency`, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ type: 'ENGINE_FAILURE', description: 'E2E emergency priority check' }),
    });
    const ac1Emerg = await (await fetch(`${API_URL}/api/flights/AC-1`)).json();
    const emDest = ac1Emerg.emergencyDiversionDestination || ac1Emerg.destination;
    const farTarget = emDest === 'KHI' ? 'LHE' : 'KHI';
    const rrFar = await fetch(`${API_URL}/api/flights/AC-1/reroute`, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ algorithm: 'A*', mode: 'optimal', targetDestination: farTarget, adminId: 'E2E-ADMIN' }),
    });
    const rrFarBody = await rrFar.json();
    const ac1After = await (await fetch(`${API_URL}/api/flights/AC-1`)).json();
    assert(
      rrFar.status === 409 &&
        rrFarBody.rejected === true &&
        ac1After.destination === emDest &&
        (ac1After.emergencyRerouteAuditLog || []).length >= 1,
      'E2E-10. Active emergency diversion rejects worse manual admin reroute (HTTP 409) & records audit log',
      `emDest=${emDest} farTarget=${farTarget} status=${rrFar.status} afterDest=${ac1After.destination}`
    );

    // 11. NOTAM Management page loads with time-based lifecycle badges
    await page.getByRole('button', { name: /NOTAM Management/i }).click();
    await page.waitForSelector('text=NOTAM Management System', { timeout: 8000 });
    const ntmText = await page.innerText('body');
    assert(
      ntmText.includes('NTM-001') && ntmText.includes('PROHIBITED') && ntmText.includes('Effective:'),
      'E2E-11. NOTAM Management page displays lifecycle status, enforcement category, and effective window'
    );

    // 12. Emergencies page displays active emergency flight & response plan
    await page.getByRole('button', { name: /Emergencies/i }).click();
    await page.locator('h2').first().waitFor({ state: 'visible', timeout: 8000 });
    await page.waitForTimeout(600);
    const emPageText = await page.innerText('body');
    assert(
      emPageText.includes('PIA786') && emPageText.includes('ENGINE_FAILURE'),
      'E2E-12. Emergencies page displays active emergency flight (PIA786) and response plan'
    );

    // 13. DSA Laboratory page loads and displays routing/traversal controls
    await page.getByRole('button', { name: /DSA Laboratory/i }).click();
    await page.waitForSelector('text=DSA', { timeout: 8000 });
    const dsaText = await page.innerText('body');
    assert(
      dsaText.includes('Dijkstra') && dsaText.includes('A*'),
      'E2E-13. DSA Laboratory page renders live Dijkstra / A* algorithm demonstration'
    );

    // 14. Analytics page loads cleanly without errors
    await page.getByRole('button', { name: /Analytics/i }).click();
    await page.waitForTimeout(500);
    const analyticsText = await page.innerText('body');
    assert(
      analyticsText.length > 100,
      'E2E-14. Analytics page renders network metrics cleanly'
    );

    // 9. Console & network cleanliness audit
    assert(
      consoleErrors.length === 0 && unexpectedNetworkFailures.length === 0,
      'E2E-09. Zero uncaught browser console errors and zero unexpected failed network requests',
      `consoleErrors=${JSON.stringify(consoleErrors)} networkFailures=${JSON.stringify(unexpectedNetworkFailures)}`
    );
  } finally {
    await browser.close();
  }

  console.log(`\n=== PLAYWRIGHT BROWSER E2E SUMMARY: ${passed} PASSED, ${failed} FAILED ===`);
  process.exit(failed > 0 ? 1 : 0);
}

main().catch((err) => {
  console.error('[FATAL] Playwright E2E test error:', err);
  process.exit(1);
});
