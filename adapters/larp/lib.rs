// SPDX-License-Identifier: GPL-3.0-or-later
//! Source-only contract fixture for narrow, original runtime adapter modules.
//! A library/test build does not initialize a game or register any hooks.
#![allow(dead_code)]
// In production the startup and HLE modules live in separate crates. This
// single test fixture combines their equivalent Win64 FARPROC pointer return
// declarations (nullable function pointer versus raw code pointer).
#![allow(clashing_extern_declarations)]
// Canonical modules are exported directly from their runtime integration paths;
// no second maintained copy exists in the private source repository.
#[path="projectmandy_host.rs"]mod projectmandy_host;
#[path="mod_capture.rs"]mod mod_capture;
#[path="addon_pad.rs"]mod addon_pad;
