import React from 'react';
import { AlertTriangle, X } from 'lucide-react';

interface ConfirmModalProps {
  open: boolean;
  title: string;
  message: string;
  confirmLabel?: string;
  cancelLabel?: string;
  destructive?: boolean;
  onConfirm: () => void;
  onCancel: () => void;
}

export const ConfirmModal: React.FC<ConfirmModalProps> = ({
  open,
  title,
  message,
  confirmLabel = 'Confirm',
  cancelLabel = 'Cancel',
  destructive = true,
  onConfirm,
  onCancel,
}) => {
  if (!open) return null;

  return (
    <div className="fixed inset-0 z-50 flex items-center justify-center p-4 bg-black/60 backdrop-blur-sm">
      <div className="glass-modal rounded-2xl max-w-md w-full p-5 space-y-4">
        <div className="flex items-start justify-between gap-3">
          <div className="flex items-center gap-2.5">
            <div className={`w-9 h-9 rounded-xl flex items-center justify-center ${
              destructive ? 'bg-[#E66B66]/20 text-[#E66B66]' : 'bg-[#E6AA50]/20 text-[#E6AA50]'
            }`}>
              <AlertTriangle className="w-5 h-5" />
            </div>
            <h3 className="text-base font-semibold text-[#F0F0EC]">{title}</h3>
          </div>
          <button onClick={onCancel} className="p-1 rounded-lg text-[#A6B0AB] hover:text-white hover:bg-white/10">
            <X className="w-4 h-4" />
          </button>
        </div>

        <p className="text-xs text-[#A6B0AB] leading-relaxed">{message}</p>

        <div className="flex justify-end gap-2 pt-1">
          <button
            onClick={onCancel}
            className="px-3.5 py-2 rounded-xl text-xs font-medium bg-white/[0.06] border border-white/15 hover:bg-white/10 transition"
          >
            {cancelLabel}
          </button>
          <button
            onClick={onConfirm}
            className={`px-3.5 py-2 rounded-xl text-xs font-semibold border transition ${
              destructive
                ? 'bg-[#E66B66]/25 border-[#E66B66]/55 text-[#F0F0EC] hover:bg-[#E66B66]/35'
                : 'bg-[#36B7AD]/25 border-[#36B7AD]/55 text-[#F0F0EC] hover:bg-[#36B7AD]/35'
            }`}
          >
            {confirmLabel}
          </button>
        </div>
      </div>
    </div>
  );
};
