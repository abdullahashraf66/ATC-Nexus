import React, { useState } from 'react';
import { AlertTriangle, X, ShieldAlert } from 'lucide-react';
import type { Aircraft } from '../types';

export const EMERGENCY_CATEGORIES = [
  {
    value: 'ENGINE_FAILURE',
    label: 'Engine Failure',
    priority: 'CRITICAL',
    rule: 'Prioritizes nearest suitable airport with long runway & high ARFF rescue.',
  },
  {
    value: 'MEDICAL',
    label: 'Medical Emergency',
    priority: 'HIGH',
    rule: 'Prioritizes major hub airports with top medical/emergency facilities.',
  },
  {
    value: 'LOW_FUEL',
    label: 'Fuel Emergency / Low Fuel',
    priority: 'CRITICAL',
    rule: 'Heavily prioritizes closest feasible runway; avoids route extensions.',
  },
  {
    value: 'FIRE_SMOKE',
    label: 'Fire or Smoke Onboard',
    priority: 'CRITICAL',
    rule: 'Urgent immediate landing + maximum ARFF fire brigade readiness.',
  },
  {
    value: 'CABIN_PRESSURE',
    label: 'Cabin Pressure Failure',
    priority: 'HIGH',
    rule: 'Commands immediate descent to FL100 (10,000 ft) + nearest suitable airport.',
  },
  {
    value: 'COMMUNICATION_FAILURE',
    label: 'Communication Failure',
    priority: 'MEDIUM',
    rule: 'Prioritizes open major hub with clear weather and available runways.',
  },
  {
    value: 'ELECTRICAL_FAILURE',
    label: 'Electrical or System Failure',
    priority: 'HIGH',
    rule: 'Prefers long runways and clear weather for degraded-systems landing.',
  },
  {
    value: 'FORCED_LANDING',
    label: 'Forced Landing Required',
    priority: 'CRITICAL',
    rule: 'Activates forced-landing protocol and evaluates closest usable runway.',
  },
  {
    value: 'GENERAL_EMERGENCY',
    label: 'Other / General Emergency',
    priority: 'HIGH',
    rule: 'Multi-factor ranking across distance, runways, weather, capacity, and ARFF.',
  },
];

interface EmergencyModalProps {
  open: boolean;
  aircraft: Aircraft;
  busy: boolean;
  onCancel: () => void;
  onConfirm: (type: string, description: string) => void;
}

export const EmergencyModal: React.FC<EmergencyModalProps> = ({
  open,
  aircraft,
  busy,
  onCancel,
  onConfirm,
}) => {
  const [selectedType, setSelectedType] = useState('ENGINE_FAILURE');
  const [description, setDescription] = useState('');

  if (!open) return null;

  const activeCategory =
    EMERGENCY_CATEGORIES.find((c) => c.value === selectedType) || EMERGENCY_CATEGORIES[0];

  return (
    <div className="fixed inset-0 z-50 flex items-center justify-center p-4 bg-black/65 backdrop-blur-sm">
      <div className="glass-modal rounded-2xl max-w-lg w-full p-5 space-y-4 border border-[#F43F5E]/40">
        <div className="flex items-start justify-between gap-3">
          <div className="flex items-center gap-2.5">
            <div className="w-10 h-10 rounded-xl bg-[#F43F5E]/20 text-[#F43F5E] flex items-center justify-center">
              <ShieldAlert className="w-5 h-5" />
            </div>
            <div>
              <h3 className="text-base font-semibold text-[#F0F0EC]">
                Declare In-Flight Emergency — {aircraft.callsign}
              </h3>
              <p className="text-xs text-[#A6B0AB]">
                {aircraft.aircraftType} · {aircraft.origin} → {aircraft.destination} · FL{aircraft.flightLevel}
              </p>
            </div>
          </div>
          <button onClick={onCancel} className="p-1 rounded-lg text-[#A6B0AB] hover:text-white hover:bg-white/10">
            <X className="w-4 h-4" />
          </button>
        </div>

        <div className="space-y-2">
          <label className="block text-xs font-medium text-[#A6B0AB]">Select Emergency Category</label>
          <div className="grid grid-cols-1 sm:grid-cols-2 gap-1.5 max-h-56 overflow-y-auto pr-1">
            {EMERGENCY_CATEGORIES.map((cat) => {
              const selected = cat.value === selectedType;
              return (
                <button
                  key={cat.value}
                  type="button"
                  onClick={() => setSelectedType(cat.value)}
                  className={`text-left px-3 py-2 rounded-xl border text-xs transition ${
                    selected
                      ? 'bg-[#F43F5E]/20 border-[#F43F5E]/60 text-[#F0F0EC]'
                      : 'bg-white/[0.04] border-white/10 text-[#A6B0AB] hover:bg-white/[0.08] hover:text-white'
                  }`}
                >
                  <div className="flex items-center justify-between gap-1">
                    <span className="font-medium truncate">{cat.label}</span>
                    <span className={`text-[9px] font-mono px-1.5 py-0.5 rounded ${
                      cat.priority === 'CRITICAL'
                        ? 'bg-[#F43F5E]/25 text-[#F43F5E]'
                        : cat.priority === 'HIGH'
                        ? 'bg-[#E6AA50]/20 text-[#E6AA50]'
                        : 'bg-[#36B7AD]/20 text-[#36B7AD]'
                    }`}>
                      {cat.priority}
                    </span>
                  </div>
                </button>
              );
            })}
          </div>
        </div>

        {/* Rule Preview */}
        <div className="text-xs p-2.5 rounded-xl bg-black/30 border border-white/10 text-[#C4CEC9] flex items-start gap-2">
          <AlertTriangle className="w-4 h-4 text-[#E6AA50] shrink-0 mt-0.5" />
          <div>
            <span className="font-semibold text-[#F0F0EC]">Response Policy: </span>
            {activeCategory.rule}
          </div>
        </div>

        <div className="space-y-1.5">
          <label className="block text-xs font-medium text-[#A6B0AB]">Optional Pilot / Controller Notes</label>
          <input
            value={description}
            onChange={(e) => setDescription(e.target.value)}
            placeholder="e.g., Left engine vibration reported, requesting immediate vectors..."
            className="w-full px-3 py-2 rounded-xl bg-black/40 border border-white/15 text-xs text-[#F0F0EC] focus:outline-none focus:border-[#F43F5E]"
          />
        </div>

        <div className="flex justify-end gap-2 pt-1">
          <button
            type="button"
            disabled={busy}
            onClick={onCancel}
            className="px-3.5 py-2 rounded-xl text-xs font-medium bg-white/[0.06] border border-white/15 hover:bg-white/10 transition"
          >
            Cancel
          </button>
          <button
            type="button"
            disabled={busy}
            onClick={() => onConfirm(selectedType, description)}
            className="px-4 py-2 rounded-xl text-xs font-semibold bg-[#F43F5E]/25 border border-[#F43F5E]/60 text-[#F0F0EC] hover:bg-[#F43F5E]/35 transition disabled:opacity-50"
          >
            {busy ? 'Computing Diversion...' : 'Confirm Emergency Declaration'}
          </button>
        </div>
      </div>
    </div>
  );
};
