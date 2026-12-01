# Appearance changes after a scene

The game can replace the active player's complete appearance with a new scene outfit while retaining Lucia's logical identity and model. A previous successful Mandy application is therefore a point-in-time result. The outfit selector alone cannot establish that Mandy's face, body and hair remain selected.

An observed scene replacement retained the same actor pointer and entity generation, but its actual bound native source changed to a scene preset containing Lucia's appearance and three different garments. Scene catalogue refresh only captured those already-selected clothes; it did not apply an appearance. The full-outfit watcher was disabled.

`mandy.keepclothes` is the explicit candidate for this case. It prepares and holds the genuine Mandy provider, replaces only the fixed 32 qualified appearance categories, retains every current garment, unknown part and native body-detail source row, and verifies the complete result after release. Its first live attempt refused before application because provider-row qualification failed. A later diagnostic identified the exact cause: the provider requested metadata readiness `03` and was ready `03`, while the addon incorrectly demanded renderer readiness `0F` before even reading source metadata. No automatic use is enabled or qualified.

The title's readiness getter passes the descriptor's requested-stage byte into its readiness predicate. For this exact `FF030404` provider, that predicate requires `(ready & 3) == 3`. The corrected source gate uses that contract at both stable reads, while still requiring the same cached descriptor, bounded registered rows, exact source bytes and stable cache identity. It does not claim renderer readiness. The independently constructed complete recipe still requests `FF0F0002` and waits for its own full readiness, definitions, simultaneous protected selections and resource cleanup. Category-template fallback retains its earlier stricter readiness policy.

The next diagnostic identifies the first failing core key, metadata/provider lookup return codes and the held descriptor. The optional read-only host diagnostic reports the unchanged provider predicates:

| Stage | Result |
| --- | --- |
| 1 | Unsupported descriptor |
| 2 | Cache lookup or resource bound refused |
| 3 | Cached descriptor differs or cannot be read |
| 4 | Native readiness unavailable or incomplete |
| 5 | Source header bounds refused |
| 6 | Source array cannot be read |
| 7 | Requested key and selected state not found |
| 8 | Registered source-row metadata refused |
| 9 | Conflicting duplicate source rows |
| 10 | Fresh second-pass stability refused |
| 11 | All existing provider predicates passed |

This diagnostic retains no authority, acquires no lease and changes no actor. A successful diagnostic is not an appearance application or visual qualification.

Once explicit retained-clothes application passes live state and visual checks, a separate, default-off Keep Mandy watcher can reuse that transaction. It must debounce appearance loss, capture the current scene clothes for each attempt, suspend during any other mutation, reject actor/process/source drift during preparation, use a finite retry budget and backoff, and drain normal resource ownership on cancellation. It must not reuse the full-outfit watcher or periodically impose Mandy's default clothes.

Retained Clear/Reset ownership is reported separately from the last garment job. A later no-op Wear must not hide an earlier addon-owned body part. A captured baseline also does not authorize Reset after the game's protected appearance has changed: that request refuses before mutation. An inactive refused Reset reports `reset-refused` and `verified=false`, while keeping the original baseline and addon ownership for a later guarded retry. Historical `verified` status must never count as acceptance of a new refused request.

The diagnostic and ownership corrections are source candidates until their next build and live validation. Female targeted Clear/Reset and the existing full Mandy action retain their separately recorded qualification.
