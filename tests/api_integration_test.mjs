// ATC Nexus — Live Backend HTTP API Integration Test Suite
// Runs against the real C++17 atc_server.exe on an isolated test port + temporary SQLite DB.

const BASE = process.env.ATC_TEST_API_URL || 'http://127.0.0.1:8095';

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

async function req(path, method = 'GET', body = null) {
  const opts = { method, headers: { 'Content-Type': 'application/json' } };
  if (body !== null) opts.body = JSON.stringify(body);
  const res = await fetch(`${BASE}${path}`, opts);
  let data = null;
  try {
    data = await res.json();
  } catch {
    data = null;
  }
  return { status: res.status, data };
}

async function main() {
  console.log(`=== ATC Nexus HTTP API Integration Suite (${BASE}) ===`);

  // 1. Health endpoint
  const health = await req('/api/health');
  assert(health.status === 200 && health.data?.status === 'ok', 'API-01. GET /api/health returns 200 ok');

  // Pause simulation during deterministic assertions to prevent mid-assertion tick races
  await req('/api/simulation/pause', 'POST');

  // 2. Dashboard vs Airports statistics reconciliation
  const dash1 = await req('/api/dashboard');
  const aps1 = await req('/api/airports');
  const sumIn1 = aps1.data.airports.reduce((s, a) => s + a.activeInboundCount, 0);
  const sumOut1 = aps1.data.airports.reduce((s, a) => s + a.activeOutboundCount, 0);
  const ov1 = dash1.data.overview;
  assert(
    dash1.status === 200 &&
      aps1.status === 200 &&
      sumIn1 === ov1.activeFlights &&
      sumOut1 === ov1.activeFlights &&
      ov1.activeFlights + ov1.scheduledFlights + ov1.landedFlights === ov1.totalAircraft &&
      aps1.data.overview.activeFlights === ov1.activeFlights,
    'API-02. Dashboard and /api/airports statistics reconcile mathematically',
    `sumIn=${sumIn1}, sumOut=${sumOut1}, active=${ov1.activeFlights}, total=${ov1.totalAircraft}`
  );

  // 3. Protected Emergency Hub (KHI) rejects ordinary closure with HTTP 409
  const closeKhi = await req('/api/airports/status', 'POST', {
    airportCode: 'KHI',
    open: false,
    reason: 'Integration test ordinary closure',
  });
  assert(
    closeKhi.status === 409 && closeKhi.data?.ok === false && /PROTECTED_EMERGENCY_HUB/i.test(closeKhi.data?.error || ''),
    'API-03. Closing PROTECTED_EMERGENCY_HUB (KHI) rejected with HTTP 409 and clear reason',
    `status=${closeKhi.status} body=${JSON.stringify(closeKhi.data)}`
  );

  // 4. Close UET -> 200 OK, UET inbound == 0, stats still reconcile
  const closeUet = await req('/api/airports/status', 'POST', {
    airportCode: 'UET',
    open: false,
    reason: 'Integration test closure',
  });
  const dashAfterClose = await req('/api/dashboard');
  const uetObj = dashAfterClose.data.airports.find((a) => a.code === 'UET');
  const sumInAfter = dashAfterClose.data.airports.reduce((s, a) => s + a.activeInboundCount, 0);
  assert(
    closeUet.status === 200 && uetObj && !uetObj.open && uetObj.activeInboundCount === 0 && sumInAfter === dashAfterClose.data.overview.activeFlights,
    'API-04. Closing UET diverts inbound traffic (UET inbound=0) and preserves Dashboard/Airport stats parity',
    `uetOpen=${uetObj?.open}, uetIn=${uetObj?.activeInboundCount}, sumIn=${sumInAfter}`
  );

  // 5. Admin reroute to closed UET with allowAutoFallback=false -> HTTP 409 REJECTED!
  const rrStrict = await req('/api/flights/AC-1/reroute', 'POST', {
    algorithm: 'A*',
    mode: 'optimal',
    targetDestination: 'UET',
    allowAutoFallback: false,
  });
  assert(
    rrStrict.status === 409 && rrStrict.data?.rejected === true && rrStrict.data?.activeDestination !== 'UET',
    'API-05. Strict admin reroute to closed UET rejected with HTTP 409',
    `status=${rrStrict.status} body=${JSON.stringify(rrStrict.data)}`
  );

  // 6. Admin reroute to closed UET with allowAutoFallback=true -> HTTP 200 with automatic feasible open airport!
  const rrFallback = await req('/api/flights/AC-1/reroute', 'POST', {
    algorithm: 'A*',
    mode: 'optimal',
    targetDestination: 'UET',
    allowAutoFallback: true,
  });
  assert(
    rrFallback.status === 200 && rrFallback.data?.fallbackApplied === true && rrFallback.data?.activeDestination !== 'UET',
    'API-06. Admin reroute to closed UET with auto-fallback selects genuinely open feasible airport',
    `status=${rrFallback.status} dest=${rrFallback.data?.activeDestination}`
  );

  // 7. Reopen UET -> admin reroute to reopened UET succeeds cleanly (Edge Case M)
  const reopenUet = await req('/api/airports/status', 'POST', { airportCode: 'UET', open: true, reason: '' });
  const rrReopened = await req('/api/flights/AC-1/reroute', 'POST', {
    algorithm: 'A*',
    mode: 'optimal',
    targetDestination: 'UET',
    allowAutoFallback: false,
  });
  assert(
    reopenUet.status === 200 && rrReopened.status === 200 && rrReopened.data?.activeDestination === 'UET',
    'API-07. After UET genuinely reopens, admin reroute to UET succeeds (HTTP 200)',
    `status=${rrReopened.status} dest=${rrReopened.data?.activeDestination}`
  );

  // 8. Concurrent rapid duplicate reroute requests (5 parallel) -> zero errors, zero count inflation
  const acBeforeConc = await req('/api/flights/AC-1');
  const beforeAdminCnt = acBeforeConc.data.adminRerouteCount;
  const concResults = await Promise.all(
    Array.from({ length: 5 }, () =>
      req('/api/flights/AC-1/reroute', 'POST', {
        algorithm: 'A*',
        mode: 'optimal',
        targetDestination: 'UET',
        allowAutoFallback: true,
      })
    )
  );
  const acAfterConc = await req('/api/flights/AC-1');
  assert(
    concResults.every((r) => r.status === 200 && r.data?.changed === false) &&
      acAfterConc.data.adminRerouteCount === beforeAdminCnt,
    'API-08. 5 concurrent duplicate reroute requests handled safely without loop or count inflation'
  );

  // 9. Pre-departure safety gate endpoint returns full checklist
  const depCheck = await req('/api/flights/AC-1/departure-check');
  assert(
    depCheck.status === 200 &&
      depCheck.data?.evaluated === true &&
      typeof depCheck.data?.fuelPass === 'boolean' &&
      typeof depCheck.data?.destinationAirportPass === 'boolean',
    'API-09. GET /api/flights/AC-1/departure-check returns complete backend safety checklist'
  );

  // 10. Emergency declaration dispatches Emergency Ground Staff teams & Runway Incursion Guard blocks conflict
  const emerg = await req('/api/flights/AC-2/declare-emergency', 'POST', {
    type: 'FIRE_SMOKE',
    description: 'Integration test cabin smoke',
  });
  const ground = await req('/api/ground');
  const dispatchedTeams = (ground.data?.emergencyTeams || []).filter((t) => t.assignedAircraftId === 'AC-2');
  const incursion = await req('/api/ground/test-incursion', 'POST');
  const incursionGranted = incursion.data?.decision ? incursion.data.decision.granted : incursion.data?.granted;
  assert(
    emerg.status === 200 && dispatchedTeams.length >= 2 && incursion.status === 200 && incursionGranted === false,
    'API-10. Emergency dispatches ground staff teams & Runway Guard blocks incursion conflict',
    `teams=${dispatchedTeams.length} incursionGranted=${incursionGranted}`
  );

  // 11. NOTAM publish + Weather toggle + Simulation Reset session integrity
  const ntm = await req('/api/notams', 'POST', {
    category: 'TEMPORARY_RESTRICTED_AREA',
    enforcement: 'CAUTION',
    targetId: 'WP_CTR',
    description: 'Integration test advisory',
    severity: 'MEDIUM',
  });
  const reset = await req('/api/simulation/reset', 'POST', { initialAircraftCount: 40, randomSeed: 42 });
  await req('/api/simulation/pause', 'POST');
  const dashReset = await req('/api/dashboard');
  const sumInReset = dashReset.data.airports.reduce((s, a) => s + a.activeInboundCount, 0);
  assert(
    ntm.status === 201 &&
      reset.status === 200 &&
      dashReset.data.overview.totalAircraft === 40 &&
      sumInReset === dashReset.data.overview.activeFlights,
    'API-11. NOTAM publish, simulation reset (40 aircraft), and post-reset statistics integrity verified'
  );

  console.log(`\n=== API INTEGRATION SUMMARY: ${passed} PASSED, ${failed} FAILED ===`);
  process.exit(failed > 0 ? 1 : 0);
}

main().catch((err) => {
  console.error('[FATAL] API integration test error:', err);
  process.exit(1);
});
