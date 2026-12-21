export interface GeoPoint {
  lat: number;
  lon: number;
}

export interface FuelDiversionCandidate {
  airportCode: string;
  airportName: string;
  distanceKm: number;
  estimatedFuelRequiredPct: number;
  estimatedRemainingFuelPct: number;
  safetyReservePct: number;
  airportOperational: boolean;
  availableRunways: number;
  notamRestricted: boolean;
  weatherSeverity: number;
  feasibleWithReserve: boolean;
  reachableEmergency: boolean;
  isOriginalDestination: boolean;
  selected: boolean;
  statusReason: string;
}

export interface ExitRouteCandidate {
  label: string;
  exitWpId: string;
  dToExitKm: number;
  dOnwardKm: number;
  dTotalKm: number;
  fuelRequiredPct: number;
  fuelRemainingPct: number;
  weatherValid: boolean;
  fuelFeasible: boolean;
  selected: boolean;
  waypoints: string[];
  reason: string;
}

export interface HoldingAssignment {
  active: boolean;
  holdingFixId: string;
  inboundCourseDeg: number;
  turnDirection: string;
  legDurationSec: number;
  assignedAltitudeFt: number;
  enteredAtSec: number;
  expectedFurtherClearanceSec: number;
  reason: string;
  releaseCondition: string;
  fuelAllowancePct: number;
  fuelFeasible: boolean;
}

export interface EmergencyTeam {
  teamId: string;
  airportCode: string;
  role: string;
  status: string;
  assignedAircraftId: string;
  assignedCallsign: string;
  emergencyType: string;
  dispatchedAtSec: number;
  releasedAtSec: number;
  personnelCount: number;
  equipmentSummary: string;
}

export interface DepartureValidationResult {
  evaluated: boolean;
  approved: boolean;
  decision: string;
  failedCheck: string;
  reason: string;
  fuelPass: boolean;
  originAirportPass: boolean;
  originWeatherPass: boolean;
  originNotamPass: boolean;
  destinationAirportPass: boolean;
  destinationWeatherPass: boolean;
  destinationNotamPass: boolean;
  routePass: boolean;
  alternatePass: boolean;
  requiredFuelPct: number;
  alternateFuelPct: number;
  totalRequiredFuelPct: number;
  availableFuelPct: number;
  selectedAlternateCode: string;
  validatedAtSimTimeSec: number;
}

export interface EmergencyDiversionAudit {
  aircraftId: string;
  emergencyType: string;
  previousDestination: string;
  proposedDestination: string;
  position: GeoPoint;
  remainingFuelPct: number;
  previousFeasible: boolean;
  proposedFeasible: boolean;
  previousSuitabilityScore: number;
  proposedSuitabilityScore: number;
  decision: 'ACCEPTED' | 'REJECTED' | 'NO_OP_ALREADY_ACTIVE' | string;
  reason: string;
  adminId: string;
  simTimeSec: number;
  newActiveDestination: string;
}

export interface Aircraft {
  id: string;
  callsign: string;
  aircraftType: string;
  origin: string;
  currentRoutingSource: string;
  destination: string;
  originalDestination: string;
  emergencyDiversionDestination?: string;
  proposedAdminDestination?: string;
  position: GeoPoint;
  altitudeFt: number;
  targetAltitudeFt: number;
  speedKts: number;
  headingDeg: number;
  flightLevel: number;
  status: string;
  emergency: string;
  emergencyPriority: string;
  emergencyDescription: string;
  emergencyDiversionReason: string;
  emergencyHistory?: string[];
  emergencyRerouteAuditLog?: EmergencyDiversionAudit[];
  holding?: HoldingAssignment;
  fuelPercent: number;
  fuelBurnRatePer100Km: number;
  safetyReservePercent: number;
  estimatedFuelRequiredPct: number;
  estimatedRemainingFuelPct: number;
  routeFuelFeasible: boolean;
  fuelStatus: string;
  isFuelDiversion: boolean;
  refuellingRemainingSec: number;
  hazardState: string;
  activeHazardName: string;
  activeHazardType: string;
  hazardActionTaken: string;
  lastRoutingAlgorithm: string;
  lastRerouteReason: string;
  lastNodesExpanded: number;
  lastCalcTimeMs: number;
  previousRemainingDistanceKm: number;
  activeRouteDistanceKm: number;
  operationalExplanation: string;
  diversionExplanation: string;
  diversionCandidates: FuelDiversionCandidate[];
  exitCandidates: ExitRouteCandidate[];
  previousRouteIntersectsWeather: boolean;
  activeRouteIntersectsWeather: boolean;
  timeline: string[];
  currentSectorId: string;
  assignedRunwayId: string;
  scheduledSlotTimeSec?: number;
  rerouteCount?: number;
  adminRerouteCount?: number;
  requiresAtcReview?: boolean;
  atcReviewReason?: string;
  currentDiversionDecision?: string;
  previousDiversionDestinations?: string[];
  failedCandidateReasons?: Record<string, string>;
  departureValidation?: DepartureValidationResult;
  routeWaypoints: string[];
  routePoints: GeoPoint[];
  previousRouteWaypoints: string[];
  previousRoutePoints: GeoPoint[];
  currentWaypointIndex: number;
  travelledPath: GeoPoint[];
  hasConflict: boolean;
  conflictWithId: string;
  originalTrajectory: GeoPoint[];
  proposedTrajectory: GeoPoint[];
}

export interface RunwayOccupancy {
  occupancyId: string;
  actorId: string;
  actorLabel: string;
  activity: string;
  startTimeSec: number;
  endTimeSec: number;
  active: boolean;
}

export interface Runway {
  id: string;
  airportCode: string;
  name: string;
  lengthMeters: number;
  headingDeg: number;
  available: boolean;
  underMaintenance: boolean;
  closedByNotam: boolean;
  isProtectedEmergencyRunway?: boolean;
  weatherRestricted?: boolean;
  weatherRestrictionReason?: string;
  maxCrosswindKts?: number;
  currentCrosswindKts?: number;
  minVisibilityKm?: number;
  currentVisibilityKm?: number;
  runwayStatus?: string;
  operational: boolean;
  occupancies: RunwayOccupancy[];
}

export interface Airport {
  code: string;
  name: string;
  city: string;
  position: GeoPoint;
  capacity: number;
  emergencyServiceLevel: number;
  open: boolean;
  manuallyClosed: boolean;
  isProtectedEmergencyHub?: boolean;
  protectedEmergencyRunwayId?: string;
  operationalStatus: 'OPERATIONAL' | 'PARTIALLY_OPERATIONAL' | 'CLOSED_NO_RUNWAYS' | 'CLOSED_MANUAL' | string;
  unavailabilityReason: string;
  closureReason: string;
  availableRunways: number;
  totalArrivals: number;
  totalDepartures: number;
  activeInboundCount: number;
  activeOutboundCount: number;
  scheduledOutboundCount?: number;
  runways: Runway[];
}

export interface Sector {
  id: string;
  name: string;
  controllerName: string;
  minLat: number;
  maxLat: number;
  minLon: number;
  maxLon: number;
  capacity: number;
  currentAircraftCount: number;
  incomingCount: number;
  outgoingCount: number;
  loadRatio: number;
  restricted: boolean;
  restrictionReason: string;
  overloaded: boolean;
}

export interface WeatherZone {
  id: string;
  name: string;
  type: string;
  center: GeoPoint;
  radiusKm: number;
  severity: number;
  windSpeedKts: number;
  windDirectionDeg: number;
  visibilityKm: number;
  temperatureC: number;
  nearestAirportCode: string;
  enforcement?: 'PROHIBITED' | 'AVOID' | 'CAUTION' | 'CLEAR' | string;
  issueTimeSec?: number;
  startTimeSec?: number;
  endTimeSec?: number;
  lastUpdatedSec?: number;
  classification?: string;
  dataSource?: string;
  operationalEffect?: string;
  lifecycleStatus?: string;
  timeRemainingSec?: number;
  active: boolean;
}

export interface Notam {
  id: string;
  category: string;
  enforcement: 'PROHIBITED' | 'AVOID' | 'CAUTION' | string;
  targetId: string;
  description: string;
  issuer?: string;
  issueTimeSec?: number;
  startTimeSec: number;
  endTimeSec: number;
  scheduleCycleSec?: number;
  scheduleActiveDurationSec?: number;
  replacesNotamId?: string;
  lifecycleStatus?: string;
  timeRemainingSec?: number;
  severity: string;
  active: boolean;
}

export interface AlertItem {
  id: string;
  type: string;
  severity: string;
  title: string;
  detail: string;
  simTimeSec: number;
}

export interface Waypoint {
  id: string;
  name: string;
  position: GeoPoint;
  sectorId: string;
  restricted: boolean;
  restrictionReason: string;
}

export interface ConflictInfo {
  conflictId: string;
  aircraftAId: string;
  aircraftACallsign: string;
  aircraftBId: string;
  aircraftBCallsign: string;
  cpaHorizontalKm: number;
  cpaVerticalFt: number;
  tcpaSec: number;
  severity: string;
  description: string;
}

export interface DashboardPayload {
  simTimeSec: number;
  simEpochUtcSec?: number;
  running: boolean;
  speedMultiplier: number;
  actualTickHz: number;
  overview: {
    totalAircraft?: number;
    activeFlights: number;
    scheduledFlights?: number;
    landedFlights?: number;
    arrivals: number;
    departures: number;
    holding: number;
    emergencies: number;
    diverted?: number;
    requiresReview?: number;
    totalInboundAirborne?: number;
    totalOutboundAirborne?: number;
    totalCompletedArrivals?: number;
    totalCompletedDepartures?: number;
    activeConflicts: number;
    conflictsResolvedTotal: number;
    runwayIncursionsPrevented: number;
  };
  flights: Aircraft[];
  airports: Airport[];
  sectors: Sector[];
  weather: WeatherZone[];
  waypoints: Waypoint[];
  conflicts: ConflictInfo[];
  alerts: AlertItem[];
}

export interface GroundVehicle {
  id: string;
  callsign: string;
  type: string;
  airportCode: string;
  currentNode: string;
  targetNode: string;
  crossingRunwayId: string;
  status: string;
  lastClearanceMessage: string;
  assignedTaxiRoute: string[];
}

export interface ClearanceDecision {
  granted: boolean;
  runwayId: string;
  actorId: string;
  actorLabel: string;
  activity: string;
  grantedStartSec: number;
  grantedEndSec: number;
  conflictingActorLabel: string;
  reason: string;
  suggestedSafeStartSec: number;
  suggestedSafeEndSec: number;
}

export interface FlightLeg {
  flightId: string;
  callsign: string;
  aircraftTail: string;
  origin: string;
  destination: string;
  scheduledDepartureMin: number;
  scheduledArrivalMin: number;
  turnaroundMinutes: number;
  initialDelayMin: number;
  predictedDepartureDelayMin: number;
  predictedArrivalDelayMin: number;
  recoveredDepartureDelayMin: number;
  recoveredArrivalDelayMin: number;
  recoveryAction: string;
  dependentFlightIds: string[];
}

export interface DelayAnalysisReport {
  disruptedFlightId: string;
  injectedDelayMin: number;
  topologicalOrder: string[];
  flights: FlightLeg[];
  totalDelayBeforeRecoveryMin: number;
  totalDelayAfterRecoveryMin: number;
  affectedFlightCount: number;
  summary: string;
}

export interface EventEntry {
  id: string;
  simTimeSec: number;
  category: string;
  severity: string;
  entity: string;
  message: string;
}

export interface DecisionRecord {
  id: string;
  simTimeSec: number;
  problemDetected: string;
  affectedEntity: string;
  algorithmUsed: string;
  decisionTaken: string;
  reason: string;
  alternativesConsidered: string;
  result: string;
}

export interface ScenarioRunResult {
  success: boolean;
  scenarioId: string;
  title: string;
  summary: string;
  steps: string[];
}

export interface RerouteResponse {
  ok: boolean;
  changed: boolean;
  rejected?: boolean;
  fallbackApplied?: boolean;
  requiresAtcReview?: boolean;
  aircraftId: string;
  callsign: string;
  algorithm: string;
  mode: string;
  routingSource: string;
  requestedDestination?: string;
  activeDestination?: string;
  rejectionReason?: string;
  previousRoute: string[];
  newRoute: string[];
  newRoutePoints: GeoPoint[];
  previousDistanceKm: number;
  distanceKm: number;
  nodesExpanded: number;
  calculationTimeMs: number;
  fuelFeasible: boolean;
  estimatedFuelRequiredPct: number;
  estimatedRemainingFuelPct: number;
  fuelDiverted: boolean;
  divertedAirportCode: string;
  reason: string;
}

export interface EmergencyResponse {
  ok: boolean;
  aircraftId: string;
  callsign: string;
  emergencyType: string;
  priority: string;
  description: string;
  selectedAirportCode: string;
  selectedAirportName: string;
  assignedRunwayId: string;
  scheduledSlotTimeSec?: number;
  rerouteCount?: number;
  adminRerouteCount?: number;
  requiresAtcReview?: boolean;
  atcReviewReason?: string;
  currentDiversionDecision?: string;
  previousDiversionDestinations?: string[];
  failedCandidateReasons?: Record<string, string>;
  departureValidation?: DepartureValidationResult;
  runwayStatus: string;
  routeDistanceKm: number;
  estimatedArrivalMin: number;
  selectionReason: string;
  restrictionsNote: string;
  responseStatus: string;
  rankedAirports: {
    airportCode: string;
    airportName: string;
    distanceKm: number;
    suitabilityScore: number;
    reason: string;
  }[];
  summary: string;
}

export type NavPage =
  | 'dashboard'
  | 'flights'
  | 'airports'
  | 'airspace'
  | 'weather'
  | 'emergencies'
  | 'analytics'
  | 'notams'
  | 'ground'
  | 'dsa'
  | 'events'
  | 'settings';
