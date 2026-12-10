'use strict';

// Optional local interaction only. No network calls, telemetry or persistence.
const copyButton = document.querySelector('[data-copy]');
if (copyButton) {
  copyButton.addEventListener('click', async () => {
    const command = document.getElementById(copyButton.dataset.copy);
    const status = document.getElementById('copy-status');
    if (!command || !status) return;
    const text = command.textContent.trim();
    copyButton.disabled = true;
    try {
      if (navigator.clipboard && window.isSecureContext) {
        await navigator.clipboard.writeText(text);
      } else {
        const field = document.createElement('textarea');
        field.value = text;
        field.setAttribute('readonly', '');
        field.className = 'clipboard-buffer';
        field.setAttribute('aria-hidden', 'true');
        field.tabIndex = -1;
        document.body.appendChild(field);
        try {
          field.select();
          if (!document.execCommand('copy')) throw new Error('Clipboard unavailable');
        } finally {
          field.remove();
          copyButton.focus({ preventScroll: true });
        }
      }
      status.textContent = 'Copied. Run from the extracted portable folder.';
    } catch {
      status.textContent = 'Copy is unavailable here. Select and copy the command above.';
    } finally {
      copyButton.disabled = false;
      copyButton.focus({ preventScroll: true });
    }
  });
}
