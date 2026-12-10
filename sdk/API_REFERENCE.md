# Mandy SDK 0.1.0 API reference

Generated from the capability registry. Availability is adapter-specific.

```json
{
  "schema": "ProjectMandy.CapabilityRegistry",
  "api_version": 1,
  "sdk_version": "0.1.0",
  "capabilities": [
    {
      "id": "session.describe",
      "title": "Describe session",
      "description": "Read the current adapter and session identity.",
      "arguments": {},
      "required_permissions": [],
      "contexts": [
        "local-story",
        "simulator",
        "unknown"
      ],
      "side_effects": "read",
      "requires_ready": false,
      "implementation": "existing-trainer",
      "introduced": "0.1.0",
      "cleanup": "No temporary resource ownership."
    },
    {
      "id": "catalog.search",
      "title": "Search local catalog",
      "description": "Search an existing immutable metadata index.",
      "arguments": {
        "kind": {
          "type": "string",
          "required": true,
          "enum": [
            "vehicle",
            "model",
            "animal",
            "clothing",
            "weapon",
            "prop",
            "location"
          ]
        },
        "query": {
          "type": "string",
          "required": false,
          "max_length": 128,
          "default": ""
        },
        "limit": {
          "type": "integer",
          "required": false,
          "minimum": 1,
          "maximum": 100,
          "default": 20
        },
        "cursor": {
          "type": "string",
          "required": false,
          "max_length": 256,
          "default": ""
        }
      },
      "required_permissions": [
        "catalog.read"
      ],
      "contexts": [
        "local-story",
        "simulator"
      ],
      "side_effects": "read",
      "requires_ready": false,
      "implementation": "existing-trainer",
      "introduced": "0.1.0",
      "cleanup": "No temporary resource ownership."
    },
    {
      "id": "trainer.menu.open",
      "title": "Open trainer",
      "description": "Open the shared trainer presentation.",
      "arguments": {},
      "required_permissions": [
        "ui.menu"
      ],
      "contexts": [
        "local-story",
        "simulator",
        "unknown"
      ],
      "side_effects": "ui",
      "requires_ready": false,
      "implementation": "existing-trainer",
      "introduced": "0.1.0",
      "cleanup": "No temporary resource ownership."
    },
    {
      "id": "trainer.menu.close",
      "title": "Close trainer",
      "description": "Close the shared trainer presentation and release its input.",
      "arguments": {},
      "required_permissions": [
        "ui.menu"
      ],
      "contexts": [
        "local-story",
        "simulator",
        "unknown"
      ],
      "side_effects": "ui",
      "requires_ready": false,
      "implementation": "existing-trainer",
      "introduced": "0.1.0",
      "cleanup": "No temporary resource ownership."
    },
    {
      "id": "character.health.read",
      "title": "Read health",
      "description": "Read current health and any supported maximum.",
      "arguments": {},
      "required_permissions": [
        "character.read"
      ],
      "contexts": [
        "local-story",
        "simulator"
      ],
      "side_effects": "read",
      "requires_ready": false,
      "implementation": "existing-trainer",
      "introduced": "0.1.0",
      "cleanup": "No temporary resource ownership."
    },
    {
      "id": "character.health.refill",
      "title": "Refill health",
      "description": "Request a health refill for the qualified current actor.",
      "arguments": {},
      "required_permissions": [
        "character.modify"
      ],
      "contexts": [
        "local-story",
        "simulator"
      ],
      "side_effects": "gameplay",
      "requires_ready": true,
      "implementation": "existing-trainer",
      "introduced": "0.1.0",
      "cleanup": "No temporary resource ownership."
    },
    {
      "id": "character.invincibility.set",
      "title": "Set invincibility",
      "description": "Set qualified actor protection.",
      "arguments": {
        "enabled": {
          "type": "boolean",
          "required": true
        }
      },
      "required_permissions": [
        "character.modify"
      ],
      "contexts": [
        "local-story",
        "simulator"
      ],
      "side_effects": "gameplay",
      "requires_ready": true,
      "implementation": "existing-trainer",
      "introduced": "0.1.0",
      "cleanup": "Host releases only the override owned by this client."
    },
    {
      "id": "vehicle.repair",
      "title": "Repair current vehicle",
      "description": "Repair the qualified current vehicle.",
      "arguments": {},
      "required_permissions": [
        "vehicle.modify"
      ],
      "contexts": [
        "local-story",
        "simulator"
      ],
      "side_effects": "gameplay",
      "requires_ready": true,
      "implementation": "existing-trainer",
      "introduced": "0.1.0",
      "cleanup": "No temporary resource ownership."
    },
    {
      "id": "world.time.set",
      "title": "Set clock time",
      "description": "Set world clock hour and minute.",
      "arguments": {
        "hour": {
          "type": "integer",
          "required": true,
          "minimum": 0,
          "maximum": 23,
          "units": "hour-of-day"
        },
        "minute": {
          "type": "integer",
          "required": true,
          "minimum": 0,
          "maximum": 59,
          "units": "minute"
        }
      },
      "required_permissions": [
        "world.modify"
      ],
      "contexts": [
        "local-story",
        "simulator"
      ],
      "side_effects": "gameplay",
      "requires_ready": true,
      "implementation": "existing-trainer",
      "introduced": "0.1.0",
      "cleanup": "No temporary resource ownership."
    },
    {
      "id": "powers.equip.set",
      "title": "Equip powers",
      "description": "Equip or holster the supported powers controller.",
      "arguments": {
        "enabled": {
          "type": "boolean",
          "required": true
        }
      },
      "required_permissions": [
        "powers.use"
      ],
      "contexts": [
        "local-story",
        "simulator"
      ],
      "side_effects": "gameplay",
      "requires_ready": true,
      "implementation": "existing-trainer",
      "introduced": "0.1.0",
      "cleanup": "Release client-owned inputs and held effects on close or actor handoff."
    },
    {
      "id": "world.snapshot",
      "title": "Read synthetic world",
      "description": "Read the simulator world snapshot.",
      "arguments": {},
      "required_permissions": [
        "world.read"
      ],
      "contexts": [
        "simulator"
      ],
      "side_effects": "read",
      "requires_ready": false,
      "implementation": "simulator-only",
      "introduced": "0.1.0",
      "cleanup": "No temporary resource ownership."
    },
    {
      "id": "scene.load",
      "title": "Load original scene",
      "description": "Load a bounded original scene owned by this client.",
      "arguments": {
        "scene": {
          "type": "object",
          "required": true
        }
      },
      "required_permissions": [
        "scene.owned"
      ],
      "contexts": [
        "simulator"
      ],
      "side_effects": "gameplay",
      "requires_ready": true,
      "implementation": "simulator-only",
      "introduced": "0.1.0",
      "cleanup": "Remove only scene objects owned by the client."
    },
    {
      "id": "scene.clear",
      "title": "Clear owned scene",
      "description": "Remove only scene objects owned by this client.",
      "arguments": {},
      "required_permissions": [
        "scene.owned"
      ],
      "contexts": [
        "simulator"
      ],
      "side_effects": "gameplay",
      "requires_ready": true,
      "implementation": "simulator-only",
      "introduced": "0.1.0",
      "cleanup": "No temporary resource ownership."
    },
    {
      "id": "ui.panel.show",
      "title": "Show creator panel",
      "description": "Show an original simulator panel owned by the client.",
      "arguments": {
        "id": {
          "type": "string",
          "required": true,
          "max_length": 64
        },
        "title": {
          "type": "string",
          "required": true,
          "max_length": 80
        },
        "text": {
          "type": "string",
          "required": true,
          "max_length": 1024
        }
      },
      "required_permissions": [
        "ui.panel"
      ],
      "contexts": [
        "simulator"
      ],
      "side_effects": "ui",
      "requires_ready": false,
      "implementation": "simulator-only",
      "introduced": "0.1.0",
      "cleanup": "No temporary resource ownership."
    },
    {
      "id": "ui.panel.hide",
      "title": "Hide creator panel",
      "description": "Remove a panel owned by this client.",
      "arguments": {
        "id": {
          "type": "string",
          "required": true,
          "max_length": 64
        }
      },
      "required_permissions": [
        "ui.panel"
      ],
      "contexts": [
        "simulator"
      ],
      "side_effects": "ui",
      "requires_ready": false,
      "implementation": "simulator-only",
      "introduced": "0.1.0",
      "cleanup": "No temporary resource ownership."
    },
    {
      "id": "events.subscribe",
      "title": "Subscribe to events",
      "description": "Register a bounded simulator event subscription.",
      "arguments": {
        "subscription": {
          "type": "string",
          "required": true,
          "max_length": 64
        },
        "event": {
          "type": "string",
          "required": true,
          "enum": [
            "session.ready",
            "scene.loaded",
            "actor.changed"
          ]
        }
      },
      "required_permissions": [
        "events.read"
      ],
      "contexts": [
        "simulator"
      ],
      "side_effects": "session-resource",
      "requires_ready": false,
      "implementation": "simulator-only",
      "introduced": "0.1.0",
      "cleanup": "Unsubscribe and release queued events on client close."
    },
    {
      "id": "events.poll",
      "title": "Read subscribed events",
      "description": "Read already queued events without advancing the world.",
      "arguments": {
        "subscription": {
          "type": "string",
          "required": true,
          "max_length": 64
        }
      },
      "required_permissions": [
        "events.read"
      ],
      "contexts": [
        "simulator"
      ],
      "side_effects": "read",
      "requires_ready": false,
      "implementation": "simulator-only",
      "introduced": "0.1.0",
      "cleanup": "No temporary resource ownership."
    },
    {
      "id": "events.unsubscribe",
      "title": "Unsubscribe",
      "description": "Release one subscription owned by this client.",
      "arguments": {
        "subscription": {
          "type": "string",
          "required": true,
          "max_length": 64
        }
      },
      "required_permissions": [
        "events.read"
      ],
      "contexts": [
        "simulator"
      ],
      "side_effects": "session-resource",
      "requires_ready": false,
      "implementation": "simulator-only",
      "introduced": "0.1.0",
      "cleanup": "No temporary resource ownership."
    }
  ]
}
```
